#pragma once
#include "esphome/core/defines.h"
#ifdef USE_MATTER_BINARY_SENSOR

#include "esphome/components/binary_sensor/binary_sensor.h"
#include "matter_endpoint.h"

namespace esphome::matter {

enum class BinarySensorDeviceType : uint8_t {
  CONTACT,
  OCCUPANCY,
  WATER_LEAK,
  WATER_FREEZE,
  RAIN,
};

class MatterBinarySensor final : public MatterEndpoint {
 public:
  MatterBinarySensor(binary_sensor::BinarySensor *sensor, BinarySensorDeviceType device_type)
      : sensor_(sensor), device_type_(device_type) {}

  bool create(void *endpoint) override;
  void start() override;
  void report() override;
  void dump_config() const override;

 protected:
  binary_sensor::BinarySensor *sensor_;
  std::atomic<bool> state_{false};
  BinarySensorDeviceType device_type_;
};

}  // namespace esphome::matter
#endif
