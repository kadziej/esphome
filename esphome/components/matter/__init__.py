from dataclasses import dataclass, field

from esphome import automation
import esphome.codegen as cg
from esphome.components import (
    binary_sensor,
    cover,
    esp32,
    fan,
    light,
    lock,
    network,
    sensor,
    switch,
    wifi,
)
from esphome.components.const import CONF_DEVICE_TYPE
from esphome.components.esp32_ble import NO_BLUETOOTH_VARIANTS
import esphome.config_validation as cv
from esphome.const import (
    CONF_BINARY_SENSOR,
    CONF_DEVICE_CLASS,
    CONF_DISABLED,
    CONF_ETHERNET,
    CONF_ID,
    CONF_LIGHT,
    CONF_MDNS,
    CONF_OPENTHREAD,
    CONF_SENSOR,
    CONF_SWITCH,
    CONF_TIMEOUT,
    CONF_UNIT_OF_MEASUREMENT,
    CONF_WIFI,
    DEVICE_CLASS_ATMOSPHERIC_PRESSURE,
    DEVICE_CLASS_COLD,
    DEVICE_CLASS_DOOR,
    DEVICE_CLASS_GARAGE_DOOR,
    DEVICE_CLASS_HUMIDITY,
    DEVICE_CLASS_ILLUMINANCE,
    DEVICE_CLASS_MOISTURE,
    DEVICE_CLASS_MOTION,
    DEVICE_CLASS_OCCUPANCY,
    DEVICE_CLASS_OPENING,
    DEVICE_CLASS_PRESENCE,
    DEVICE_CLASS_PRESSURE,
    DEVICE_CLASS_TEMPERATURE,
    DEVICE_CLASS_VOLUME_FLOW_RATE,
    DEVICE_CLASS_WINDOW,
    UNIT_CELSIUS,
    UNIT_CUBIC_METER_PER_HOUR,
    UNIT_FAHRENHEIT,
    UNIT_HECTOPASCAL,
    UNIT_KELVIN,
    UNIT_KILOPASCAL,
    UNIT_LITRE_PER_HOUR,
    UNIT_LITRE_PER_SECOND,
    UNIT_LUX,
    UNIT_PASCAL,
    UNIT_PERCENT,
    Framework,
)
from esphome.core import CORE, CoroPriority, core_data_accessor, coroutine_with_priority
import esphome.final_validate as fv
from esphome.schema_extractors import SCHEMA_EXTRACT, schema_extractor
from esphome.types import ConfigType

CODEOWNERS = ["@kadziej"]
DEPENDENCIES = ["esp32", "network"]

DOMAIN = "matter"

ESP_MATTER_VERSION = "1.6.1~1"
QRCODE_VERSION = "0.2.0"

CONF_BLUETOOTH_PAIRING = "bluetooth_pairing"
CONF_COVER = "cover"
CONF_DISCRIMINATOR = "discriminator"
CONF_ENDPOINT_ID = "endpoint_id"
CONF_ENDPOINTS = "endpoints"
CONF_FAN = "fan"
CONF_LOCK = "lock"
CONF_PASSCODE = "passcode"
CONF_PRODUCT_NAME = "product_name"
CONF_VENDOR_NAME = "vendor_name"

MAX_ENDPOINTS = 32
MAX_PASSCODE = 99999998
MAX_NAME_LENGTH = 32

matter_ns = cg.esphome_ns.namespace("matter")
MatterComponent = matter_ns.class_("MatterComponent", cg.Component)
MatterEndpoint = matter_ns.class_("MatterEndpoint")
MatterBinarySensor = matter_ns.class_("MatterBinarySensor", MatterEndpoint)
MatterCover = matter_ns.class_("MatterCover", MatterEndpoint)
MatterFan = matter_ns.class_("MatterFan", MatterEndpoint)
MatterLight = matter_ns.class_("MatterLight", MatterEndpoint)
MatterLock = matter_ns.class_("MatterLock", MatterEndpoint)
MatterSensor = matter_ns.class_("MatterSensor", MatterEndpoint)
MatterSwitch = matter_ns.class_("MatterSwitch", MatterEndpoint)

BinarySensorDeviceType = matter_ns.enum("BinarySensorDeviceType", is_class=True)
SensorDeviceType = matter_ns.enum("SensorDeviceType", is_class=True)
SwitchDeviceType = matter_ns.enum("SwitchDeviceType", is_class=True)

