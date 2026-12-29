"""Tests for the validation and code generation of the matter component."""

from collections.abc import Callable
from pathlib import Path
from typing import Any

import pytest

from esphome import yaml_util
from esphome.components.esp32 import (
    KEY_VARIANT,
    VARIANT_ESP32,
    VARIANT_ESP32P4,
    VARIANT_ESP32S2,
)
from esphome.components.matter import (
    CONF_BLUETOOTH_PAIRING,
    CONF_DISCRIMINATOR,
    CONF_ENDPOINT_ID,
    CONF_ENDPOINTS,
    CONF_PASSCODE,
    CONFIG_SCHEMA,
)
from esphome.config import validate_config
import esphome.config_validation as cv
from esphome.const import PlatformFramework
from esphome.core import CORE
from tests.component_tests.types import SetCoreConfigCallable


@pytest.fixture
def esp32(set_core_config: SetCoreConfigCallable) -> None:
    set_core_config(
        PlatformFramework.ESP32_IDF, platform_data={KEY_VARIANT: VARIANT_ESP32}
    )


def _config(**options: Any) -> dict[str, Any]:
    return {CONF_ENDPOINTS: [{"light": "a"}], **options}


@pytest.fixture
def validate(
    component_config_path: Callable[[str], Path],
) -> Callable[[Callable[[dict[str, Any]], None]], list[str]]:
    """Return a function that changes the base config and returns its validation errors."""

    def _validate(change: Callable[[dict[str, Any]], None]) -> list[str]:
        CORE.config_path = component_config_path("base.yaml")
        config = yaml_util.load_yaml(CORE.config_path)
        change(config)
        return [str(error) for error in validate_config(config, {}).errors]

    return _validate


@pytest.mark.usefixtures("esp32")
@pytest.mark.parametrize("passcode", [0, 11111111, 12345678, 87654321, 99999999])
def test_passcodes_that_matter_forbids(passcode: int) -> None:
    with pytest.raises(cv.Invalid):
        CONFIG_SCHEMA(_config(passcode=passcode, discriminator=1))


@pytest.mark.usefixtures("esp32")
@pytest.mark.parametrize(
    "options", [{CONF_PASSCODE: 20202021}, {CONF_DISCRIMINATOR: 3840}]
)
def test_passcode_and_discriminator_belong_together(options: dict[str, int]) -> None:
    with pytest.raises(cv.Invalid, match="must be used together"):
        CONFIG_SCHEMA(_config(**options))


@pytest.mark.usefixtures("esp32")
def test_endpoint_ids_default_to_the_position() -> None:
    config = CONFIG_SCHEMA({CONF_ENDPOINTS: [{"light": "a"}, {"switch": "b"}]})
    assert [e[CONF_ENDPOINT_ID] for e in config[CONF_ENDPOINTS]] == [1, 2]


def test_p4_is_rejected(set_core_config: SetCoreConfigCallable) -> None:
    set_core_config(
        PlatformFramework.ESP32_IDF, platform_data={KEY_VARIANT: VARIANT_ESP32P4}
    )
    with pytest.raises(cv.Invalid, match="not available on ESP32P4"):
        CONFIG_SCHEMA(_config())


def test_bluetooth_pairing_depends_on_the_chip(
    set_core_config: SetCoreConfigCallable,
) -> None:
    set_core_config(
        PlatformFramework.ESP32_IDF, platform_data={KEY_VARIANT: VARIANT_ESP32S2}
    )
    assert CONFIG_SCHEMA(_config())[CONF_BLUETOOTH_PAIRING] is False
    with pytest.raises(cv.Invalid, match="has no Bluetooth"):
        CONFIG_SCHEMA(_config(bluetooth_pairing=True))


@pytest.mark.usefixtures("esp32")
def test_endpoint_ids_are_unique() -> None:
    with pytest.raises(cv.Invalid, match="Endpoint ID 2 is used more than once"):
        CONFIG_SCHEMA(
            {CONF_ENDPOINTS: [{"light": "a", CONF_ENDPOINT_ID: 2}, {"switch": "b"}]}
        )


