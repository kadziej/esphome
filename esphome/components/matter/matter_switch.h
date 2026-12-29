#pragma once
#include "esphome/core/defines.h"
#ifdef USE_MATTER_SWITCH

#include "esphome/components/switch/switch.h"
#include "matter_endpoint.h"

namespace esphome::matter {

enum class SwitchDeviceType : uint8_t {
  PLUG_IN_UNIT,
  LIGHT,
};

class MatterSwitch final : public MatterEndpoint {
 public:
  MatterSwitch(switch_::Switch *a_switch, SwitchDeviceType device_type)
      : switch_(a_switch), device_type_(device_type) {}

  bool create(void *endpoint) override;
  void start() override;
  void on_attribute(uint32_t cluster_id, uint32_t attribute_id, optional<uint32_t> value) override;
  void report() override;
  void apply() override;
  void dump_config() const override;

 protected:
  void sync_state_();

  switch_::Switch *switch_;
  std::atomic<bool> state_{false};
  // Separate, so that a state change in ESPHome does not replace a request that is not handled yet
  std::atomic<bool> requested_state_{false};
  SwitchDeviceType device_type_;
};

}  // namespace esphome::matter
#endif
