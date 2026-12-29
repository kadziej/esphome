#include "matter_binary_sensor.h"
#ifdef USE_MATTER_BINARY_SENSOR

#include "esphome/core/log.h"

#include <esp_matter.h>

#ifdef USE_MATTER_BOOLEAN_STATE
#include <data_model_provider/clusters/boolean_state/integration.h>
#endif
#ifdef USE_MATTER_OCCUPANCY_SENSING
#include <data_model_provider/clusters/occupancy_sensing/integration.h>
#endif

namespace esphome::matter {

using namespace chip::app::Clusters;

ESPHOME_LOG_TAG(TAG, "matter.binary_sensor");

bool MatterBinarySensor::create(void *endpoint) {
  auto *matter_endpoint = static_cast<esp_matter::endpoint_t *>(endpoint);
  switch (this->device_type_) {
#ifdef USE_MATTER_BOOLEAN_STATE
    case BinarySensorDeviceType::CONTACT: {
      esp_matter::endpoint::contact_sensor::config_t config;
      return esp_matter::endpoint::contact_sensor::add(matter_endpoint, &config) == ESP_OK;
    }
    case BinarySensorDeviceType::WATER_LEAK: {
      esp_matter::endpoint::water_leak_detector::config_t config;
      return esp_matter::endpoint::water_leak_detector::add(matter_endpoint, &config) == ESP_OK;
    }
    case BinarySensorDeviceType::WATER_FREEZE: {
      esp_matter::endpoint::water_freeze_detector::config_t config;
      return esp_matter::endpoint::water_freeze_detector::add(matter_endpoint, &config) == ESP_OK;
    }
    case BinarySensorDeviceType::RAIN: {
      esp_matter::endpoint::rain_sensor::config_t config;
      return esp_matter::endpoint::rain_sensor::add(matter_endpoint, &config) == ESP_OK;
    }
#endif
#ifdef USE_MATTER_OCCUPANCY_SENSING
    case BinarySensorDeviceType::OCCUPANCY: {
      using SensorType = OccupancySensing::OccupancySensorTypeEnum;
      using SensorTypeBitmap = OccupancySensing::OccupancySensorTypeBitmap;
      esp_matter::endpoint::occupancy_sensor::config_t config;
      config.occupancy_sensing.occupancy_sensor_type = chip::to_underlying(SensorType::kPir);
      config.occupancy_sensing.occupancy_sensor_type_bitmap = chip::to_underlying(SensorTypeBitmap::kPir);
      config.occupancy_sensing.feature_flags =
          esp_matter::cluster::occupancy_sensing::feature::passive_infrared::get_id();
      return esp_matter::endpoint::occupancy_sensor::add(matter_endpoint, &config) == ESP_OK;
    }
#endif
    default:
      return false;
  }
}

void MatterBinarySensor::start() {
  this->sensor_->add_on_state_callback([this](bool state) {
    this->state_ = state;
    this->request_report_();
  });
  this->state_ = this->sensor_->state;
  // Matter has no unknown state for these sensors, so the default is kept until the first state
  if (this->sensor_->has_state())
    this->request_report_();
}

void MatterBinarySensor::report() {
#ifdef USE_MATTER_OCCUPANCY_SENSING
  if (this->device_type_ == BinarySensorDeviceType::OCCUPANCY) {
    auto *cluster = OccupancySensing::FindClusterOnEndpoint(this->endpoint_id_);
    if (cluster != nullptr)
      cluster->SetOccupancy(this->state_);
    return;
  }
#endif
#ifdef USE_MATTER_BOOLEAN_STATE
  // ESPHome sensors are on when a door is open, but Matter reports whether the contact is closed
  const bool value = this->state_ != (this->device_type_ == BinarySensorDeviceType::CONTACT);
  auto *cluster = BooleanState::FindClusterOnEndpoint(this->endpoint_id_);
  if (cluster != nullptr)
    cluster->SetStateValue(value);
#endif
}

void MatterBinarySensor::dump_config() const {
  ESP_LOGCONFIG(TAG, "  Endpoint %u: binary sensor '%s'", this->endpoint_id_,
                LOG_STR_ARG(this->sensor_->get_log_name()));
}

}  // namespace esphome::matter
#endif
