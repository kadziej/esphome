#include "matter_component.h"
#ifdef USE_MATTER

#include "esphome/core/application.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"
#include "matter_commissioning.h"
#ifdef USE_MATTER_WIFI
#include "esphome/components/wifi/wifi_component.h"
#endif

#include <esp_matter.h>

#include <app/server/CommissioningWindowManager.h>
#include <app/server/Server.h>
#include <lib/support/logging/CHIPLogging.h>
#include <platform/PlatformManager.h>

#include <cinttypes>
#include <cstdarg>
#include <cstdio>

namespace esphome::matter {

ESPHOME_LOG_TAG(TAG, "matter");
ESPHOME_LOG_TAG(TAG_CHIP, "matter.chip");

MatterComponent *global_matter_component = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

// The SDK's own log function writes to the UART directly and bypasses ESPHome's logger
static void log_chip_message(const char *module, uint8_t category, const char *format, va_list args) {
  int level = ESPHOME_LOG_LEVEL_VERBOSE;
  if (category == chip::Logging::kLogCategory_Error) {
    level = ESPHOME_LOG_LEVEL_WARN;
  } else if (category == chip::Logging::kLogCategory_Progress) {
    level = ESPHOME_LOG_LEVEL_DEBUG;
  }
  char message[192];
  vsnprintf(message, sizeof(message), format, args);
  esp_log_printf_(level, TAG_CHIP, __LINE__, ESPHOME_LOG_FORMAT("%s: %s"), module, message);
}

// Matter task or, for calls made while it is locked, any other task
static esp_err_t attribute_callback(esp_matter::attribute::callback_type_t type, uint16_t endpoint_id,
                                    uint32_t cluster_id, uint32_t attribute_id, esp_matter_attr_val_t *val, void *) {
  if (type != esp_matter::attribute::POST_UPDATE)
    return ESP_OK;
  optional<uint32_t> value;
  switch (static_cast<int>(val->type)) {
    case ESP_MATTER_VAL_TYPE_BOOLEAN:
      value = val->val.b;
      break;
    case ESP_MATTER_VAL_TYPE_UINT8:
    case ESP_MATTER_VAL_TYPE_ENUM8:
      value = val->val.u8;
      break;
    case ESP_MATTER_VAL_TYPE_UINT16:
      value = val->val.u16;
      break;
    case ESP_MATTER_VAL_TYPE_NULLABLE_UINT8:
      if (val->val.u8 != UINT8_MAX)
        value = val->val.u8;
      break;
    default:
      return ESP_OK;  // No endpoint uses other types
  }
  global_matter_component->on_attribute(endpoint_id, cluster_id, attribute_id, value);
  return ESP_OK;
}

// Matter task
static void event_callback(const chip::DeviceLayer::ChipDeviceEvent *event, intptr_t) {
  using namespace chip::DeviceLayer;
  switch (event->Type) {
    case DeviceEventType::kServerReady:
      global_matter_component->update_fabric_count();
      break;
    case DeviceEventType::kCommissioningWindowOpened:
      ESP_LOGI(TAG, "Pairing enabled");
      break;
    case DeviceEventType::kCommissioningWindowClosed:
      ESP_LOGI(TAG, "Pairing disabled");
      break;
    case DeviceEventType::kCommissioningSessionStarted:
      ESP_LOGI(TAG, "Pairing started");
      break;
    case DeviceEventType::kCommissioningComplete:
      ESP_LOGI(TAG, "Pairing complete");
      global_matter_component->update_fabric_count();
      break;
    case DeviceEventType::kFailSafeTimerExpired:
      ESP_LOGW(TAG, "Pairing failed: timeout");
      global_matter_component->update_fabric_count();
      break;
    case DeviceEventType::kFabricRemoved: {
      ESP_LOGI(TAG, "Controller removed");
      global_matter_component->update_fabric_count();
      auto &window_manager = chip::Server::GetInstance().GetCommissioningWindowManager();
      if (!global_matter_component->is_commissioned() && !window_manager.IsCommissioningWindowOpen()) {
        // Without this, the device can't be paired again before it restarts
        CHIP_ERROR err = window_manager.OpenBasicCommissioningWindow();
        if (err != CHIP_NO_ERROR) {
          ESP_LOGE(TAG, "Failed to enable pairing: %" CHIP_ERROR_FORMAT, err.Format());
        }
      }
      break;
    }
    default:
      break;
  }
}

void MatterComponent::setup() {
  global_matter_component = this;
  chip::Logging::SetLogRedirectCallback(log_chip_message);

  if (!setup_commissioning() || !this->create_endpoints_()) {
    this->mark_failed();
    return;
  }

  esp_err_t err = esp_matter::start(event_callback);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Failed to start: %s", esp_err_to_name(err));
    this->mark_failed();
    return;
  }