SWITCH_DEVICE_TYPES = {
    "on_off_plug_in_unit": SwitchDeviceType.PLUG_IN_UNIT,
    "on_off_light": SwitchDeviceType.LIGHT,
}
# Clusters that every device needs, or that the SDK doesn't link without
BASE_CLUSTERS = (
    "ACCESS_CONTROL",
    "ADMINISTRATOR_COMMISSIONING",
    "BASIC_INFORMATION",
    "BINDING",
    "COLOR_CONTROL",
    "DESCRIPTOR",
    "GENERAL_COMMISSIONING",
    "GENERAL_DIAGNOSTICS",
    "GROUPS",
    "GROUP_KEY_MANAGEMENT",
    "IDENTIFY",
    "LEVEL_CONTROL",
    "NETWORK_COMMISSIONING",
    "ON_OFF",
    "OPERATIONAL_CREDENTIALS",
    "SCENES",
    "TLS_CERTIFICATE_MANAGEMENT",
)
# All other clusters of the SDK. They are enabled by default, but each one increases the size of the firmware.
OPTIONAL_CLUSTERS = (
    "ACCOUNT_LOGIN",
    "ACTIONS",
    "ACTIVATED_CARBON_FILTER_MONITORING",
    "AIR_QUALITY",
    "AMBIENT_CONTEXT_SENSING",
    "APPLICATION_BASIC",
    "APPLICATION_LAUNCHER",
    "AUDIO_OUTPUT",
    "BOOLEAN_STATE",
    "BOOLEAN_STATE_CONFIGURATION",
    "BRIDGED_DEVICE_BASIC_INFORMATION",
    "CAMERA_AV_SETTINGS_USER_LEVEL_MANAGEMENT",
    "CAMERA_AV_STREAM_MANAGEMENT",
    "CARBON_DIOXIDE_CONCENTRATION_MEASUREMENT",
    "CARBON_MONOXIDE_CONCENTRATION_MEASUREMENT",
    "CHANNEL",
    "CHIME",
    "CLOSURE_CONTROL",
    "CLOSURE_DIMENSION",
    "COMMISSIONER_CONTROL",
    "COMMODITY_METERING",
    "COMMODITY_PRICE",
    "COMMODITY_TARIFF",
    "CONTENT_APP_OBSERVER",
    "CONTENT_CONTROL",
    "CONTENT_LAUNCHER",
    "DEVICE_ENERGY_MANAGEMENT",
    "DEVICE_ENERGY_MANAGEMENT_MODE",
    "DIAGNOSTIC_LOGS",
    "DISHWASHER_ALARM",
    "DISHWASHER_MODE",
    "DOOR_LOCK",
    "ECOSYSTEM_INFORMATION",
    "ELECTRICAL_ENERGY_MEASUREMENT",
    "ELECTRICAL_GRID_CONDITIONS",
    "ELECTRICAL_POWER_MEASUREMENT",
    "ENERGY_EVSE",
    "ENERGY_EVSE_MODE",
    "ENERGY_PREFERENCE",
    "ETHERNET_NETWORK_DIAGNOSTICS",
    "FAN_CONTROL",
    "FAULT_INJECTION",
    "FIXED_LABEL",
    "FLOW_MEASUREMENT",
    "FORMALDEHYDE_CONCENTRATION_MEASUREMENT",
    "GROUPCAST",
    "HEPA_FILTER_MONITORING",
    "HUMIDISTAT",
    "ICD_MANAGEMENT",
    "ILLUMINANCE_MEASUREMENT",
    "JOINT_FABRIC_ADMINISTRATOR",
    "JOINT_FABRIC_DATASTORE",
    "KEYPAD_INPUT",
    "LAUNDRY_DRYER_CONTROLS",
    "LAUNDRY_WASHER_CONTROLS",
    "LAUNDRY_WASHER_MODE",
    "LOCALIZATION_CONFIGURATION",
    "LOW_POWER",
    "MEDIA_FILE_MANAGEMENT",
    "MEDIA_INPUT",
    "MEDIA_PLAYBACK",
    "MESSAGES",
    "METER_IDENTIFICATION",
    "MICROWAVE_OVEN_CONTROL",
    "MICROWAVE_OVEN_MODE",
    "MODE_SELECT",
    "NETWORK_IDENTITY_MANAGEMENT",
    "NITROGEN_DIOXIDE_CONCENTRATION_MEASUREMENT",
    "OCCUPANCY_SENSING",
    "OPERATIONAL_STATE",
    "OPERATIONAL_STATE_OVEN",
    "OPERATIONAL_STATE_RVC",
    "OTA_SOFTWARE_UPDATE_PROVIDER",
    "OTA_SOFTWARE_UPDATE_REQUESTOR",
    "OVEN_MODE",
    "OZONE_CONCENTRATION_MEASUREMENT",
    "PM10_CONCENTRATION_MEASUREMENT",
    "PM1_CONCENTRATION_MEASUREMENT",
    "PM2_5_CONCENTRATION_MEASUREMENT",
    "POWER_SOURCE",
    "POWER_SOURCE_CONFIGURATION",
    "POWER_TOPOLOGY",
    "PRESSURE_MEASUREMENT",
    "PROXIMITY_RANGING",
    "PUMP_CONFIGURATION_AND_CONTROL",
    "PUSH_AV_STREAM_TRANSPORT",
    "RADON_CONCENTRATION_MEASUREMENT",
    "REFRIGERATOR_ALARM",
    "REFRIGERATOR_AND_TEMPERATURE_CONTROLLED_CABINET_MODE",
    "RELATIVE_HUMIDITY_MEASUREMENT",
    "RVC_CLEAN_MODE",
    "RVC_RUN_MODE",
    "SAMPLE_MEI",
    "SERVICE_AREA",
    "SMOKE_CO_ALARM",
    "SOFTWARE_DIAGNOSTICS",
    "SOIL_MEASUREMENT",
    "SWITCH",
    "TARGET_NAVIGATOR",
    "TEMPERATURE_CONTROL",
    "TEMPERATURE_MEASUREMENT",
    "THERMOSTAT",
    "THERMOSTAT_USER_INTERFACE_CONFIGURATION",
    "THREAD_BORDER_ROUTER_MANAGEMENT",
    "THREAD_NETWORK_DIAGNOSTICS",
    "THREAD_NETWORK_DIRECTORY",
    "TIMER",
    "TIME_FORMAT_LOCALIZATION",
    "TIME_SYNCHRONIZATION",
    "TLS_CLIENT_MANAGEMENT",
    "TVOC_CONCENTRATION_MEASUREMENT",
    "UNIT_LOCALIZATION",
    "UNIT_TESTING",
    "USER_LABEL",
    "VALVE_CONFIGURATION_AND_CONTROL",
    "WAKE_ON_LAN",
    "WATER_HEATER_MANAGEMENT",
    "WATER_HEATER_MODE",
    "WEB_RTC_TRANSPORT_PROVIDER",
    "WEB_RTC_TRANSPORT_REQUESTOR",
    "WIFI_NETWORK_DIAGNOSTICS",
    "WIFI_NETWORK_MANAGEMENT",
    "WINDOW_COVERING",
    "ZONE_MANAGEMENT",
)


