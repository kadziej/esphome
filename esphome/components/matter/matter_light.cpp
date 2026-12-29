#include "matter_light.h"
#ifdef USE_MATTER_LIGHT

#include "esphome/core/log.h"
#include "matter_color.h"

#include <esp_matter.h>

#include <app/clusters/color-control-server/color-control-server.h>
#include <app/clusters/level-control/level-control.h>
#include <platform/PlatformManager.h>

#include <algorithm>
#include <cmath>

namespace esphome::matter {

using namespace chip::app::Clusters;
using light::ColorCapability;

ESPHOME_LOG_TAG(TAG, "matter.light");

static constexpr float MAX_LEVEL = 254.0f;
// The range of common tunable white bulbs, for RGB lights that imitate white
static constexpr float DEFAULT_MIN_MIREDS = 153.0f;
static constexpr float DEFAULT_MAX_MIREDS = 500.0f;

static constexpr bool has_capability(light::ColorMode mode, ColorCapability capability) {
  return (static_cast<uint8_t>(mode) & static_cast<uint8_t>(capability)) != 0;
}

bool MatterLight::create(void *endpoint) {
  auto *matter_endpoint = static_cast<esp_matter::endpoint_t *>(endpoint);
  const light::LightTraits traits = this->light_->get_traits();
  this->has_white_leds_ = traits.supports_color_capability(ColorCapability::COLOR_TEMPERATURE) ||
                          traits.supports_color_capability(ColorCapability::COLD_WARM_WHITE);
  this->min_mireds_ = this->has_white_leds_ ? traits.get_min_mireds() : DEFAULT_MIN_MIREDS;
  this->max_mireds_ = this->has_white_leds_ ? traits.get_max_mireds() : DEFAULT_MAX_MIREDS;

  // Null for the start-up attributes: keep the state after a restart
  auto set_color_temperature_config = [this](auto &config) {
    auto &color_temperature = config.color_control_color_temperature;
    color_temperature.color_temp_physical_min_mireds = lroundf(this->min_mireds_);
    color_temperature.color_temp_physical_max_mireds = lroundf(this->max_mireds_);
    color_temperature.couple_color_temp_to_level_min_mireds = lroundf(this->min_mireds_);
    color_temperature.color_temperature_mireds = lroundf(this->min_mireds_);
    color_temperature.start_up_color_temperature_mireds = nullptr;
  };

  if (traits.supports_color_capability(ColorCapability::RGB)) {
    this->device_type_ = DeviceType::EXTENDED_COLOR;
    esp_matter::endpoint::extended_color_light::config_t config;
    config.on_off_lighting.start_up_on_off = nullptr;
    config.level_control_lighting.start_up_current_level = nullptr;
    set_color_temperature_config(config);
    if (esp_matter::endpoint::extended_color_light::add(matter_endpoint, &config) != ESP_OK)
      return false;
    // Optional for this device type, but common in controllers
    esp_matter::cluster::color_control::feature::hue_saturation::config_t hue_saturation_config;
    return esp_matter::cluster::color_control::feature::hue_saturation::add(
               esp_matter::cluster::get(matter_endpoint, ColorControl::Id), &hue_saturation_config) == ESP_OK;
  }
  if (this->has_white_leds_) {
    this->device_type_ = DeviceType::COLOR_TEMPERATURE;
    esp_matter::endpoint::color_temperature_light::config_t config;
    config.on_off_lighting.start_up_on_off = nullptr;
    config.level_control_lighting.start_up_current_level = nullptr;
    config.color_control.color_mode = static_cast<uint8_t>(ColorMode::COLOR_TEMPERATURE);
    config.color_control.enhanced_color_mode = static_cast<uint8_t>(ColorMode::COLOR_TEMPERATURE);
    set_color_temperature_config(config);
    return esp_matter::endpoint::color_temperature_light::add(matter_endpoint, &config) == ESP_OK;
  }
  if (traits.supports_color_capability(ColorCapability::BRIGHTNESS)) {
    this->device_type_ = DeviceType::DIMMABLE;
    esp_matter::endpoint::dimmable_light::config_t config;
    config.on_off_lighting.start_up_on_off = nullptr;
    config.level_control_lighting.start_up_current_level = nullptr;
    return esp_matter::endpoint::dimmable_light::add(matter_endpoint, &config) == ESP_OK;
  }
  esp_matter::endpoint::on_off_light::config_t config;
  config.on_off_lighting.start_up_on_off = nullptr;
  return esp_matter::endpoint::on_off_light::add(matter_endpoint, &config) == ESP_OK;
}

void MatterLight::start() {
  this->state_.color_mode =
      this->device_type_ == DeviceType::COLOR_TEMPERATURE ? ColorMode::COLOR_TEMPERATURE : ColorMode::XY;
  this->state_.mireds = lroundf(this->min_mireds_);
  this->light_->add_remote_values_callback([this]() {
    // apply() synchronizes the state by itself
    if (!this->applying_)
      this->sync_state_();
  });
  this->sync_state_();
}

MatterLight::LightColor MatterLight::get_light_color_() const {
  const light::LightColorValues &values = this->light_->remote_values;
  return {values.get_color_mode(), values.get_red(), values.get_green(), values.get_blue(),
          values.get_color_temperature()};
}

void MatterLight::convert_color_(const LightColor &color, State &state) const {
  if (has_capability(color.mode, ColorCapability::RGB)) {
    const XY xy = rgb_to_xy({color.red, color.green, color.blue});
    int hue;
    float saturation, value;
    rgb_to_hsv(color.red, color.green, color.blue, hue, saturation, value);
    state.color_mode = ColorMode::XY;
    state.x = xy.x;
    state.y = xy.y;
    state.hue = lroundf(hue / 360.0f * MAX_LEVEL);
    state.saturation = lroundf(saturation * MAX_LEVEL);
  } else if (has_capability(color.mode, ColorCapability::COLOR_TEMPERATURE) ||
             has_capability(color.mode, ColorCapability::COLD_WARM_WHITE)) {
    state.color_mode = ColorMode::COLOR_TEMPERATURE;
    state.mireds = lroundf(std::clamp(color.mireds, this->min_mireds_, this->max_mireds_));
  }
}

void MatterLight::sync_state_() {
  const light::LightColorValues &values = this->light_->remote_values;
  const LightColor color = this->get_light_color_();
  {
    LockGuard guard{this->lock_};
    // What a controller changed in the meantime is newer. The next apply() handles it.
    if (!(this->changed_ & CHANGED_ON))
      this->state_.on = values.is_on();
    if (!(this->changed_ & CHANGED_LEVEL))
      this->state_.level = std::max(lroundf(values.get_brightness() * MAX_LEVEL), 1L);
    // Converting a color and back gives a slightly different one, so the color that a controller sent is kept until the
    // color of the light changes
    if (!(this->changed_ & CHANGED_COLOR) && color != this->synced_color_) {
      this->convert_color_(color, this->state_);
      this->has_pending_color_ = false;
    }
  }
  this->synced_color_ = color;
  this->request_report_();
}

void MatterLight::on_attribute(uint32_t cluster_id, uint32_t attribute_id, optional<uint32_t> value) {
  if (!value.has_value())
    return;
  {
    LockGuard guard{this->lock_};
    if (cluster_id == OnOff::Id && attribute_id == OnOff::Attributes::OnOff::Id) {
      this->state_.on = *value != 0;
      this->changed_ |= CHANGED_ON;
    } else if (cluster_id == LevelControl::Id && attribute_id == LevelControl::Attributes::CurrentLevel::Id) {
      this->state_.level = *value;
      this->changed_ |= CHANGED_LEVEL;
    } else if (cluster_id == ColorControl::Id) {
      switch (attribute_id) {
        case ColorControl::Attributes::ColorMode::Id:
          this->state_.color_mode = static_cast<ColorMode>(*value);
          break;
        case ColorControl::Attributes::CurrentHue::Id:
          this->state_.hue = *value;
          break;
        case ColorControl::Attributes::CurrentSaturation::Id:
          this->state_.saturation = *value;
          break;
        case ColorControl::Attributes::CurrentX::Id:
          this->state_.x = *value;
          break;
        case ColorControl::Attributes::CurrentY::Id:
          this->state_.y = *value;
          break;
        case ColorControl::Attributes::ColorTemperatureMireds::Id:
          this->state_.mireds = *value;
          break;
        default:
          return;
      }
      this->changed_ |= CHANGED_COLOR;
    } else {
      return;
    }
  }
  // The SDK changes several attributes one after the other. For example, turning off sets the level to the minimum,
  // turns off, and sets the level back. Only the state at the end is meant for the light, so wait until the SDK is
  // done.
  if (this->apply_scheduled_)
    return;
  this->apply_scheduled_ = true;
  CHIP_ERROR err = chip::DeviceLayer::PlatformMgr().ScheduleWork(
      [](intptr_t arg) { reinterpret_cast<MatterLight *>(arg)->finish_attribute_changes_(); },
      reinterpret_cast<intptr_t>(this));
  if (err != CHIP_NO_ERROR)
    this->finish_attribute_changes_();
}

void MatterLight::finish_attribute_changes_() {
  this->apply_scheduled_ = false;
  this->request_apply_();
}

void MatterLight::set_color_(light::LightCall &call, const State &state) const {
  RGB rgb;
  switch (state.color_mode) {
    case ColorMode::COLOR_TEMPERATURE:
      if (this->has_white_leds_) {
        call.set_color_temperature(std::clamp<float>(state.mireds, this->min_mireds_, this->max_mireds_));
        return;
      }
      rgb = mireds_to_rgb(state.mireds);
      break;
    case ColorMode::HUE_SATURATION:
      hsv_to_rgb(lroundf(state.hue / MAX_LEVEL * 360.0f), std::min(state.saturation / MAX_LEVEL, 1.0f), 1.0f, rgb.red,
                 rgb.green, rgb.blue);
      break;
    case ColorMode::XY:
    default:
      rgb = xy_to_rgb({state.x, state.y});
      break;
  }
  call.set_rgb(rgb.red, rgb.green, rgb.blue);
  call.set_color_brightness_if_supported(1.0f);
  call.set_white_if_supported(0.0f);
}

void MatterLight::apply() {
  State state;
  uint8_t changed;
  {
    LockGuard guard{this->lock_};
    state = this->state_;
    changed = this->changed_;
    this->changed_ = 0;
  }
  // A color that is set while the light is off is used when it turns on
  if (changed & CHANGED_COLOR)
    this->has_pending_color_ = true;
  const bool set_color = state.on && this->has_pending_color_;

  auto call = this->light_->make_call();
  call.set_state(state.on);
  // Matter changes the level while turning off, but ESPHome has to remember the brightness for the next time
  if (state.on) {
    if (this->device_type_ != DeviceType::ON_OFF && (changed & CHANGED_LEVEL))
      call.set_brightness(std::clamp(state.level / MAX_LEVEL, 1.0f / MAX_LEVEL, 1.0f));
    if (set_color)
      this->set_color_(call, state);
  }
  // Matter performs level and color transitions by itself, in small steps
  if (set_color || (changed & CHANGED_LEVEL))
    call.set_transition_length_if_supported(0);

  this->applying_ = true;
  call.perform();
  this->applying_ = false;
  if (set_color) {
    this->synced_color_ = this->get_light_color_();
    this->has_pending_color_ = false;
  }
  this->sync_state_();
}

void MatterLight::report() {
  State state;
  {
    LockGuard guard{this->lock_};
    state = this->state_;
  }
  // Returns whether the value was different
  auto report = [this](uint32_t cluster_id, uint32_t attribute_id, esp_matter_attr_val_t value) {
    esp_matter_attr_val_t previous = esp_matter_invalid(nullptr);
    esp_matter::attribute::get_val(this->endpoint_id_, cluster_id, attribute_id, &previous);
    esp_matter::attribute::report(this->endpoint_id_, cluster_id, attribute_id, &value);
    // The values are at most 16 bits wide, and boolean and 8-bit ones are stored in the low byte
    return value.type == ESP_MATTER_VAL_TYPE_UINT16 ? previous.val.u16 != value.val.u16
                                                    : previous.val.u8 != value.val.u8;
  };
  report(OnOff::Id, OnOff::Attributes::OnOff::Id, esp_matter_bool(state.on));
  if (this->device_type_ == DeviceType::ON_OFF)
    return;
  if (report(LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, esp_matter_nullable_uint8(state.level))) {
    // ESPHome changed the brightness, so stop a transition that a controller started. Moving to the current level does
    // only that. The SDK would otherwise continue from the new level, and abort if that is beyond the target.
    LevelControl::Commands::MoveToLevel::DecodableType command;
    command.level = state.level;
    command.transitionTime.SetNonNull(0);
    command.optionsMask.Set(LevelControl::OptionsBitmap::kExecuteIfOff);
    command.optionsOverride.Set(LevelControl::OptionsBitmap::kExecuteIfOff);
    LevelControlServer::MoveToLevel(this->endpoint_id_, command);
  }
  if (this->device_type_ == DeviceType::DIMMABLE)
    return;
  bool color_changed =
      report(ColorControl::Id, ColorControl::Attributes::ColorTemperatureMireds::Id, esp_matter_uint16(state.mireds));
  if (this->device_type_ == DeviceType::EXTENDED_COLOR) {
    color_changed |= report(ColorControl::Id, ColorControl::Attributes::CurrentX::Id, esp_matter_uint16(state.x));
    color_changed |= report(ColorControl::Id, ColorControl::Attributes::CurrentY::Id, esp_matter_uint16(state.y));
    color_changed |= report(ColorControl::Id, ColorControl::Attributes::CurrentHue::Id, esp_matter_uint8(state.hue));
    color_changed |=
        report(ColorControl::Id, ColorControl::Attributes::CurrentSaturation::Id, esp_matter_uint8(state.saturation));
  }
  if (color_changed)
    ColorControlServer::Instance().stopAllColorTransitions(this->endpoint_id_);
  const auto color_mode = esp_matter_enum8(static_cast<uint8_t>(state.color_mode));
  report(ColorControl::Id, ColorControl::Attributes::ColorMode::Id, color_mode);
  report(ColorControl::Id, ColorControl::Attributes::EnhancedColorMode::Id, color_mode);
}

void MatterLight::dump_config() const {
  ESP_LOGCONFIG(TAG, "  Endpoint %u: light '%s'", this->endpoint_id_, LOG_STR_ARG(this->light_->get_log_name()));
}

}  // namespace esphome::matter
#endif
