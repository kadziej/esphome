#pragma once
#include "esphome/core/defines.h"
#ifdef USE_MATTER

#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "matter_endpoint.h"
#ifdef USE_MATTER_BLUETOOTH
#include "matter_wifi.h"
#endif

#include <atomic>

namespace esphome::matter {

class MatterComponent final : public Component {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  void on_safe_shutdown() override;
  float get_setup_priority() const override { return setup_priority::LATE; }

  void add_endpoint(MatterEndpoint *endpoint) { this->endpoints_.push_back(endpoint); }

  /// Erase all Matter data, such as the controllers the device is paired with, and the saved Wi-Fi network. Then
  /// restart.
  void factory_reset();
  /// Allow another controller to pair with the device by using the original pairing code.
  void open_commissioning_window(uint32_t timeout_s);
  /// Whether the device is paired with at least one controller.
  bool is_commissioned() const { return this->fabric_count_ > 0; }

  // ========== INTERNAL METHODS ==========
  /// Matter task: pass a changed attribute to its endpoint.
  void on_attribute(uint16_t endpoint_id, uint32_t cluster_id, uint32_t attribute_id, optional<uint32_t> value);
  /// Matter task: update the number of controllers.
  void update_fabric_count();
  /// Main loop: make the Matter task process the endpoints that requested a report.
  void schedule_reports();

 protected:
  static constexpr uint32_t REPORT_RETRY_TIMEOUT = 0;
  static constexpr uint32_t REPORT_RETRY_DELAY_MS = 50;
  static constexpr uint32_t PAIRING_CODE_INTERVAL_MS = 30000;

  bool create_endpoints_();
  void report_();

  StaticVector<MatterEndpoint *, MATTER_ENDPOINT_COUNT> endpoints_;
#ifdef USE_MATTER_BLUETOOTH
  MatterWiFi wifi_{this};
#endif
  std::atomic<uint8_t> fabric_count_{0};
  std::atomic<bool> reports_scheduled_{false};
  // Until all endpoints are started, attribute changes come from the values that Matter stored before the last restart.
  // ESPHome restores its own state, so they are ignored.
  std::atomic<bool> started_{false};
};

extern MatterComponent *global_matter_component;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

}  // namespace esphome::matter
#endif
