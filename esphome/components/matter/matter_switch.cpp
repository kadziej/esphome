#include "matter_switch.h"
#ifdef USE_MATTER_SWITCH

#include "esphome/core/log.h"

#include <esp_matter.h>

namespace esphome::matter {

using namespace chip::app::Clusters;

ESPHOME_LOG_TAG(TAG, "matter.switch");

bool MatterSwitch::create(void *endpoint) {
  auto *matter_endpoint = static_cast<esp_matter::endpoint_t *>(endpoint);
  if (this->device_type_ == SwitchDeviceType::LIGHT) {
    esp_matter::endpoint::on_off_light::config_t config;
    // Null: keep the state after a restart instead of turning off
    config.on_off_lighting.start_up_on_off = nullptr;
    return esp_matter::endpoint::on_off_light::add(matter_endpoint, &config) == ESP_OK;
  }
  esp_matter::endpoint::on_off_plug_in_unit::config_t config;
  config.on_off_lighting.start_up_on_off = nullptr;
  return esp_matter::endpoint::on_off_plug_in_unit::add(matter_endpoint, &config) == ESP_OK;
}

void MatterSwitch::start() {
  this->switch_->add_on_state_callback([this](bool) { this->sync_state_(); });
  this->sync_state_();
}

void MatterSwitch::sync_state_() {
  this->state_ = this->switch_->state;
  this->request_report_();
}

void MatterSwitch::on_attribute(uint32_t cluster_id, uint32_t attribute_id, optional<uint32_t> value) {
  if (cluster_id != OnOff::Id || attribute_id != OnOff::Attributes::OnOff::Id || !value.has_value())
    return;
  this->requested_state_ = *value != 0;
  this->request_apply_();
}

void MatterSwitch::apply() {
  if (this->requested_state_) {
    this->switch_->turn_on();
  } else {
    this->switch_->turn_off();
  }
  // The switch may not have changed, and then the controller must not show the requested state
  this->sync_state_();
}

void MatterSwitch::report() {
  esp_matter_attr_val_t value = esp_matter_bool(this->state_);
  esp_matter::attribute::report(this->endpoint_id_, OnOff::Id, OnOff::Attributes::OnOff::Id, &value);
}

void MatterSwitch::dump_config() const {
  ESP_LOGCONFIG(TAG, "  Endpoint %u: switch '%s'", this->endpoint_id_, LOG_STR_ARG(this->switch_->get_log_name()));
}

}  // namespace esphome::matter
#endif
