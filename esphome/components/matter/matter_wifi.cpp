#include "matter_wifi.h"
#ifdef USE_MATTER_BLUETOOTH

#include "esphome/components/wifi/scan_list.h"
#include "esphome/core/application.h"
#include "esphome/core/log.h"
#include "matter_component.h"

#include <esp_matter.h>
#include <esp_wifi.h>

#include <app/clusters/network-commissioning/NetworkCommissioningCluster.h>
#include <app/server-cluster/ServerClusterInterfaceRegistry.h>
#include <app/server/Server.h>
#include <clusters/general_commissioning/integration.h>
#include <data_model_provider/esp_matter_data_model_provider.h>
#include <platform/DeviceControlServer.h>
#include <platform/ESP32/NetworkCommissioningDriver.h>
#include <platform/PlatformManager.h>

#include <cstring>

namespace esphome::matter {

ESPHOME_LOG_TAG(TAG, "matter.wifi");

using namespace chip::DeviceLayer::NetworkCommissioning;  // NOLINT(google-build-using-namespace)
using chip::ByteSpan;
using chip::CharSpan;
using chip::DeviceLayer::PlatformMgr;
using chip::app::Clusters::NetworkCommissioningCluster;

static constexpr size_t MIN_PASSWORD_LENGTH = 8;
static constexpr size_t MAX_SCAN_RESULTS = 16;

static MatterWiFi *s_driver = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

template<size_t N> static void copy_span(char (&target)[N], ByteSpan source) {
  const size_t length = std::min(source.size(), N - 1);
  memcpy(target, source.data(), length);
  memset(target + length, 0, N - length);
}

// ========== Cluster ==========
// The SDK creates the network commissioning cluster with its own Wi-Fi driver, and has no option for another one. These
// callbacks create it in the same way with MatterWiFi.

class BreadcrumbTracker final : public chip::app::Clusters::BreadCrumbTracker {
 public:
  void SetBreadCrumb(uint64_t value) override {  // NOLINT(readability-identifier-naming)
    chip::app::Clusters::GeneralCommissioning::Instance()->SetBreadCrumb(value);
  }
};

static BreadcrumbTracker s_breadcrumb_tracker;                                         // NOLINT
static chip::app::LazyRegisteredServerCluster<NetworkCommissioningCluster> s_cluster;  // NOLINT

static void cluster_init(chip::EndpointId endpoint_id) {
  if (!s_cluster.IsConstructed()) {
    s_cluster.Create(endpoint_id, static_cast<WiFiDriver *>(s_driver),
                     NetworkCommissioningCluster::Context{
                         .breadcrumbTracker = s_breadcrumb_tracker,
                         .failSafeContext = chip::Server::GetInstance().GetFailSafeContext(),
                         .platformManager = PlatformMgr(),
                         .deviceControlServer = chip::DeviceLayer::DeviceControlServer::DeviceControlSvr(),
                     });
  }
  CHIP_ERROR err = s_cluster.Cluster().Init();
  if (err == CHIP_NO_ERROR)
    err = esp_matter::data_model::provider::get_instance().registry().Register(s_cluster.Registration());
  if (err != CHIP_NO_ERROR) {
    ESP_LOGE(TAG, "Failed to start: %" CHIP_ERROR_FORMAT, err.Format());
  }
}

static void cluster_shutdown(chip::EndpointId, chip::app::ClusterShutdownType shutdown_type) {
  CHIP_ERROR err =
      esp_matter::data_model::provider::get_instance().registry().Unregister(&s_cluster.Cluster(), shutdown_type);
  if (err != CHIP_NO_ERROR) {
    ESP_LOGW(TAG, "Failed to stop: %" CHIP_ERROR_FORMAT, err.Format());
  }
  s_cluster.Cluster().Deinit();
  if (shutdown_type == chip::app::ClusterShutdownType::kPermanentRemove)
    s_cluster.Destroy();
}

bool MatterWiFi::setup() {
  s_driver = this;
  esp_matter::cluster_t *cluster =
      esp_matter::cluster::get(static_cast<uint16_t>(0), chip::app::Clusters::NetworkCommissioning::Id);
  if (cluster == nullptr ||
      esp_matter::cluster::set_init_and_shutdown_callbacks(cluster, cluster_init, cluster_shutdown) != ESP_OK) {
    ESP_LOGE(TAG, "Failed to set up");
    return false;
  }
  wifi::global_wifi_component->add_scan_results_callback(
      [this](const wifi::wifi_scan_vector_t<wifi::WiFiScanResult> &) { this->scan_done_ = true; });
  return true;
}

// ========== Matter task ==========

bool MatterWiFi::Network::has_ssid(ByteSpan other) const {
  return other.data_equal(ByteSpan(reinterpret_cast<const uint8_t *>(this->ssid), strlen(this->ssid)));
}

void MatterWiFi::request_(Request request) {
  this->requests_ |= request;
  this->parent_->enable_loop_soon_any_context();
}

class CurrentNetworkIterator final : public NetworkIterator {
 public:
  // NOLINTBEGIN(readability-identifier-naming)
  size_t Count() override { return this->has_network_ ? 1 : 0; }
  bool Next(chip::DeviceLayer::NetworkCommissioning::Network &item) override {
    if (this->done_ || !this->has_network_)
      return false;
    item = this->network_;
    this->done_ = true;
    return true;
  }
  void Release() override {}
  // NOLINTEND(readability-identifier-naming)

