#include "matter_cover.h"
#ifdef USE_MATTER_COVER

#include "esphome/core/log.h"

#include <esp_matter.h>

#include <app-common/zap-generated/attributes/Accessors.h>
#include <app/clusters/window-covering-server/window-covering-server.h>

#include <algorithm>
#include <cmath>

namespace esphome::matter {

using namespace chip::app::Clusters;

ESPHOME_LOG_TAG(TAG, "matter.cover");

static constexpr float MATTER_CLOSED = 10000.0f;

static uint16_t to_matter_position(float position) {
  return lroundf((1.0f - std::clamp(position, 0.0f, 1.0f)) * MATTER_CLOSED);
}

static float from_matter_position(uint16_t position) { return 1.0f - position / MATTER_CLOSED; }

class CoverDelegate final : public WindowCovering::Delegate {
 public:
  explicit CoverDelegate(MatterCover *parent) : parent_(parent) {}

  // NOLINTBEGIN(readability-identifier-naming)
  CHIP_ERROR HandleMovement(WindowCovering::WindowCoveringType type) override {
    this->parent_->on_target_position(type == WindowCovering::WindowCoveringType::Tilt);
    return CHIP_NO_ERROR;
  }
  CHIP_ERROR HandleStopMotion() override {
    this->parent_->on_stop();
    return CHIP_NO_ERROR;
  }
  // NOLINTEND(readability-identifier-naming)

 protected:
  MatterCover *parent_;
};

bool MatterCover::create(void *endpoint) {
  using namespace esp_matter::cluster::window_covering;
  this->supports_tilt_ = this->cover_->get_traits().get_supports_tilt();

  esp_matter::endpoint::window_covering::config_t config(chip::to_underlying(WindowCovering::EndProductType::kUnknown));
  config.window_covering.type = chip::to_underlying(this->supports_tilt_ ? WindowCovering::Type::kTiltBlindLiftAndTilt
                                                                         : WindowCovering::Type::kRollerShade);
  config.window_covering.config_status = chip::to_underlying(WindowCovering::ConfigStatus::kOperational);
  // The position feature is also needed for covers that only open and close, because the SDK doesn't call the delegate
  // without it
  config.window_covering.feature_flags = feature::lift::get_id() | feature::position_aware_lift::get_id();
  if (this->supports_tilt_)
    config.window_covering.feature_flags |= feature::tilt::get_id() | feature::position_aware_tilt::get_id();
  config.window_covering.delegate = new CoverDelegate(this);  // NOLINT(cppcoreguidelines-owning-memory)
  return esp_matter::endpoint::window_covering::add(static_cast<esp_matter::endpoint_t *>(endpoint), &config) == ESP_OK;
}

void MatterCover::start() {
  this->cover_->add_on_state_callback([this]() { this->sync_state_(); });
  this->sync_state_();
}

void MatterCover::sync_state_() {
  {
    LockGuard guard{this->lock_};
    this->state_ = {to_matter_position(this->cover_->position), to_matter_position(this->cover_->tilt),
                    this->cover_->current_operation};
  }
  this->request_report_();
}

void MatterCover::on_target_position(bool tilt) {
  chip::app::DataModel::Nullable<chip::Percent100ths> target;
  if (tilt) {
    WindowCovering::Attributes::TargetPositionTiltPercent100ths::Get(this->endpoint_id_, target);
  } else {
    WindowCovering::Attributes::TargetPositionLiftPercent100ths::Get(this->endpoint_id_, target);
  }
  if (target.IsNull())
    return;
  {
    LockGuard guard{this->lock_};
    (tilt ? this->request_.tilt : this->request_.lift) = target.Value();
    this->request_.stop = false;
  }
  this->request_apply_();
}

void MatterCover::on_stop() {
  {
    LockGuard guard{this->lock_};
    this->request_ = {};
    this->request_.stop = true;
  }
  this->request_apply_();
}

void MatterCover::apply() {
  Request request;
  {
    LockGuard guard{this->lock_};
    request = this->request_;
    this->request_ = {};
  }
  auto call = this->cover_->make_call();
  if (request.stop) {
    call.set_command_stop();
  } else {
    if (request.lift.has_value()) {
      float position = from_matter_position(*request.lift);
      if (!this->cover_->get_traits().get_supports_position())
        position = position < 0.5f ? cover::COVER_CLOSED : cover::COVER_OPEN;
      call.set_position(position);
    }
    if (request.tilt.has_value())
      call.set_tilt(from_matter_position(*request.tilt));
  }
  call.perform();
}

void MatterCover::report() {
  State state;
  {
    LockGuard guard{this->lock_};
    state = this->state_;
  }

  auto operational_state = WindowCovering::OperationalState::Stall;
  if (state.operation == cover::COVER_OPERATION_OPENING) {
    operational_state = WindowCovering::OperationalState::MovingUpOrOpen;
  } else if (state.operation == cover::COVER_OPERATION_CLOSING) {
    operational_state = WindowCovering::OperationalState::MovingDownOrClose;
  }

  // A cover that stands still has reached its target, also when ESPHome moved it there. A state that repeats the
  // previous one is ignored, because it can come between a command and the start of the movement.
  if (state.operation == cover::COVER_OPERATION_IDLE) {
    const bool has_stopped = !this->reported_.has_value() || this->reported_->operation != cover::COVER_OPERATION_IDLE;
    auto report_target = [this](uint32_t attribute_id, uint16_t position) {
      auto value = esp_matter_nullable_uint16(position);
      esp_matter::attribute::report(this->endpoint_id_, WindowCovering::Id, attribute_id, &value);
    };
    if (has_stopped || this->reported_->lift != state.lift)
      report_target(WindowCovering::Attributes::TargetPositionLiftPercent100ths::Id, state.lift);
    if (this->supports_tilt_ && (has_stopped || this->reported_->tilt != state.tilt))
      report_target(WindowCovering::Attributes::TargetPositionTiltPercent100ths::Id, state.tilt);
  }
  WindowCovering::LiftPositionSet(this->endpoint_id_, chip::app::DataModel::MakeNullable(state.lift));
  if (this->supports_tilt_)
    WindowCovering::TiltPositionSet(this->endpoint_id_, chip::app::DataModel::MakeNullable(state.tilt));
  WindowCovering::OperationalStateSet(this->endpoint_id_, WindowCovering::OperationalStatus::kLift, operational_state);
  this->reported_ = state;
}

void MatterCover::dump_config() const {
  ESP_LOGCONFIG(TAG, "  Endpoint %u: cover '%s'", this->endpoint_id_, LOG_STR_ARG(this->cover_->get_log_name()));
}

}  // namespace esphome::matter
#endif
