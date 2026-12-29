#include "matter_sensor.h"
#ifdef USE_MATTER_SENSOR

#include "esphome/core/log.h"

#include <esp_matter.h>

#ifdef USE_MATTER_TEMPERATURE_MEASUREMENT
#include <data_model_provider/clusters/temperature_measurement/integration.h>
#endif
#ifdef USE_MATTER_RELATIVE_HUMIDITY_MEASUREMENT
#include <data_model_provider/clusters/relative_humidity_measurement/integration.h>
#endif
#ifdef USE_MATTER_PRESSURE_MEASUREMENT
#include <data_model_provider/clusters/pressure_measurement/integration.h>
#endif
#ifdef USE_MATTER_ILLUMINANCE_MEASUREMENT
#include <data_model_provider/clusters/illuminance_measurement/integration.h>
#endif
#ifdef USE_MATTER_FLOW_MEASUREMENT
#include <data_model_provider/clusters/flow_measurement/integration.h>
#endif

#include <algorithm>
#include <cmath>

namespace esphome::matter {

using namespace chip::app::Clusters;

ESPHOME_LOG_TAG(TAG, "matter.sensor");

/// Round to the given type and limit it to the range that Matter allows for the attribute. NaN becomes null.
template<typename T> static chip::app::DataModel::Nullable<T> to_attribute(float value, float min, float max) {
  if (std::isnan(value))
    return chip::app::DataModel::NullNullable;
  return chip::app::DataModel::MakeNullable(static_cast<T>(lroundf(std::clamp(value, min, max))));
}

bool MatterSensor::create(void *endpoint) {
  auto *matter_endpoint = static_cast<esp_matter::endpoint_t *>(endpoint);
  switch (this->device_type_) {
#ifdef USE_MATTER_TEMPERATURE_MEASUREMENT
    case SensorDeviceType::TEMPERATURE: {
      esp_matter::endpoint::temperature_sensor::config_t config;
      return esp_matter::endpoint::temperature_sensor::add(matter_endpoint, &config) == ESP_OK;
    }
#endif
#ifdef USE_MATTER_RELATIVE_HUMIDITY_MEASUREMENT
    case SensorDeviceType::HUMIDITY: {
      esp_matter::endpoint::humidity_sensor::config_t config;
      return esp_matter::endpoint::humidity_sensor::add(matter_endpoint, &config) == ESP_OK;
    }
#endif
#ifdef USE_MATTER_PRESSURE_MEASUREMENT
    case SensorDeviceType::PRESSURE: {
      esp_matter::endpoint::pressure_sensor::config_t config;
      return esp_matter::endpoint::pressure_sensor::add(matter_endpoint, &config) == ESP_OK;
    }
#endif
#ifdef USE_MATTER_ILLUMINANCE_MEASUREMENT
    case SensorDeviceType::ILLUMINANCE: {
      esp_matter::endpoint::light_sensor::config_t config;
      return esp_matter::endpoint::light_sensor::add(matter_endpoint, &config) == ESP_OK;
    }
#endif
#ifdef USE_MATTER_FLOW_MEASUREMENT
    case SensorDeviceType::FLOW: {
      esp_matter::endpoint::flow_sensor::config_t config;
      return esp_matter::endpoint::flow_sensor::add(matter_endpoint, &config) == ESP_OK;
    }
#endif
    default:
      return false;
  }
}

void MatterSensor::start() {
  this->sensor_->add_on_state_callback([this](float state) {
    this->state_ = state * this->multiplier_ + this->offset_;
    this->request_report_();
  });
  this->state_ = this->sensor_->has_state() ? this->sensor_->state * this->multiplier_ + this->offset_ : NAN;
  this->request_report_();
}

void MatterSensor::report() {
  const float state = this->state_;
  CHIP_ERROR err = CHIP_NO_ERROR;
  switch (this->device_type_) {
#ifdef USE_MATTER_TEMPERATURE_MEASUREMENT
    case SensorDeviceType::TEMPERATURE:
      err = TemperatureMeasurement::SetMeasuredValue(this->endpoint_id_,
                                                     to_attribute<int16_t>(state * 100.0f, -27315.0f, 32767.0f));
      break;
#endif
#ifdef USE_MATTER_RELATIVE_HUMIDITY_MEASUREMENT
    case SensorDeviceType::HUMIDITY:
      err = RelativeHumidityMeasurement::SetMeasuredValue(this->endpoint_id_,
                                                          to_attribute<uint16_t>(state * 100.0f, 0.0f, 10000.0f));
      break;
#endif
#ifdef USE_MATTER_PRESSURE_MEASUREMENT
    case SensorDeviceType::PRESSURE:
      err =
          PressureMeasurement::SetMeasuredValue(this->endpoint_id_, to_attribute<int16_t>(state, -32767.0f, 32767.0f));
      break;
#endif
#ifdef USE_MATTER_ILLUMINANCE_MEASUREMENT
    case SensorDeviceType::ILLUMINANCE: {
      // Matter uses a logarithmic scale that starts at 1 lx. Zero means that it's too dark to measure.
      const float value = state < 1.0f ? 0.0f : 10000.0f * log10f(state) + 1.0f;
      err = IlluminanceMeasurement::SetMeasuredValue(this->endpoint_id_, to_attribute<uint16_t>(value, 0.0f, 65534.0f));
      break;
    }
#endif
#ifdef USE_MATTER_FLOW_MEASUREMENT
    case SensorDeviceType::FLOW:
      err =
          FlowMeasurement::SetMeasuredValue(this->endpoint_id_, to_attribute<uint16_t>(state * 10.0f, 0.0f, 65534.0f));
      break;
#endif
    default:
      break;
  }
  if (err != CHIP_NO_ERROR) {
    ESP_LOGW(TAG, "Endpoint %u: failed to update: %" CHIP_ERROR_FORMAT, this->endpoint_id_, err.Format());
  }
}

void MatterSensor::dump_config() const {
  ESP_LOGCONFIG(TAG, "  Endpoint %u: sensor '%s'", this->endpoint_id_, LOG_STR_ARG(this->sensor_->get_log_name()));
}

}  // namespace esphome::matter
#endif