  void load(const char *staged_ssid) {
    this->network_ = {};
    this->done_ = false;
    wifi_ap_record_t ap;
    const bool connected = esp_wifi_sta_get_ap_info(&ap) == ESP_OK;
    const char *connected_ssid = connected ? reinterpret_cast<const char *>(ap.ssid) : "";
    const char *ssid = staged_ssid[0] != '\0' ? staged_ssid : connected_ssid;
    this->network_.networkIDLen = strnlen(ssid, sizeof(this->network_.networkID));
    memcpy(this->network_.networkID, ssid, this->network_.networkIDLen);
    this->network_.connected = connected && strcmp(ssid, connected_ssid) == 0;
    this->has_network_ = this->network_.networkIDLen != 0;
  }

 protected:
  chip::DeviceLayer::NetworkCommissioning::Network network_{};
  bool has_network_{false};
  bool done_{false};
};

NetworkIterator *MatterWiFi::GetNetworks() {
  static CurrentNetworkIterator s_iterator;  // Only used by the Matter task, one at a time
  s_iterator.load(this->staged_.ssid);
  return &s_iterator;
}

Status MatterWiFi::AddOrUpdateNetwork(ByteSpan ssid, ByteSpan credentials, MutableCharSpan &out_debug_text,
                                      uint8_t &out_network_index) {
  out_debug_text.reduce_size(0);
  out_network_index = 0;
  if (this->staged_.is_set() && !this->staged_.has_ssid(ssid))
    return Status::kBoundsExceeded;
  if (ssid.empty() || ssid.size() >= sizeof(this->staged_.ssid) || credentials.size() >= sizeof(this->staged_.password))
    return Status::kOutOfRange;
  // No password means an open network. Shorter passwords are only possible with WEP, which ESPHome doesn't support.
  if (!credentials.empty() && credentials.size() < MIN_PASSWORD_LENGTH)
    return Status::kOutOfRange;
  copy_span(this->staged_.ssid, ssid);
  copy_span(this->staged_.password, credentials);
  return Status::kSuccess;
}

Status MatterWiFi::RemoveNetwork(ByteSpan network_id, MutableCharSpan &out_debug_text, uint8_t &out_network_index) {
  out_debug_text.reduce_size(0);
  out_network_index = 0;
  if (!this->staged_.has_ssid(network_id))
    return Status::kNetworkIDNotFound;
  // ESPHome stays connected until there is another network. Without one, nobody could reach the device anymore.
  this->staged_ = {};
  return Status::kSuccess;
}

Status MatterWiFi::ReorderNetwork(ByteSpan network_id, uint8_t index, MutableCharSpan &out_debug_text) {
  out_debug_text.reduce_size(0);
  if (!this->staged_.has_ssid(network_id))
    return Status::kNetworkIDNotFound;
  return index == 0 ? Status::kSuccess : Status::kOutOfRange;
}

void MatterWiFi::ScanNetworks(ByteSpan ssid, ScanCallback *callback) {
  this->scan_callback_ = callback;
  {
    LockGuard guard(this->lock_);
    copy_span(this->scan_ssid_, ssid);
  }
  this->request_(REQUEST_SCAN);
}

void MatterWiFi::ConnectNetwork(ByteSpan network_id, ConnectCallback *callback) {
  if (!this->staged_.is_set() || !this->staged_.has_ssid(network_id)) {
    callback->OnResult(Status::kNetworkIDNotFound, CharSpan(), 0);
    return;
  }
  // The SDK's own driver keeps the reason of the last disconnect. Forget the one of an earlier attempt.
  chip::DeviceLayer::ChipDeviceEvent event{};
  event.Type = chip::DeviceLayer::DeviceEventType::kESPSystemEvent;
  event.Platform.ESPSystemEvent.Base = WIFI_EVENT;
  event.Platform.ESPSystemEvent.Id = WIFI_EVENT_STA_DISCONNECTED;
  (void) ESPWiFiDriver::GetInstance().SetLastDisconnectReason(&event);

  this->connect_callback_ = callback;
  {
    LockGuard guard(this->lock_);
    this->requested_ = this->staged_;
  }
  this->request_(REQUEST_CONNECT);
}

CHIP_ERROR MatterWiFi::CommitConfiguration() {
  this->request_(REQUEST_COMMIT);
  return CHIP_NO_ERROR;
}

CHIP_ERROR MatterWiFi::RevertConfiguration() {
  this->staged_ = {};
  this->scan_callback_ = nullptr;
  this->connect_callback_ = nullptr;
  this->requests_ &= static_cast<uint8_t>(~(REQUEST_CONNECT | REQUEST_SCAN));
  this->request_(REQUEST_REVERT);
  return CHIP_NO_ERROR;
}

class ScanResultIterator final : public WiFiScanResponseIterator {
 public:
  explicit ScanResultIterator(const std::vector<WiFiScanResponse> &results) : results_(results) {}
  // NOLINTBEGIN(readability-identifier-naming)
  size_t Count() override { return this->results_.size(); }
  bool Next(WiFiScanResponse &item) override {
    if (this->index_ >= this->results_.size())
      return false;
    item = this->results_[this->index_++];
    return true;
  }
  void Release() override {}
  // NOLINTEND(readability-identifier-naming)