@dataclass(frozen=True)
class BinarySensorType:
    enum: cg.MockObj
    cluster: str


@dataclass(frozen=True)
class SensorType:
    enum: cg.MockObj
    cluster: str
    # The multiplier and offset that convert each supported unit
    units: dict[str, tuple[float, float]]


BINARY_SENSOR_DEVICE_TYPES = {
    "contact_sensor": BinarySensorType(BinarySensorDeviceType.CONTACT, "BOOLEAN_STATE"),
    "occupancy_sensor": BinarySensorType(
        BinarySensorDeviceType.OCCUPANCY, "OCCUPANCY_SENSING"
    ),
    "rain_sensor": BinarySensorType(BinarySensorDeviceType.RAIN, "BOOLEAN_STATE"),
    "water_freeze_detector": BinarySensorType(
        BinarySensorDeviceType.WATER_FREEZE, "BOOLEAN_STATE"
    ),
    "water_leak_detector": BinarySensorType(
        BinarySensorDeviceType.WATER_LEAK, "BOOLEAN_STATE"
    ),
}
BINARY_SENSOR_DEVICE_CLASSES = {
    DEVICE_CLASS_COLD: "water_freeze_detector",
    DEVICE_CLASS_DOOR: "contact_sensor",
    DEVICE_CLASS_GARAGE_DOOR: "contact_sensor",
    DEVICE_CLASS_MOISTURE: "water_leak_detector",
    DEVICE_CLASS_MOTION: "occupancy_sensor",
    DEVICE_CLASS_OCCUPANCY: "occupancy_sensor",
    DEVICE_CLASS_OPENING: "contact_sensor",
    DEVICE_CLASS_PRESENCE: "occupancy_sensor",
    DEVICE_CLASS_WINDOW: "contact_sensor",
}

