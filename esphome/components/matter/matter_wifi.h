#pragma once
#include "esphome/core/defines.h"
#ifdef USE_MATTER_BLUETOOTH

#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/helpers.h"

#include <platform/NetworkCommissioning.h>

#include <atomic>
#include <vector>

namespace esphome::matter {

class MatterComponent;

/** Connects ESPHome to the Wi-Fi network that a phone sends while it pairs the device over Bluetooth.
 *
 * It replaces the Wi-Fi driver of the SDK, which would configure and connect the station interface by itself. The SDK
 * calls the methods of WiFiDriver on the Matter task, and Wi-Fi may only be used from the main loop. So these methods
 * store a request, loop() performs it, and the result goes back to the Matter task with ScheduleWork().
 *
 * The network is saved when the pairing is complete. If the pairing fails, the previous network is restored.
 */
class MatterWiFi final : public chip::DeviceLayer::NetworkCommissioning::WiFiDriver {
 public:
  explicit MatterWiFi(MatterComponent *parent) : parent_(parent) {}

  /// Make Matter use this driver. Called from setup, after the node is created and before Matter starts.
  bool setup();
  /// Main loop: perform the requests. Returns whether it has to be called again.
  bool loop();

  using ByteSpan = chip::ByteSpan;
  using MutableCharSpan = chip::MutableCharSpan;
  using Status = chip::DeviceLayer::NetworkCommissioning::Status;

  // Matter task. The names of these methods are defined by the Matter SDK.
  // NOLINTBEGIN(readability-identifier-naming)
  uint8_t GetMaxNetworks() override { return 1; }
  chip::DeviceLayer::NetworkCommissioning::NetworkIterator *GetNetworks() override;
  uint8_t GetScanNetworkTimeoutSeconds() override { return SCAN_TIMEOUT_MS / 1000 + RESPONSE_MARGIN_S; }
  uint8_t GetConnectNetworkTimeoutSeconds() override { return CONNECT_TIMEOUT_MS / 1000 + RESPONSE_MARGIN_S; }
  Status AddOrUpdateNetwork(ByteSpan ssid, ByteSpan credentials, MutableCharSpan &out_debug_text,
                            uint8_t &out_network_index) override;
  Status RemoveNetwork(ByteSpan network_id, MutableCharSpan &out_debug_text, uint8_t &out_network_index) override;
  Status ReorderNetwork(ByteSpan network_id, uint8_t index, MutableCharSpan &out_debug_text) override;
  void ScanNetworks(ByteSpan ssid, ScanCallback *callback) override;
  void ConnectNetwork(ByteSpan network_id, ConnectCallback *callback) override;
  CHIP_ERROR CommitConfiguration() override;
  CHIP_ERROR RevertConfiguration() override;
  // NOLINTEND(readability-identifier-naming)

 protected:
  static constexpr uint32_t SCAN_TIMEOUT_MS = 12000;
  static constexpr uint32_t CONNECT_TIMEOUT_MS = 30000;
  // A wrong password looks like a bad connection at first, so it is only reported after ESPHome tried again
  static constexpr uint32_t WRONG_PASSWORD_DELAY_MS = 10000;
  static constexpr uint8_t RESPONSE_MARGIN_S = 5;

  enum Request : uint8_t {
    REQUEST_SCAN = 1 << 0,
    REQUEST_CONNECT = 1 << 1,
    REQUEST_COMMIT = 1 << 2,
    REQUEST_REVERT = 1 << 3,
  };
  enum class Activity : uint8_t { IDLE, SCANNING, CONNECTING };

  struct Network {
    char ssid[33]{};
    char password[65]{};
    bool is_set() const { return this->ssid[0] != '\0'; }
    bool has_ssid(ByteSpan other) const;
  };

  void request_(Request request);
  void start_scan_();
  void finish_scan_();
  void start_connect_();
  void poll_connect_();
  void finish_connect_(Status status);
  void commit_();
  void revert_();
  // Matter task: pass the result to the SDK
  void send_scan_result_();
  void send_connect_result_();

  MatterComponent *parent_;
  std::atomic<uint8_t> requests_{0};

  // Matter task only
  Network staged_;
  ScanCallback *scan_callback_{nullptr};
  ConnectCallback *connect_callback_{nullptr};

  // Shared, guarded by lock_
  Mutex lock_;
  Network requested_;
  char scan_ssid_[33]{};
  std::vector<chip::DeviceLayer::NetworkCommissioning::WiFiScanResponse> scan_result_;
  Status connect_status_{};

  // Main loop only
  Network active_;
  wifi::WiFiAP previous_;
  uint32_t activity_started_{0};
  Activity activity_{Activity::IDLE};
  bool scan_done_{false};
  // Whether ESPHome uses a network that isn't saved yet
  bool changed_{false};
  bool was_disconnected_{false};
};

}  // namespace esphome::matter
#endif
