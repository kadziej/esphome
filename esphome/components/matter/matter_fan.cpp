#include "matter_fan.h"
#ifdef USE_MATTER_FAN

#include "esphome/core/log.h"

#include <esp_matter.h>

#include <app/clusters/fan-control-server/CodegenIntegration.h>

#include <algorithm>

namespace esphome::matter {

using namespace chip::app::Clusters;
using chip::Protocols::InteractionModel::Status;

ESPHOME_LOG_TAG(TAG, "matter.fan");

static constexpr int MAX_PERCENT = 100;

class FanDelegate final : public FanControl::Delegate {
 public:
  explicit FanDelegate(MatterFan *parent) : parent_(parent) {}

  // NOLINTBEGIN(readability-identifier-naming)
  Status HandleStep(FanControl::StepDirectionEnum direction, bool wrap, bool lowest_off) override {
    this->parent_->on_step(direction == FanControl::StepDirectionEnum::kIncrease, wrap, lowest_off);
    return Status::Success;
  }
  void OnFanDriveStateChanged(const FanControl::FanDriveState &state) override {
    // The SDK also sets the percentage when a controller sets a mode such as "low"
    if (!state.percentSetting.IsNull())
      this->parent_->on_percent(state.percentSetting.Value());
  }
  void OnRockSettingChanged(chip::BitMask<FanControl::RockBitmap> value) override {
    this->parent_->on_oscillating(value.HasAny());
  }
  void OnAirflowDirectionChanged(FanControl::AirflowDirectionEnum value) override {
    this->parent_->on_reverse(value == FanControl::AirflowDirectionEnum::kReverse);
  }
  // NOLINTEND(readability-identifier-naming)