SENSOR_DEVICE_TYPES = {
    "flow_sensor": SensorType(
        SensorDeviceType.FLOW,
        "FLOW_MEASUREMENT",
        {
            UNIT_CUBIC_METER_PER_HOUR: (1, 0),
            UNIT_LITRE_PER_HOUR: (0.001, 0),
            UNIT_LITRE_PER_SECOND: (3.6, 0),
            "L/min": (0.06, 0),
        },
    ),
    "humidity_sensor": SensorType(
        SensorDeviceType.HUMIDITY,
        "RELATIVE_HUMIDITY_MEASUREMENT",
        {UNIT_PERCENT: (1, 0)},
    ),
    "light_sensor": SensorType(
        SensorDeviceType.ILLUMINANCE, "ILLUMINANCE_MEASUREMENT", {UNIT_LUX: (1, 0)}
    ),
    "pressure_sensor": SensorType(
        SensorDeviceType.PRESSURE,
        "PRESSURE_MEASUREMENT",
        {
            UNIT_HECTOPASCAL: (1, 0),
            UNIT_KILOPASCAL: (10, 0),
            UNIT_PASCAL: (0.01, 0),
            "bar": (1000, 0),
            "mbar": (1, 0),
            "psi": (68.947573, 0),
        },
    ),
    "temperature_sensor": SensorType(
        SensorDeviceType.TEMPERATURE,
        "TEMPERATURE_MEASUREMENT",
        {
            UNIT_CELSIUS: (1, 0),
            UNIT_FAHRENHEIT: (5 / 9, -160 / 9),
            UNIT_KELVIN: (1, -273.15),
        },
    ),
}
SENSOR_DEVICE_CLASSES = {
    DEVICE_CLASS_ATMOSPHERIC_PRESSURE: "pressure_sensor",
    DEVICE_CLASS_HUMIDITY: "humidity_sensor",
    DEVICE_CLASS_ILLUMINANCE: "light_sensor",
    DEVICE_CLASS_PRESSURE: "pressure_sensor",
    DEVICE_CLASS_TEMPERATURE: "temperature_sensor",
    DEVICE_CLASS_VOLUME_FLOW_RATE: "flow_sensor",
}


@dataclass(frozen=True)
class ResolvedEndpoint:
    """The properties of an endpoint that depend on the config of its entity."""

    device_type: str
    multiplier: float = 1
    offset: float = 0


@dataclass
class MatterData:
    # Keys are the IDs of the endpoint objects
    endpoints: dict[str, ResolvedEndpoint] = field(default_factory=dict)
    bluetooth_pairing: bool = False


get_data = core_data_accessor(DOMAIN, MatterData)


def _endpoint_schema(
    class_: cg.MockObjClass,
    entity_key: str,
    entity_class: cg.MockObjClass,
    device_type: dict[cv.Optional, object] | None = None,
) -> cv.Schema:
    return cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(class_),
            cv.Required(entity_key): cv.use_id(entity_class),
            cv.Optional(CONF_ENDPOINT_ID): cv.int_range(min=1, max=0xFFFE - 1),
            **(device_type or {}),
        }
    )


ENDPOINT_SCHEMAS = {
    CONF_BINARY_SENSOR: _endpoint_schema(
        MatterBinarySensor,
        CONF_BINARY_SENSOR,
        binary_sensor.BinarySensor,
        {
            cv.Optional(CONF_DEVICE_TYPE): cv.one_of(
                *BINARY_SENSOR_DEVICE_TYPES, lower=True
            )
        },
    ),
    CONF_COVER: _endpoint_schema(MatterCover, CONF_COVER, cover.Cover),
    CONF_FAN: _endpoint_schema(MatterFan, CONF_FAN, fan.Fan),
    CONF_LIGHT: _endpoint_schema(MatterLight, CONF_LIGHT, light.LightState),
    CONF_LOCK: _endpoint_schema(MatterLock, CONF_LOCK, lock.Lock),
    CONF_SENSOR: _endpoint_schema(
        MatterSensor,
        CONF_SENSOR,
        sensor.Sensor,
        {cv.Optional(CONF_DEVICE_TYPE): cv.one_of(*SENSOR_DEVICE_TYPES, lower=True)},
    ),
    CONF_SWITCH: _endpoint_schema(
        MatterSwitch,
        CONF_SWITCH,
        switch.Switch,
        {
            cv.Optional(CONF_DEVICE_TYPE, default="on_off_plug_in_unit"): cv.enum(
                SWITCH_DEVICE_TYPES, lower=True
            )
        },
    ),
}

# Clusters of the endpoints that always use the same ones
ENTITY_CLUSTERS = {
    CONF_COVER: "WINDOW_COVERING",
    CONF_FAN: "FAN_CONTROL",
    CONF_LOCK: "DOOR_LOCK",
}


def _entity_key(config: ConfigType) -> str:
    return next(key for key in ENDPOINT_SCHEMAS if key in config)