  this->started_ = true;
  for (auto *endpoint : this->endpoints_)
    endpoint->start();
  this->disable_loop();

  // The log is often opened after the device has started
  this->set_interval(PAIRING_CODE_INTERVAL_MS, [this]() {
    if (!this->is_commissioned())
      dump_commissioning_config(false);
  });
}

// endpoint::create() numbers endpoints in order of creation. Controllers identify an entity by its endpoint ID, so the
// ID must not change when endpoints are added or removed. endpoint::resume() uses a given ID, but only one that is
// lower than a counter in the node, and the SDK has no function to change that counter before Matter starts.
static bool allow_any_endpoint_id(esp_matter::node_t *node) {
  struct NodeLayout {
    void *endpoint_list;
    uint16_t min_unused_endpoint_id;
  };
  auto *layout = reinterpret_cast<NodeLayout *>(node);
  // Only the root endpoint, which has ID 0, exists now
  if (layout->endpoint_list != esp_matter::endpoint::get_first(node) || layout->min_unused_endpoint_id != 1) {
    ESP_LOGE(TAG, "Unsupported esp_matter version");
    return false;
  }
  layout->min_unused_endpoint_id = UINT16_MAX;
  return true;
}

// The SDK writes attributes like the level to the flash on every change, so also for each step of a transition. That is
// slow and wears out the flash, and it is not needed because ESPHome restores the state of its entities.
// Attributes that a controller can write are settings, which only the SDK stores.
static void disable_state_persistence(esp_matter::endpoint_t *endpoint) {
  constexpr uint16_t RELEVANT_FLAGS = esp_matter::ATTRIBUTE_FLAG_NONVOLATILE | esp_matter::ATTRIBUTE_FLAG_WRITABLE |
                                      esp_matter::ATTRIBUTE_FLAG_MANAGED_INTERNALLY;
  for (auto *cluster = esp_matter::cluster::get_first(endpoint); cluster != nullptr;
       cluster = esp_matter::cluster::get_next(cluster)) {
    for (auto *attribute = esp_matter::attribute::get_first(cluster); attribute != nullptr;
         attribute = esp_matter::attribute::get_next(attribute)) {
      const uint16_t flags = esp_matter::attribute::get_flags(attribute);
      if ((flags & RELEVANT_FLAGS) != esp_matter::ATTRIBUTE_FLAG_NONVOLATILE)
        continue;
      // The SDK has no function to change the flags, which are the first field
      auto *stored_flags = reinterpret_cast<uint16_t *>(attribute);
      if (*stored_flags == flags) {
        *stored_flags = flags & ~esp_matter::ATTRIBUTE_FLAG_NONVOLATILE;
      } else {
        esp_matter::attribute::set_deferred_persistence(attribute);
      }
    }
  }
}

bool MatterComponent::create_endpoints_() {
  esp_matter::node::config_t node_config;
  esp_matter::node_t *node = esp_matter::node::create(&node_config, attribute_callback, nullptr);
  if (node == nullptr) {
    ESP_LOGE(TAG, "Failed to create node");
    return false;
  }
  // Attributes that exist only if they are created here. The values come from matter_commissioning.cpp.
  esp_matter::cluster_t *information =
      esp_matter::cluster::get(static_cast<uint16_t>(0), chip::app::Clusters::BasicInformation::Id);
  esp_matter::cluster::basic_information::attribute::create_serial_number(information, nullptr, 0);
#ifdef USE_MATTER_BLUETOOTH
  if (!this->wifi_.setup())
    return false;
#endif
  if (!allow_any_endpoint_id(node))
    return false;
  for (auto *endpoint : this->endpoints_) {
    uint16_t endpoint_id = endpoint->get_endpoint_id();
    esp_matter::endpoint_t *matter_endpoint =
        esp_matter::endpoint::resume(node, esp_matter::ENDPOINT_FLAG_NONE, endpoint_id, nullptr);
    if (matter_endpoint == nullptr || !endpoint->create(matter_endpoint)) {
      ESP_LOGE(TAG, "Failed to create endpoint %u", endpoint_id);
      return false;
    }
    disable_state_persistence(matter_endpoint);
  }
  return true;
}