 protected:
  MatterFan *parent_;
};

bool MatterFan::create(void *endpoint) {
  namespace feature = esp_matter::cluster::fan_control::feature;
  using Sequence = FanControl::FanModeSequenceEnum;
  auto *matter_endpoint = static_cast<esp_matter::endpoint_t *>(endpoint);

  const auto traits = this->fan_->get_traits();
  this->supports_speed_ = traits.supports_speed() && traits.supported_speed_count() > 0;
  this->supports_oscillation_ = traits.supports_oscillation();
  this->supports_direction_ = traits.supports_direction();
  this->speed_count_ = this->supports_speed_ ? traits.supported_speed_count() : 1;

  esp_matter::endpoint::fan::config_t config;
  config.fan_control.delegate = new FanDelegate(this);  // NOLINT(cppcoreguidelines-owning-memory)
  config.fan_control.fan_mode_sequence = chip::to_underlying(this->speed_count_ == 1   ? Sequence::kOffHigh
                                                             : this->speed_count_ == 2 ? Sequence::kOffLowHigh
                                                                                       : Sequence::kOffLowMedHigh);
  if (esp_matter::endpoint::fan::add(matter_endpoint, &config) != ESP_OK)
    return false;

  esp_matter::cluster_t *cluster = esp_matter::cluster::get(matter_endpoint, FanControl::Id);
  if (this->supports_speed_ && feature::step::add(cluster) != ESP_OK)
    return false;
  if (this->supports_oscillation_) {
    feature::rocking::config_t rocking_config;
    rocking_config.rock_support = chip::to_underlying(FanControl::RockBitmap::kRockLeftRight);
    if (feature::rocking::add(cluster, &rocking_config) != ESP_OK)
      return false;
  }
  if (this->supports_direction_) {
    feature::airflow_direction::config_t direction_config;
    if (feature::airflow_direction::add(cluster, &direction_config) != ESP_OK)
      return false;
  }
  return true;
}

void MatterFan::start() {
  this->fan_->add_on_state_callback([this]() { this->sync_state_(); });
  this->sync_state_();
}

int MatterFan::percent_to_speed_(uint8_t percent) const {
  return (percent * this->speed_count_ + MAX_PERCENT - 1) / MAX_PERCENT;
}

uint8_t MatterFan::speed_to_percent_(int speed) const {
  return std::clamp(speed * MAX_PERCENT / this->speed_count_, 1, MAX_PERCENT);
}

void MatterFan::sync_state_() {
  {
    LockGuard guard{this->lock_};
    // What a controller changed in the meantime is newer. The next apply() handles it.
    if (this->changed_ & CHANGED_PERCENT) {
      // Keep it
    } else if (!this->fan_->state) {
      this->state_.percent = 0;
    } else if (!this->supports_speed_) {
      this->state_.percent = MAX_PERCENT;
    } else if (this->percent_to_speed_(this->state_.percent) != this->fan_->speed) {
      // Several percentages can give the same speed, so the one that a controller sent is kept
      this->state_.percent = this->speed_to_percent_(this->fan_->speed);
    }
    if (!(this->changed_ & CHANGED_OSCILLATING))
      this->state_.oscillating = this->fan_->oscillating;
    if (!(this->changed_ & CHANGED_REVERSE))
      this->state_.reverse = this->fan_->direction == fan::FanDirection::REVERSE;
  }
  this->request_report_();
}

void MatterFan::on_percent(uint8_t percent) {
  if (this->reporting_)
    return;
  {
    LockGuard guard{this->lock_};
    this->state_.percent = percent;
    this->changed_ |= CHANGED_PERCENT;
  }
  this->request_apply_();
}

void MatterFan::on_oscillating(bool oscillating) {
  if (this->reporting_)
    return;
  {
    LockGuard guard{this->lock_};
    this->state_.oscillating = oscillating;
    this->changed_ |= CHANGED_OSCILLATING;
  }
  this->request_apply_();
}

void MatterFan::on_reverse(bool reverse) {
  if (this->reporting_)
    return;
  {
    LockGuard guard{this->lock_};
    this->state_.reverse = reverse;
    this->changed_ |= CHANGED_REVERSE;
  }
  this->request_apply_();
}

void MatterFan::on_step(bool increase, bool wrap, bool lowest_off) {
  {
    LockGuard guard{this->lock_};
    const int lowest = lowest_off ? 0 : 1;
    int speed = this->percent_to_speed_(this->state_.percent) + (increase ? 1 : -1);
    if (speed > this->speed_count_) {
      speed = wrap ? lowest : this->speed_count_;
    } else if (speed < lowest) {
      speed = wrap ? this->speed_count_ : lowest;
    }
    this->state_.percent = speed == 0 ? 0 : this->speed_to_percent_(speed);
    this->changed_ |= CHANGED_PERCENT;
  }
  this->request_apply_();
}

void MatterFan::apply() {
  State state;
  uint8_t changed;
  {
    LockGuard guard{this->lock_};
    state = this->state_;
    changed = this->changed_;
    this->changed_ = 0;
  }
  auto call = this->fan_->make_call();
  if (changed & CHANGED_PERCENT) {
    call.set_state(state.percent != 0);
    if (state.percent != 0 && this->supports_speed_)
      call.set_speed(this->percent_to_speed_(state.percent));
  }
  if (changed & CHANGED_OSCILLATING)
    call.set_oscillating(state.oscillating);
  if (changed & CHANGED_REVERSE)
    call.set_direction(state.reverse ? fan::FanDirection::REVERSE : fan::FanDirection::FORWARD);
  call.perform();
  this->sync_state_();
}

void MatterFan::report() {
  State state;
  {
    LockGuard guard{this->lock_};
    state = this->state_;
  }
  auto *cluster = FanControl::FindClusterOnEndpoint(this->endpoint_id_);
  if (cluster == nullptr)
    return;
  // The setters call the delegate too
  this->reporting_ = true;
  cluster->SetPercentSetting(chip::app::DataModel::MakeNullable(state.percent));
  cluster->SetPercentCurrent(state.percent);
  if (this->supports_oscillation_) {
    chip::BitMask<FanControl::RockBitmap> rock_setting;
    if (state.oscillating)
      rock_setting.Set(FanControl::RockBitmap::kRockLeftRight);
    cluster->SetRockSetting(rock_setting);
  }
  if (this->supports_direction_) {
    cluster->SetAirflowDirection(state.reverse ? FanControl::AirflowDirectionEnum::kReverse
                                               : FanControl::AirflowDirectionEnum::kForward);
  }
  this->reporting_ = false;
}

void MatterFan::dump_config() const {
  ESP_LOGCONFIG(TAG, "  Endpoint %u: fan '%s'", this->endpoint_id_, LOG_STR_ARG(this->fan_->get_log_name()));
}

}  // namespace esphome::matter
#endif