@schema_extractor("schema")
def _validate_endpoint(value: object) -> ConfigType:
    if value is SCHEMA_EXTRACT:
        # All keys in one schema, because editors can't choose a schema by the key that is used
        return cv.Schema(
            {
                **{
                    cv.Optional(key): schema.schema[key]
                    for key, schema in ENDPOINT_SCHEMAS.items()
                },
                **{
                    key: validator
                    for key, validator in ENDPOINT_SCHEMAS[CONF_LIGHT].schema.items()
                    if key != CONF_LIGHT
                },
                cv.Optional(CONF_DEVICE_TYPE): cv.one_of(
                    *BINARY_SENSOR_DEVICE_TYPES,
                    *SENSOR_DEVICE_TYPES,
                    *SWITCH_DEVICE_TYPES,
                    lower=True,
                ),
            }
        )
    if not isinstance(value, dict):
        raise cv.Invalid("An endpoint must be a dictionary, such as 'light: my_light'")
    value = cv.has_exactly_one_key(*ENDPOINT_SCHEMAS)(value)
    return ENDPOINT_SCHEMAS[_entity_key(value)](value)


def _assign_endpoint_ids(value: list[ConfigType]) -> list[ConfigType]:
    used: set[int] = set()
    for index, endpoint in enumerate(value):
        endpoint_id = endpoint.setdefault(CONF_ENDPOINT_ID, index + 1)
        if endpoint_id in used:
            raise cv.Invalid(
                f"Endpoint ID {endpoint_id} is used more than once. The default is the "
                f"position in the list, so if you set '{CONF_ENDPOINT_ID}' for one "
                f"endpoint, set it for all of them",
                path=[index, CONF_ENDPOINT_ID],
            )
        used.add(endpoint_id)
    return value


def _validate_passcode(value: object) -> int:
    value = cv.int_range(min=1, max=MAX_PASSCODE)(value)
    if value % 11111111 == 0 or value in (12345678, 87654321):
        raise cv.Invalid("Matter doesn't allow this passcode because it's too simple")
    return value


def _validate_pairing_code(config: ConfigType) -> ConfigType:
    if (CONF_PASSCODE in config) != (CONF_DISCRIMINATOR in config):
        raise cv.Invalid(
            f"'{CONF_PASSCODE}' and '{CONF_DISCRIMINATOR}' must be used together. Without "
            f"them, the device generates its own"
        )
    return config


def _validate_bluetooth_pairing(config: ConfigType) -> ConfigType:
    has_bluetooth = esp32.get_esp32_variant() not in NO_BLUETOOTH_VARIANTS
    if config.setdefault(CONF_BLUETOOTH_PAIRING, has_bluetooth) and not has_bluetooth:
        raise cv.Invalid(
            f"{esp32.get_esp32_variant()} has no Bluetooth",
            path=[CONF_BLUETOOTH_PAIRING],
        )
    return config


_name = cv.All(cv.string_strict, cv.Length(min=1, max=MAX_NAME_LENGTH))

CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(MatterComponent),
            cv.Optional(CONF_PASSCODE): cv.sensitive(_validate_passcode),
            cv.Optional(CONF_DISCRIMINATOR): cv.int_range(min=0, max=0xFFF),
            cv.Optional(CONF_BLUETOOTH_PAIRING): cv.boolean,
            cv.Optional(CONF_VENDOR_NAME, default="ESPHome"): _name,
            cv.Optional(CONF_PRODUCT_NAME): _name,
            cv.Required(CONF_ENDPOINTS): cv.All(
                cv.ensure_list(_validate_endpoint),
                cv.Length(min=1, max=MAX_ENDPOINTS),
                _assign_endpoint_ids,
            ),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    _validate_pairing_code,
    _validate_bluetooth_pairing,
    # On the ESP32-P4, the SDK depends on a version of esp_wifi_remote that doesn't build with ESP-IDF 6.1
    esp32.only_on_variant(
        unsupported=[esp32.VARIANT_ESP32P4], msg_prefix="The Matter SDK"
    ),
    # Not tried with Arduino yet
    cv.only_with_framework(Framework.ESP_IDF),
    network.require_ipv6(DOMAIN),
)


def _resolve_device_type(
    config: ConfigType,
    entity_config: ConfigType,
    device_classes: dict[str, str],
    device_types: dict[str, object],
) -> str:
    if (device_type := config.get(CONF_DEVICE_TYPE)) is not None:
        return device_type
    device_class = entity_config.get(CONF_DEVICE_CLASS)
    if (device_type := device_classes.get(device_class)) is not None:
        return device_type
    reason = (
        f"The device class '{device_class}' has no Matter device type"
        if device_class
        else "The entity has no device class"
    )
    raise cv.Invalid(
        f"{reason}. Set '{CONF_DEVICE_TYPE}' to one of: {', '.join(device_types)}"
    )


