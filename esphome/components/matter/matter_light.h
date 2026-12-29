#pragma once
#include "esphome/core/defines.h"
#ifdef USE_MATTER_LIGHT

#include "esphome/components/light/light_state.h"
#include "matter_endpoint.h"

namespace esphome::matter {

class MatterLight final : public MatterEndpoint {
 public:
  explicit MatterLight(light::LightState *light) : light_(light) {}

  bool create(void *endpoint) override;
  void start() override;
  void on_attribute(uint32_t cluster_id, uint32_t attribute_id, optional<uint32_t> value) override;
  void report() override;
  void apply() override;
  void dump_config() const override;

 protected:
  /// The Matter device type, which depends on what the light supports.
  enum class DeviceType : uint8_t {
    ON_OFF,
    DIMMABLE,
    COLOR_TEMPERATURE,
    EXTENDED_COLOR,
  };
  /// The parts of a Matter color that are in use. The values are the ones of the ColorMode attribute.
  enum class ColorMode : uint8_t {
    HUE_SATURATION = 0,
    XY = 1,
    COLOR_TEMPERATURE = 2,
  };
  /// The state in Matter's units.
  struct State {
    bool on;
    uint8_t level;  // 1-254
    ColorMode color_mode;
    uint8_t hue;         // 0-254
    uint8_t saturation;  // 0-254
    uint16_t x;
    uint16_t y;
    uint16_t mireds;
  };
  enum ChangedFlags : uint8_t {
    CHANGED_ON = 1 << 0,
    CHANGED_LEVEL = 1 << 1,
    CHANGED_COLOR = 1 << 2,
  };
  /// The color of the ESPHome light.
  struct LightColor {
    light::ColorMode mode;
    float red;
    float green;
    float blue;
    float mireds;
    bool operator==(const LightColor &other) const = default;
  };

  void sync_state_();
  void finish_attribute_changes_();
  LightColor get_light_color_() const;
  void set_color_(light::LightCall &call, const State &state) const;
  void convert_color_(const LightColor &color, State &state) const;

  light::LightState *light_;
  State state_{};       // Guarded by lock_
  uint8_t changed_{0};  // Guarded by lock_: what a controller changed since the last apply()
  LightColor synced_color_{};
  float min_mireds_{0};
  float max_mireds_{0};
  DeviceType device_type_{DeviceType::ON_OFF};
  bool has_white_leds_{false};  // Whether the light supports color temperatures by itself
  bool applying_{false};
  bool has_pending_color_{false};  // Whether a controller set a color while the light was off
  bool apply_scheduled_{false};    // Only used by the Matter task
};

}  // namespace esphome::matter
#endif
