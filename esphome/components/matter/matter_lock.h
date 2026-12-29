#pragma once
#include "esphome/core/defines.h"
#ifdef USE_MATTER_LOCK

#include "esphome/components/lock/lock.h"
#include "matter_endpoint.h"

namespace esphome::matter {

class MatterLock final : public MatterEndpoint {
 public:
  explicit MatterLock(lock::Lock *a_lock) : entity_(a_lock) {}

  bool create(void *endpoint) override;
  void start() override;
  void on_attribute(uint32_t cluster_id, uint32_t attribute_id, optional<uint32_t> value) override;
  void report() override;
  void apply() override;
  void dump_config() const override;

 protected:
  lock::Lock *entity_;
  std::atomic<lock::LockState> state_{lock::LOCK_STATE_NONE};
  std::atomic<bool> requested_locked_{false};
};

}  // namespace esphome::matter
#endif
