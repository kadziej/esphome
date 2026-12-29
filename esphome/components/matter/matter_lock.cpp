#include "matter_lock.h"
#ifdef USE_MATTER_LOCK

#include "esphome/core/log.h"
#include "matter_component.h"

#include <esp_matter.h>

#include <app-common/zap-generated/callback.h>
#include <app/clusters/door-lock-server/door-lock-server.h>

using namespace chip::app::Clusters;
using DoorLock::DlLockState;

// The SDK calls the functions below by name.
// NOLINTBEGIN(readability-identifier-naming)

void emberAfDoorLockClusterInitCallback(chip::EndpointId endpoint_id) {
  DoorLockServer::Instance().InitServer(endpoint_id);
}

// The SDK has already checked that the controller has access. PIN codes aren't supported, so the SDK doesn't ask for
// one.
static bool request_lock_state(chip::EndpointId endpoint_id, DlLockState state) {
  esphome::matter::global_matter_component->on_attribute(endpoint_id, DoorLock::Id, DoorLock::Attributes::LockState::Id,
                                                         static_cast<uint32_t>(state));
  return true;
}

bool emberAfPluginDoorLockOnDoorLockCommand(chip::EndpointId endpoint_id,
                                            const chip::app::DataModel::Nullable<chip::FabricIndex> &,
                                            const chip::app::DataModel::Nullable<chip::NodeId> &,
                                            const chip::Optional<chip::ByteSpan> &, DoorLock::OperationErrorEnum &) {
  return request_lock_state(endpoint_id, DlLockState::kLocked);
}

bool emberAfPluginDoorLockOnDoorUnlockCommand(chip::EndpointId endpoint_id,
                                              const chip::app::DataModel::Nullable<chip::FabricIndex> &,
                                              const chip::app::DataModel::Nullable<chip::NodeId> &,
                                              const chip::Optional<chip::ByteSpan> &, DoorLock::OperationErrorEnum &) {
  return request_lock_state(endpoint_id, DlLockState::kUnlocked);
}
// NOLINTEND(readability-identifier-naming)

namespace esphome::matter {

ESPHOME_LOG_TAG(TAG, "matter.lock");

bool MatterLock::create(void *endpoint) {
  esp_matter::endpoint::door_lock::config_t config;
  config.door_lock.lock_state = nullptr;
  config.door_lock.lock_type = chip::to_underlying(DoorLock::DlLockType::kOther);
  config.door_lock.actuator_enabled = true;
  return esp_matter::endpoint::door_lock::add(static_cast<esp_matter::endpoint_t *>(endpoint), &config) == ESP_OK;
}

void MatterLock::start() {
  this->entity_->add_on_state_callback([this](lock::LockState state) {
    this->state_ = state;
    this->request_report_();
  });
  this->state_ = this->entity_->state;
  this->request_report_();
}

void MatterLock::on_attribute(uint32_t cluster_id, uint32_t, optional<uint32_t> value) {
  if (cluster_id != DoorLock::Id || !value.has_value())
    return;
  this->requested_locked_ = *value == chip::to_underlying(DlLockState::kLocked);
  this->request_apply_();
}

void MatterLock::apply() {
  auto call = this->entity_->make_call();
  call.set_state(this->requested_locked_ ? lock::LOCK_STATE_LOCKED : lock::LOCK_STATE_UNLOCKED);
  call.perform();
}

void MatterLock::report() {
  DlLockState state;
  switch (this->state_.load()) {
    case lock::LOCK_STATE_LOCKED:
      state = DlLockState::kLocked;
      break;
    case lock::LOCK_STATE_UNLOCKED:
    case lock::LOCK_STATE_OPEN:
      state = DlLockState::kUnlocked;
      break;
    case lock::LOCK_STATE_JAMMED:
      state = DlLockState::kNotFullyLocked;
      break;
    default:
      return;  // Matter only knows the states above, so the previous one is kept while the lock moves
  }
  if (!DoorLockServer::Instance().SetLockState(this->endpoint_id_, state)) {
    ESP_LOGW(TAG, "Endpoint %u: failed to update", this->endpoint_id_);
  }
}

void MatterLock::dump_config() const {
  ESP_LOGCONFIG(TAG, "  Endpoint %u: lock '%s'", this->endpoint_id_, LOG_STR_ARG(this->entity_->get_log_name()));
}

}  // namespace esphome::matter
#endif