void MatterComponent::loop() {
  // Disabled first, so that a request made while the loop below runs enables it again
  this->disable_loop();
  for (auto *endpoint : this->endpoints_)
    endpoint->apply_if_requested();
#ifdef USE_MATTER_BLUETOOTH
  if (this->wifi_.loop())
    this->enable_loop();
#endif
}

void MatterComponent::on_attribute(uint16_t endpoint_id, uint32_t cluster_id, uint32_t attribute_id,
                                   optional<uint32_t> value) {
  if (!this->started_)
    return;
  for (auto *endpoint : this->endpoints_) {
    if (endpoint->get_endpoint_id() == endpoint_id) {
      endpoint->on_attribute(cluster_id, attribute_id, value);
      return;
    }
  }
}

void MatterComponent::schedule_reports() {
  if (this->reports_scheduled_.exchange(true))
    return;
  CHIP_ERROR err = chip::DeviceLayer::PlatformMgr().ScheduleWork(
      [](intptr_t arg) { reinterpret_cast<MatterComponent *>(arg)->report_(); }, reinterpret_cast<intptr_t>(this));
  if (err != CHIP_NO_ERROR) {
    // The event queue is full
    this->reports_scheduled_ = false;
    this->set_timeout(REPORT_RETRY_TIMEOUT, REPORT_RETRY_DELAY_MS, [this]() { this->schedule_reports(); });
  }
}

void MatterComponent::report_() {
  // Cleared first, so that a state change during the loop below schedules another run
  this->reports_scheduled_ = false;
  for (auto *endpoint : this->endpoints_)
    endpoint->report_if_requested();
}

void MatterComponent::update_fabric_count() {
  this->fabric_count_ = chip::Server::GetInstance().GetFabricTable().FabricCount();
}

void MatterComponent::factory_reset() {
  if (!this->started_) {
    ESP_LOGE(TAG, "Can't reset before Matter has started");
    return;
  }
  ESP_LOGW(TAG, "Erasing Matter data and restarting");
#ifdef USE_MATTER_WIFI
  wifi::global_wifi_component->forget_saved_sta();
#endif
  // The SDK restarts the device by itself. The shutdown hooks can't run before that, because they stop mDNS, which the
  // SDK still uses to remove the controllers.
  global_preferences->sync();
  chip::DeviceLayer::PlatformMgr().LockChipStack();
  esp_err_t err = esp_matter::factory_reset();
  chip::DeviceLayer::PlatformMgr().UnlockChipStack();
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Failed to erase Matter data: %s", esp_err_to_name(err));
    App.reboot();
  }
}

void MatterComponent::on_safe_shutdown() {
  // Never unlocked: the Matter task must not run anymore when the mdns and network components shut down
  if (this->started_)
    chip::DeviceLayer::PlatformMgr().LockChipStack();
}

void MatterComponent::open_commissioning_window(uint32_t timeout_s) {
  if (!this->started_) {
    ESP_LOGE(TAG, "Can't enable pairing before Matter has started");
    return;
  }
  chip::DeviceLayer::PlatformMgr().LockChipStack();
  auto &window_manager = chip::Server::GetInstance().GetCommissioningWindowManager();
  CHIP_ERROR err = CHIP_NO_ERROR;
  if (!window_manager.IsCommissioningWindowOpen())
    err = window_manager.OpenBasicCommissioningWindow(chip::System::Clock::Seconds32(timeout_s));
  chip::DeviceLayer::PlatformMgr().UnlockChipStack();
  if (err != CHIP_NO_ERROR) {
    ESP_LOGE(TAG, "Failed to enable pairing: %" CHIP_ERROR_FORMAT, err.Format());
  }
}

void MatterComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "Matter:");
  if (this->is_failed()) {
    ESP_LOGE(TAG, "  Setup failed");
    return;
  }
  ESP_LOGCONFIG(TAG, "  Paired controllers: %u", this->fabric_count_.load());
  // Not for a paired device, because the code only works again after enabling pairing
  dump_commissioning_config(!this->is_commissioned());
  for (auto *endpoint : this->endpoints_)
    endpoint->dump_config();
}

void MatterEndpoint::request_apply_() {
  this->apply_requested_ = true;
  this->parent_->enable_loop_soon_any_context();
}

void MatterEndpoint::request_report_() {
  this->report_requested_ = true;
  this->parent_->schedule_reports();
}

}  // namespace esphome::matter
#endif