def _resolve_endpoint(config: ConfigType) -> ResolvedEndpoint | None:
    if (entity_id := config.get(CONF_BINARY_SENSOR)) is not None:
        return ResolvedEndpoint(
            _resolve_device_type(
                config,
                fv.get_declaring_config(entity_id),
                BINARY_SENSOR_DEVICE_CLASSES,
                BINARY_SENSOR_DEVICE_TYPES,
            )
        )
    if (entity_id := config.get(CONF_SENSOR)) is not None:
        entity_config = fv.get_declaring_config(entity_id)
        device_type = _resolve_device_type(
            config, entity_config, SENSOR_DEVICE_CLASSES, SENSOR_DEVICE_TYPES
        )
        units = SENSOR_DEVICE_TYPES[device_type].units
        unit = entity_config.get(CONF_UNIT_OF_MEASUREMENT)
        if unit not in units:
            raise cv.Invalid(
                f"A Matter {device_type} doesn't support the unit '{unit or ''}' of "
                f"'{entity_id}'. Supported units: {', '.join(units)}"
            )
        return ResolvedEndpoint(device_type, *units[unit])
    return None


def _final_validate(config: ConfigType) -> None:
    full_config = fv.full_config.get()
    if CORE.using_toolchain_platformio:
        raise cv.Invalid(
            "Matter needs the ESP-IDF toolchain. Set 'toolchain: esp-idf' under 'esp32:'"
        )
    if CONF_OPENTHREAD in full_config:
        raise cv.Invalid(
            "Matter over Thread isn't supported yet. Use Wi-Fi or Ethernet"
        )
    if CONF_WIFI not in full_config and CONF_ETHERNET not in full_config:
        raise cv.Invalid("Matter needs 'wifi:' or 'ethernet:'")
    if (
        CONF_ETHERNET in full_config
        and esp32.get_esp32_variant() != esp32.VARIANT_ESP32
    ):
        raise cv.Invalid(
            "The Matter SDK only supports Ethernet with the internal Ethernet controller "
            "of the original ESP32"
        )
    if full_config.get(CONF_MDNS, {}).get(CONF_DISABLED):
        raise cv.Invalid(
            "Controllers find Matter devices with mDNS, so it can't be disabled"
        )

    # Without Wi-Fi there is nothing that a phone could set up
    data = get_data()
    data.bluetooth_pairing = config[CONF_BLUETOOTH_PAIRING] and CONF_WIFI in full_config
    if data.bluetooth_pairing and "esp32_ble" in full_config:
        raise cv.Invalid(
            "Pairing over Bluetooth can't be combined with ESPHome's own Bluetooth "
            f"components. Remove them, or set '{CONF_BLUETOOTH_PAIRING}: false' and "
            "configure the network under 'wifi:'",
            path=[CONF_BLUETOOTH_PAIRING],
        )

    for index, endpoint in enumerate(config[CONF_ENDPOINTS]):
        with cv.prepend_path([CONF_ENDPOINTS, index]):
            if (resolved := _resolve_endpoint(endpoint)) is not None:
                data.endpoints[endpoint[CONF_ID].id] = resolved


FINAL_VALIDATE_SCHEMA = _final_validate


def _configure_bluetooth() -> None:
    """Let a phone find the device and send the Wi-Fi network over Bluetooth."""
    cg.add_define("USE_MATTER_BLUETOOTH")
    wifi.request_scan_results_listener()
    wifi.request_wifi_scan_results()
    esp32.request_bluetooth()
    esp32.request_software_coexistence()

    # NimBLE needs less memory than Bluedroid. The SDK stops it and releases its memory when the device is paired.
    for option, value in {
        "CONFIG_BT_ENABLED": True,
        "CONFIG_BT_BLUEDROID_ENABLED": False,
        "CONFIG_BT_NIMBLE_ENABLED": True,
        "CONFIG_ENABLE_CHIPOBLE": True,
        "CONFIG_USE_BLE_ONLY_FOR_COMMISSIONING": True,
        # Espressif's recommendations to save memory:
        # https://docs.espressif.com/projects/esp-matter/en/latest/esp32/optimizations.html
        # Only one phone connects to the device, the device never looks for others, and Matter has its own encryption.
        "CONFIG_BT_NIMBLE_MAX_CONNECTIONS": 1,
        "CONFIG_BT_NIMBLE_ROLE_CENTRAL": False,
        "CONFIG_BT_NIMBLE_ROLE_OBSERVER": False,
        "CONFIG_BT_NIMBLE_MAX_CCCDS": 2,
        "CONFIG_BT_NIMBLE_SECURITY_ENABLE": False,
        "CONFIG_BT_NIMBLE_50_FEATURE_SUPPORT": False,
        "CONFIG_BT_NIMBLE_WHITELIST_SIZE": 1,  # NOLINT
        "CONFIG_BT_NIMBLE_GATT_MAX_PROCS": 1,
        "CONFIG_BT_NIMBLE_MSYS_1_BLOCK_COUNT": 10,
        "CONFIG_BT_NIMBLE_MSYS_1_BLOCK_SIZE": 100,
        "CONFIG_BT_NIMBLE_MSYS_2_BLOCK_COUNT": 4,
        "CONFIG_BT_NIMBLE_ENABLE_CONN_REATTEMPT": False,
    }.items():
        esp32.add_idf_sdkconfig_option(option, value)
    if esp32.get_esp32_variant() == esp32.VARIANT_ESP32:
        esp32.add_idf_sdkconfig_option("CONFIG_BTDM_CTRL_MODE_BLE_ONLY", True)
        esp32.add_idf_sdkconfig_option("CONFIG_BTDM_CTRL_BLE_MAX_CONN", 1)


