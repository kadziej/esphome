#pragma once
#include "esphome/core/defines.h"
#ifdef USE_MATTER

#include "esphome/core/helpers.h"

#include <atomic>
#include <cstdint>

namespace esphome::matter {

class MatterComponent;

/** One Matter endpoint, backed by one ESPHome entity.
 *
 * ESPHome entities may only be used from the main loop and the Matter data model only from the Matter task. An endpoint
 * passes state between the two, always as a snapshot that is guarded by lock_:
 *  - Matter to ESPHome: on_attribute() or a cluster callback stores the request on the Matter task and calls
 *    request_apply_(). Later, apply() performs it from the main loop.
 *  - ESPHome to Matter: the entity's state callback stores the state on the main loop and calls request_report_().
 *    Later, report() writes it to the data model from the Matter task.
 * Both directions coalesce, so only the latest state is processed.
 */
class MatterEndpoint {
 public:
  void set_parent(MatterComponent *parent) { this->parent_ = parent; }
  void set_endpoint_id(uint16_t endpoint_id) { this->endpoint_id_ = endpoint_id; }
  uint16_t get_endpoint_id() const { return this->endpoint_id_; }

  /// Add the device type and its clusters to the esp_matter endpoint. Called from setup, before Matter starts.
  virtual bool create(void *endpoint) = 0;
  /// Subscribe to the entity and report its current state. Called from setup, after Matter has started.
  virtual void start() = 0;
  /// Matter task: an attribute was changed by a controller. Null values are passed as an empty optional.
  virtual void on_attribute(uint32_t cluster_id, uint32_t attribute_id, optional<uint32_t> value) {}
  /// Matter task: write the latest entity state to the data model.
  virtual void report() = 0;
  /// Main loop: perform the latest request from a controller.
  virtual void apply() {}
  virtual void dump_config() const = 0;

  /// Main loop: call apply() if a controller requested something.
  void apply_if_requested() {
    if (this->apply_requested_.exchange(false))
      this->apply();
  }
  /// Matter task: call report() if the entity changed.
  void report_if_requested() {
    if (this->report_requested_.exchange(false))
      this->report();
  }

 protected:
  /// Any task: make the main loop call apply().
  void request_apply_();
  /// Main loop: make the Matter task call report().
  void request_report_();

  MatterComponent *parent_{nullptr};
  Mutex lock_;
  uint16_t endpoint_id_{0};
  std::atomic<bool> apply_requested_{false};
  std::atomic<bool> report_requested_{false};
};

}  // namespace esphome::matter
#endif