 protected:
  const std::vector<WiFiScanResponse> &results_;
  size_t index_{0};
};

void MatterWiFi::send_scan_result_() {
  std::vector<WiFiScanResponse> results;
  {
    LockGuard guard(this->lock_);
    results.swap(this->scan_result_);
  }
  auto *callback = this->scan_callback_;
  this->scan_callback_ = nullptr;
  if (callback == nullptr)
    return;
  ScanResultIterator iterator(results);
  callback->OnFinished(Status::kSuccess, CharSpan(), &iterator);
}

void MatterWiFi::send_connect_result_() {
  Status status;
  {
    LockGuard guard(this->lock_);
    status = this->connect_status_;
  }
  auto *callback = this->connect_callback_;
  this->connect_callback_ = nullptr;
  if (callback != nullptr)
    callback->OnResult(status, CharSpan(), 0);
}

// ========== Main loop ==========

bool MatterWiFi::loop() {
  const uint8_t requests = this->requests_.exchange(0);
  // In this order, because a new attempt can follow a failed one at once
  if (requests & REQUEST_REVERT)
    this->revert_();
  if (requests & REQUEST_COMMIT)
    this->commit_();
  if (requests & REQUEST_SCAN)
    this->start_scan_();
  if (requests & REQUEST_CONNECT)
    this->start_connect_();

  if (this->activity_ == Activity::SCANNING) {
    if (this->scan_done_ || millis() - this->activity_started_ > SCAN_TIMEOUT_MS)
      this->finish_scan_();
  } else if (this->activity_ == Activity::CONNECTING) {
    this->poll_connect_();
  }
  return this->activity_ != Activity::IDLE;
}

void MatterWiFi::start_scan_() {
  auto *wifi = wifi::global_wifi_component;
  this->activity_ = Activity::SCANNING;
  this->activity_started_ = millis();
  this->scan_done_ = false;
  if (wifi->is_disabled()) {
    this->scan_done_ = true;  // Answer at once, with the results of the last scan
  } else if (!wifi->has_sta()) {
    wifi->start_scanning();
  } else if (wifi->is_connected()) {
    wifi->force_roam_check();
  }
  // Otherwise ESPHome is looking for its own network, so it scans anyway
}

void MatterWiFi::finish_scan_() {
  this->activity_ = Activity::IDLE;
  char ssid[sizeof(this->scan_ssid_)];
  {
    LockGuard guard(this->lock_);
    memcpy(ssid, this->scan_ssid_, sizeof(ssid));
  }
  std::vector<WiFiScanResponse> responses;
  const auto &results = wifi::global_wifi_component->get_scan_result();
  for (const auto &result : results) {
    bool with_auth;
    if (responses.size() == MAX_SCAN_RESULTS)
      break;
    if (!wifi::should_show_scan_entry(results, result, with_auth))
      continue;
    const auto result_ssid = result.get_ssid();
    if (ssid[0] != '\0' && result_ssid != ssid)
      continue;
    WiFiScanResponse response{};
    response.ssidLen = std::min(result_ssid.size(), sizeof(response.ssid));
    memcpy(response.ssid, result_ssid.c_str(), response.ssidLen);
    memcpy(response.bssid, result.get_bssid().data(), sizeof(response.bssid));
    response.channel = result.get_channel();
    response.wiFiBand = response.channel > 14 ? WiFiBand::k5g : WiFiBand::k2g4;
    response.signal = {.type = WirelessSignalType::kdBm, .strength = result.get_rssi()};
    // ESPHome only knows whether there is a password
    if (with_auth) {
      response.security.Set(WiFiSecurity::kWpa2Personal).Set(WiFiSecurity::kWpa3Personal);
    } else {
      response.security.Set(WiFiSecurity::kUnencrypted);
    }
    responses.push_back(response);
  }
  ESP_LOGD(TAG, "Sending %zu networks to the phone", responses.size());
  {
    LockGuard guard(this->lock_);
    this->scan_result_.swap(responses);
  }
  CHIP_ERROR err = PlatformMgr().ScheduleWork(
      [](intptr_t arg) { reinterpret_cast<MatterWiFi *>(arg)->send_scan_result_(); }, reinterpret_cast<intptr_t>(this));
  if (err != CHIP_NO_ERROR) {
    ESP_LOGW(TAG, "Failed to send the networks: %" CHIP_ERROR_FORMAT, err.Format());
  }
}

void MatterWiFi::start_connect_() {
  auto *wifi = wifi::global_wifi_component;
  {
    LockGuard guard(this->lock_);
    this->active_ = this->requested_;
  }
  if (wifi->is_disabled()) {
    ESP_LOGW(TAG, "Wi-Fi is disabled");
    this->finish_connect_(Status::kOtherConnectionFailure);
    return;
  }
  const wifi::WiFiAP current = wifi->get_sta();
  if (wifi->is_connected() && current.get_ssid() == this->active_.ssid &&
      current.get_password() == this->active_.password) {
    this->finish_connect_(Status::kSuccess);
    return;
  }
  ESP_LOGI(TAG, "Connecting to '%s'", this->active_.ssid);
  if (!this->changed_) {
    this->previous_ = current;
    this->changed_ = true;
  }
  this->activity_ = Activity::CONNECTING;
  this->activity_started_ = millis();
  this->was_disconnected_ = !wifi->is_connected();

  wifi::WiFiAP sta{};
  sta.set_ssid(this->active_.ssid);
  sta.set_password(this->active_.password);
  wifi->set_sta(sta);
  wifi->start_connecting(sta);
}

void MatterWiFi::poll_connect_() {
  auto *wifi = wifi::global_wifi_component;
  if (!wifi->is_connected()) {
    this->was_disconnected_ = true;
  } else if (this->was_disconnected_) {
    char ssid[wifi::SSID_BUFFER_SIZE];
    if (strcmp(wifi->wifi_ssid_to(ssid), this->active_.ssid) == 0) {
      this->finish_connect_(Status::kSuccess);
      return;
    }
  }

  const uint32_t elapsed = millis() - this->activity_started_;
  if (elapsed < WRONG_PASSWORD_DELAY_MS)
    return;
  Status status = Status::kOtherConnectionFailure;
  switch (ESPWiFiDriver::GetInstance().GetLastDisconnectReason()) {
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_MIC_FAILURE:
      status = Status::kAuthFailure;
      break;
    case WIFI_REASON_NO_AP_FOUND:
      status = Status::kNetworkNotFound;
      break;
    default:
      break;
  }
  if (elapsed < CONNECT_TIMEOUT_MS && status != Status::kAuthFailure)
    return;
  if (status == Status::kAuthFailure) {
    ESP_LOGW(TAG, "Failed to connect: wrong password");
  } else {
    ESP_LOGW(TAG, "Failed to connect: %s",
             status == Status::kNetworkNotFound ? LOG_STR_LITERAL("network not found") : LOG_STR_LITERAL("timeout"));
  }
  // Stop trying. The phone can ask for another password now.
  wifi->clear_sta();
  this->finish_connect_(status);
}

void MatterWiFi::finish_connect_(Status status) {
  this->activity_ = Activity::IDLE;
  {
    LockGuard guard(this->lock_);
    this->connect_status_ = status;
  }
  CHIP_ERROR err =
      PlatformMgr().ScheduleWork([](intptr_t arg) { reinterpret_cast<MatterWiFi *>(arg)->send_connect_result_(); },
                                 reinterpret_cast<intptr_t>(this));
  if (err != CHIP_NO_ERROR) {
    ESP_LOGW(TAG, "Failed to send the result: %" CHIP_ERROR_FORMAT, err.Format());
  }
}

void MatterWiFi::commit_() {
  if (!this->changed_)
    return;
  ESP_LOGI(TAG, "Saving '%s'", this->active_.ssid);
  wifi::global_wifi_component->save_wifi_sta(this->active_.ssid, this->active_.password);
  this->changed_ = false;
  this->active_ = {};
  this->previous_ = {};
}

void MatterWiFi::revert_() {
  this->activity_ = Activity::IDLE;
  if (!this->changed_)
    return;
  ESP_LOGI(TAG, "Restoring the previous network");
  auto *wifi = wifi::global_wifi_component;
  wifi->clear_sta();
  // Also disconnects, and loads the saved network
  wifi->disable();
  if (!this->previous_.get_ssid().empty() || this->previous_.has_bssid())
    wifi->set_sta(this->previous_);
  wifi->enable();
  this->changed_ = false;
  this->active_ = {};
  this->previous_ = {};
}

}  // namespace esphome::matter
#endif
