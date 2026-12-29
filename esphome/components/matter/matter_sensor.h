#pragma once
#include "esphome/core/defines.h"
#ifdef USE_MATTER_SENSOR

#include "esphome/components/sensor/sensor.h"
#include "matter_endpoint.h"

namespace esphome::matter {

enum class SensorDeviceType : uint8_t {
  TEMPERATURE,  // °C
  HUMIDITY,     // %
  PRESSURE,     // hPa
  ILLUMINANCE,  // lx
  FLOW,         // m³/h
};

class MatterSensor final : public MatterEndpoint {
 public:
  /// The state of the sensor is converted to the unit of the device type: state * multiplier + offset
  MatterSensor(sensor::Sensor *sensor, SensorDeviceType device_type, float multiplier, float offset)
      : sensor_(sensor), multiplier_(multiplier), offset_(offset), device_type_(device_type) {}

  bool create(void *endpoint) override;
  void start() override;
  void report() override;
  void dump_config() const override;

 protected:
  sensor::Sensor *sensor_;
  float multiplier_;
  float offset_;
  std::atomic<float> state_{NAN};
  SensorDeviceType device_type_;
};

}  // namespace esphome::matter
#endif
