#pragma once
#include "esphome/core/defines.h"
#ifdef USE_MATTER_COVER

#include "esphome/components/cover/cover.h"
#include "matter_endpoint.h"

namespace esphome::matter {

class MatterCover final : public MatterEndpoint {
 public:
  explicit MatterCover(cover::Cover *cover) : cover_(cover) {}

  bool create(void *endpoint) override;
  void start() override;
  void report() override;
  void apply() override;
  void dump_config() const override;

  // ========== INTERNAL METHODS ==========
  /// Matter task: a controller changed the target position, which is stored in the data model.
  void on_target_position(bool tilt);
  /// Matter task: a controller stopped the cover.
  void on_stop();

 protected:
  /// Matter positions are in 0.01 % and 0 is open.
  struct State {
    uint16_t lift;
    uint16_t tilt;
    cover::CoverOperation operation;
  };
  struct Request {
    optional<uint16_t> lift;
    optional<uint16_t> tilt;
    bool stop{false};
  };

  void sync_state_();

  cover::Cover *cover_;
  State state_{};      // Guarded by lock_
  Request request_{};  // Guarded by lock_
  optional<State> reported_{};
  bool supports_tilt_{false};
};

}  // namespace esphome::matter
#endif