def _configure_sdk(clusters: set[str]) -> None:
    esp32.add_idf_component(name="espressif/esp_matter", ref=ESP_MATTER_VERSION)
    esp32.add_idf_component(name="espressif/qrcode", ref=QRCODE_VERSION)
    # The name of the component that the SDK links the application to. ESP-IDF projects normally use "main".
    cg.add_cmake_arg("EXECUTABLE_COMPONENT_NAME", "src")

    for cluster in (*BASE_CLUSTERS, *OPTIONAL_CLUSTERS):
        esp32.add_idf_sdkconfig_option(
            f"CONFIG_SUPPORT_{cluster}_CLUSTER",
            cluster in BASE_CLUSTERS or cluster in clusters,
        )

    # Cryptography
    esp32.require_certificate_bundle()
    esp32.require_mbedtls_ecp()
    esp32.require_mbedtls_tls_extras(("CONFIG_MBEDTLS_CCM_C",))
    esp32.add_idf_sdkconfig_option("CONFIG_MBEDTLS_HKDF_C", True)

    # Network. ESPHome connects to it, also if a phone sends the Wi-Fi network over Bluetooth.
    interfaces = network.configured_interfaces()
    has_wifi = network.INTERFACE_WIFI_STA in interfaces
    has_ethernet = network.INTERFACE_ETHERNET in interfaces
    if get_data().bluetooth_pairing:
        _configure_bluetooth()
    else:
        esp32.add_idf_sdkconfig_option("CONFIG_ENABLE_CHIPOBLE", False)
    esp32.add_idf_sdkconfig_option("CONFIG_ENABLE_MATTER_OVER_THREAD", False)
    esp32.add_idf_sdkconfig_option("CONFIG_ENABLE_WIFI_AP", False)
    esp32.add_idf_sdkconfig_option("CONFIG_ENABLE_WIFI_STATION", has_wifi)
    esp32.add_idf_sdkconfig_option("CONFIG_ENABLE_ETHERNET_TELEMETRY", has_ethernet)
    # The hub of a Thread network announces the route to it with this option
    esp32.add_idf_sdkconfig_option(
        "CONFIG_LWIP_IPV6_ND6_ROUTE_INFO_OPTION_SUPPORT", True
    )
    # Share ESPHome's mDNS responder, because two of them can't use the same port
    esp32.add_idf_sdkconfig_option("CONFIG_USE_MINIMAL_MDNS", False)
    esp32.add_idf_sdkconfig_option("CONFIG_MDNS_ENABLE_BROWSE", True)

    # The longest time that Matter allows for pairing after a restart: 48 hours
    esp32.add_idf_sdkconfig_option("CONFIG_ENABLE_BLE_EXT_ANNOUNCEMENT", True)
    esp32.add_idf_sdkconfig_option("CONFIG_CHIP_DISCOVERY_TIMEOUT_SECS", 48 * 60 * 60)

    # The identity of the device is provided by matter_commissioning.cpp
    esp32.add_idf_sdkconfig_option("CONFIG_CUSTOM_COMMISSIONABLE_DATA_PROVIDER", True)
    esp32.add_idf_sdkconfig_option("CONFIG_CUSTOM_DEVICE_INSTANCE_INFO_PROVIDER", True)

    # See matter_platform_esp32.cpp
    wrapped = ["mdns_hostname_set", "mdns_service_subtype_add_for_host"]
    if has_wifi:
        cg.add_define("USE_MATTER_WIFI")
        wrapped.append("_ZN4chip11DeviceLayer23ConnectivityManagerImpl8InitWiFiEv")
    if has_ethernet:
        # The SDK can only commission a network interface that it set up by itself. Controllers skip this step if the
        # cluster is missing.
        esp32.add_idf_sdkconfig_option("CONFIG_CUSTOM_NETWORK_CONFIG", True)
        esp32.add_idf_sdkconfig_option(
            "CONFIG_ETHERNET_NETWORK_COMMISSIONING_DRIVER", False
        )
    if has_ethernet and not has_wifi:
        esp32.add_idf_sdkconfig_option(
            "CONFIG_SUPPORT_NETWORK_COMMISSIONING_CLUSTER", False
        )
        cg.add_define("USE_MATTER_ETHERNET_ONLY")
    for symbol in wrapped:
        cg.add_build_flag(f"-Wl,--wrap={symbol}")