@pytest.mark.usefixtures("esp32")
@pytest.mark.parametrize("endpoint", [{}, {"light": "a", "switch": "b"}, "light"])
def test_endpoint_has_exactly_one_entity(endpoint: object) -> None:
    with pytest.raises(cv.Invalid):
        CONFIG_SCHEMA({CONF_ENDPOINTS: [endpoint]})


def _use_bluetooth(config: dict[str, Any]) -> None:
    config["esp32_ble_tracker"] = None


def _use_spi_ethernet(config: dict[str, Any]) -> None:
    config.pop("wifi")
    config["esp32"]["variant"] = "esp32c3"
    config["ethernet"] = {
        "type": "W5500",
        "clk_pin": 6,
        "mosi_pin": 7,
        "miso_pin": 2,
        "cs_pin": 10,
        "interrupt_pin": 4,
    }


@pytest.mark.parametrize(
    "change",
    [
        lambda c: None,
        # The phone sends the Wi-Fi network
        lambda c: c.update(wifi=None),
        lambda c: (c["matter"].update(bluetooth_pairing=False), _use_bluetooth(c)),
    ],
)
def test_valid_configs(
    validate: Callable[..., list[str]], change: Callable[[dict[str, Any]], None]
) -> None:
    assert validate(change) == []


@pytest.mark.parametrize(
    ("change", "message"),
    [
        (lambda c: c["esp32"].update(toolchain="platformio"), "ESP-IDF toolchain"),
        (lambda c: (c.pop("wifi"), c.update(network={})), "'wifi:' or 'ethernet:'"),
        (_use_spi_ethernet, "of the original ESP32"),
        (_use_bluetooth, "ESPHome's own Bluetooth components"),
        (
            lambda c: (
                c["matter"].update(bluetooth_pairing=False),
                c.update(wifi=None),
            ),
            "specify at least an SSID",
        ),
        (lambda c: c.update(mdns={"disabled": True}), "mDNS"),
        (lambda c: c["sensor"][0].pop("device_class"), "has no device class"),
        (
            lambda c: c["binary_sensor"][0].update(device_class="tamper"),
            "'tamper' has no Matter device type",
        ),
        (
            lambda c: c["sensor"][0].update(unit_of_measurement="m"),
            "doesn't support the unit 'm'",
        ),
    ],
)
def test_configs_that_cannot_work(
    validate: Callable[..., list[str]],
    change: Callable[[dict[str, Any]], None],
    message: str,
) -> None:
    errors = validate(change)
    assert any(message in error for error in errors), errors


def test_generated_code(
    generate_main: Callable[[str | Path], str],
    component_config_path: Callable[[str], Path],
) -> None:
    main_cpp = generate_main(component_config_path("base.yaml"))

    # The SDK needs the endpoints in the order of their IDs
    assert main_cpp.index("set_endpoint_id(3)") < main_cpp.index("set_endpoint_id(7)")
    # Fahrenheit is converted, because Matter always uses Celsius
    assert "SensorDeviceType::TEMPERATURE, 0.55555" in main_cpp

    defines = {define.name: str(define.value) for define in CORE.defines}
    assert defines["MATTER_ENDPOINT_COUNT"] == "2"
    assert defines["MATTER_PRODUCT_NAME"] == '"Test device"'
    # Without a passcode in the config, the device generates one
    assert "MATTER_PASSCODE" not in defines

    options = CORE.data["esp32"]["sdkconfig_options"]
    # A phone can find the device without the network
    assert "USE_MATTER_BLUETOOTH" in defines
    assert options["CONFIG_ENABLE_CHIPOBLE"] is True
    assert options["CONFIG_SUPPORT_TEMPERATURE_MEASUREMENT_CLUSTER"] is True
    assert options["CONFIG_SUPPORT_DOOR_LOCK_CLUSTER"] is False
