#include "esphome/core/defines.h"
#ifdef USE_MATTER

// The Matter SDK expects to own the network interfaces and the mDNS hostname, but ESPHome manages both. The functions
// below replace SDK and ESP-IDF functions at link time, with the --wrap linker flags that __init__.py adds.

#include <esp_err.h>
#include <mdns.h>

#include <platform/CHIPDeviceLayer.h>
#include <platform/ConnectivityManager.h>

#include <atomic>

#ifdef USE_MATTER_ETHERNET_ONLY
// The build script of the SDK leaves out this file if Wi-Fi is disabled, although Ethernet needs it too
#include <platform/ESP32/ESP32DnssdImpl.cpp>  // NOLINT(bugprone-suspicious-include)
#endif

namespace esphome::matter {

// NOLINTBEGIN(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp,readability-identifier-naming)
extern "C" {

#ifdef USE_MATTER_WIFI
// This function is private in the SDK. It schedules an update of the station state on the Matter task.
void on_wifi_station_provision_change(void *connectivity_manager) __asm__(
    "_ZN4chip11DeviceLayer23ConnectivityManagerImpl29_OnWiFiStationProvisionChangeEv");

// chip::DeviceLayer::ConnectivityManagerImpl::InitWiFi() always starts with taking control of the station interface.
// With application control, Matter still follows the connection state but doesn't connect or disconnect.
CHIP_ERROR __wrap__ZN4chip11DeviceLayer23ConnectivityManagerImpl8InitWiFiEv(void *connectivity_manager) {
  using chip::DeviceLayer::ConnectivityManager;
  CHIP_ERROR err = chip::DeviceLayer::ConnectivityMgr().SetWiFiStationMode(
      ConnectivityManager::kWiFiStationMode_ApplicationControlled);
  if (err != CHIP_NO_ERROR)
    return err;
  // Wi-Fi can already be connected, and then no event follows to make Matter update its state
  on_wifi_station_provision_change(connectivity_manager);
  return CHIP_NO_ERROR;
}
#endif

esp_err_t __real_mdns_hostname_set(const char *hostname);
esp_err_t __real_mdns_service_subtype_add_for_host(const char *instance_name, const char *service_type,
                                                   const char *proto, const char *hostname, const char *subtype);

// Matter uses the MAC address as hostname. It works with any hostname, so the first one is kept: ESPHome's mdns
// component is set up earlier.
esp_err_t __wrap_mdns_hostname_set(const char *hostname) {
  static std::atomic<bool> s_is_set{false};
  if (s_is_set.exchange(true))
    return ESP_OK;
  return __real_mdns_hostname_set(hostname);
}

// Only Matter uses this function. No hostname means the hostname of the device.
esp_err_t __wrap_mdns_service_subtype_add_for_host(const char *instance_name, const char *service_type,
                                                   const char *proto, const char *, const char *subtype) {
  return __real_mdns_service_subtype_add_for_host(instance_name, service_type, proto, nullptr, subtype);
}

}  // extern "C"
// NOLINTEND(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp,readability-identifier-naming)

}  // namespace esphome::matter

#endif