async def _endpoint_to_code(parent: cg.MockObj, config: ConfigType) -> set[str]:
    """Generate the code of an endpoint and return the clusters that it needs."""
    key = _entity_key(config)
    entity = await cg.get_variable(config[key])
    args: list[object] = [entity]
    clusters: set[str] = set()
    if (cluster := ENTITY_CLUSTERS.get(key)) is not None:
        clusters.add(cluster)
    if key == CONF_SWITCH:
        args.append(config[CONF_DEVICE_TYPE])
    elif key == CONF_BINARY_SENSOR:
        resolved = get_data().endpoints[config[CONF_ID].id]
        binary_sensor_type = BINARY_SENSOR_DEVICE_TYPES[resolved.device_type]
        args.append(binary_sensor_type.enum)
        clusters.add(binary_sensor_type.cluster)
    elif key == CONF_SENSOR:
        resolved = get_data().endpoints[config[CONF_ID].id]
        sensor_type = SENSOR_DEVICE_TYPES[resolved.device_type]
        args += [sensor_type.enum, resolved.multiplier, resolved.offset]
        clusters.add(sensor_type.cluster)

    cg.add_define(f"USE_MATTER_{key.upper()}")
    for cluster in clusters:
        cg.add_define(f"USE_MATTER_{cluster}")

    var = cg.new_Pvariable(config[CONF_ID], *args)
    cg.add(var.set_parent(parent))
    cg.add(var.set_endpoint_id(config[CONF_ENDPOINT_ID]))
    cg.add(parent.add_endpoint(var))
    return clusters


# Runs after mdns, which turns off options that Matter needs
@coroutine_with_priority(CoroPriority.NETWORK_SERVICES - 1)
async def to_code(config: ConfigType) -> None:
    endpoints = config[CONF_ENDPOINTS]
    cg.add_define("USE_MATTER")
    cg.add_define("MATTER_ENDPOINT_COUNT", len(endpoints))
    cg.add_define("MATTER_VENDOR_NAME", config[CONF_VENDOR_NAME])
    product_name = config.get(CONF_PRODUCT_NAME) or CORE.friendly_name or CORE.name
    # Controllers show the product name until the user gives the device another name
    cg.add_define("MATTER_PRODUCT_NAME", product_name)
    if CONF_PASSCODE in config:
        cg.add_define("MATTER_PASSCODE", config[CONF_PASSCODE])
        cg.add_define("MATTER_DISCRIMINATOR", config[CONF_DISCRIMINATOR])

    var = await cg.new_component(config)
    clusters: set[str] = set()
    # In order of ID, because the SDK requires it
    for endpoint in sorted(endpoints, key=lambda item: item[CONF_ENDPOINT_ID]):
        clusters |= await _endpoint_to_code(var, endpoint)

    _configure_sdk(clusters)
    # One more for the root endpoint
    esp32.add_idf_sdkconfig_option(
        "CONFIG_ESP_MATTER_MAX_DYNAMIC_ENDPOINT_COUNT", len(endpoints) + 1
    )


MATTER_ID_SCHEMA = automation.maybe_simple_id(
    {cv.GenerateID(): cv.use_id(MatterComponent)}
)

automation.register_apply_action(
    "matter.factory_reset", MATTER_ID_SCHEMA, automation.ApplyCall("factory_reset()")
)

automation.register_apply_action(
    "matter.open_commissioning_window",
    automation.maybe_simple_id(
        {
            cv.GenerateID(): cv.use_id(MatterComponent),
            # The limits come from the Matter specification
            cv.Optional(CONF_TIMEOUT, default="15min"): cv.templatable(
                cv.All(
                    cv.positive_time_period_seconds,
                    cv.Range(
                        min=cv.TimePeriod(minutes=3), max=cv.TimePeriod(minutes=15)
                    ),
                )
            ),
        }
    ),
    automation.ApplyField(CONF_TIMEOUT, "open_commissioning_window", cg.uint32),
)

automation.register_apply_condition(
    "matter.is_commissioned", MATTER_ID_SCHEMA, "is_commissioned()"
)
