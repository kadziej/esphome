#pragma once
#include "esphome/core/defines.h"
#ifdef USE_MATTER_FAN

#include "esphome/components/fan/fan.h"
#include "matter_endpoint.h"

namespace esphome::matter {

class MatterFan final : public MatterEndpoint {
 public:
  explicit MatterFan(fan::Fan *fan) : fan_(fan) {}

  bool create(void *endpoint) override;
  void start() override;
  void report() override;
  void apply() override;
  void dump_config() const override;

  // ========== INTERNAL METHODS ==========
  /// Matter task: a controller changed the speed.
  void on_percent(uint8_t percent);
  /// Matter task: a controller changed the oscillation.
  void on_oscillating(bool oscillating);
  /// Matter task: a controller changed the direction.
  void on_reverse(bool reverse);
  /// Matter task: a controller changed the speed by one step.
  void on_step(bool increase, bool wrap, bool lowest_off);

 protected:
  struct State {
    uint8_t percent;  // 0 is off
    bool oscillating;
    bool reverse;
  };
  enum ChangedFlags : uint8_t {
    CHANGED_PERCENT = 1 << 0,
    CHANGED_OSCILLATING = 1 << 1,
    CHANGED_REVERSE = 1 << 2,
  };

  void sync_state_();
  int percent_to_speed_(uint8_t percent) const;
  uint8_t speed_to_percent_(int speed) const;

  fan::Fan *fan_;
  State state_{};       // Guarded by lock_
  uint8_t changed_{0};  // Guarded by lock_: what a controller changed since the last apply()
  int speed_count_{1};
  bool supports_speed_{false};
  bool supports_oscillation_{false};
  bool supports_direction_{false};
  bool reporting_{false};  // Only used by the Matter task
};

}  // namespace esphome::matter
#endif
