# Matter

Makes an ESP32 with ESPHome a [Matter](https://csa-iot.org/all-solutions/matter/) device, so that Matter controllers
such as Apple Home, Google Home, Amazon Alexa, SmartThings and Home Assistant can use it directly over the local network.
It uses Espressif's official SDK, [esp_matter](https://components.espressif.com/components/espressif/esp_matter).

This component is experimental. See [what has been tested](#what-has-been-tested) and the [limitations](#limitations).

## Example

```yaml
esphome:
  name: desk-lamp
  friendly_name: Desk lamp

esp32:
  variant: esp32c3
  toolchain: esp-idf  # Needed for Matter
  framework:
    type: esp-idf

wifi:
  ssid: !secret wifi_ssid
  password: !secret wifi_password

logger:
api:
ota:
  - platform: esphome

matter:
  endpoints:
    - light: lamp
    - sensor: room_temperature

light:
  - platform: monochromatic
    id: lamp
    name: Lamp
    output: lamp_output

output:
  - platform: ledc
    id: lamp_output
    pin: GPIO3

sensor:
  - platform: internal_temperature
    id: room_temperature
    name: Temperature
```

To use this branch with a development version of ESPHome:

```yaml
external_components:
  - source: github://kadziej/esphome@matter
    components: [matter]
```

## Pairing

1. Install the firmware. The device has to be connected to the network by ESPHome before it can be paired.
2. Open the log of the device, for example with `esphome logs`. It shows a pairing code such as `3497-011-2332` and a link
   to a QR code.
3. Add a Matter device in the app of the controller, and enter the code or scan the QR code. The app warns that the
   device is not certified, which is expected.

A new device can be paired for 48 hours after it starts; restart it to get another 48 hours. To add a second controller,
use the "share device" function of the first one, or the action `matter.open_commissioning_window`.

Every device generates its own pairing code and keeps it, also after an update or `matter.factory_reset`.

## Configuration

- **endpoints** (*Required*, list): The entities to share. Each item has exactly one of the entity keys below.
  - **binary_sensor**, **cover**, **fan**, **light**, **lock**, **sensor** or **switch** (ID): The entity.
  - **device_type** (*Optional*): What the entity is in Matter, see the table below.
  - **endpoint_id** (*Optional*, int): The number that controllers use for this entity. The default is the position in the
    list. Controllers mix up entities if the number changes, so add new endpoints at the end or set the numbers.
- **product_name** (*Optional*, string): The default is the friendly name of the device. At most 32 characters.
- **vendor_name** (*Optional*, string): The default is `ESPHome`. At most 32 characters.
- **passcode** and **discriminator** (*Optional*, int): Use a fixed pairing code instead of a generated one. The passcode
  is the secret of the pairing code: don't use the same one for several devices.
- **id** (*Optional*, ID): The ID for automations.

| Entity          | Matter device type                                                                                                                     |
| --------------- | -------------------------------------------------------------------------------------------------------------------------------------- |
| `binary_sensor` | `contact_sensor`, `occupancy_sensor`, `rain_sensor`, `water_freeze_detector`, `water_leak_detector`. Chosen by the device class if it can be. |
| `cover`         | Window covering, with position and tilt if the cover supports them                                                                     |
| `fan`           | Fan, with speed, oscillation and direction if the fan supports them                                                                    |
| `light`         | On/off, dimmable, color temperature or extended color light, depending on what the light supports                                      |
| `lock`          | Door lock                                                                                                                              |
| `sensor`        | `flow_sensor`, `humidity_sensor`, `light_sensor`, `pressure_sensor`, `temperature_sensor`. Chosen by the device class if it can be. Units are converted. |
| `switch`        | `on_off_plug_in_unit` (default) or `on_off_light`                                                                                      |

## Automations

- `matter.open_commissioning_window`: Allow another controller to pair with the same code. `timeout` is 3 to 15 minutes, and
  the default is 15 minutes.
- `matter.factory_reset`: Remove all controllers and restart. ESPHome's own settings are kept.
- `matter.is_commissioned` (condition): Whether at least one controller is paired.

```yaml
button:
  - platform: template
    name: Remove from Matter
    on_press:
      - matter.factory_reset:
```

## What has been tested

The control of all seven kinds of entities, reports of changes made in ESPHome, and staying paired after a restart were
tested on an emulated ESP32 with Ethernet, using the open source controller [matter.js](https://github.com/matter-js/matter.js).

Not tested yet: a real board, Wi-Fi while the firmware runs, and the apps of Apple, Google, Amazon and Samsung.

## Limitations

- Only ESP32 chips with ESP-IDF, and only over Wi-Fi or Ethernet. The firmware was built for the ESP32, ESP32-C3, ESP32-C6
  and ESP32-S3. The ESP32-P4 is not supported.
- Ethernet needs the internal Ethernet controller of the original ESP32, not an SPI module such as the W5500.
- Matter over Thread is not supported yet.
- The device is not paired over Bluetooth, so the network has to be configured in ESPHome.
- The device uses the test vendor ID of the Matter SDK. That is fine for your own devices, but some controllers need a
  setting to allow it: for Google Home,
  [create a Matter integration](https://developers.home.google.com/matter/integration/create) with vendor ID `0xFFF1` and
  product ID `0x8000`. Devices to sell need their own certified IDs.
- Matter needs about 640 KB of flash and a significant part of the RAM, so a big configuration may not fit in 4 MB of flash.
- Updates are installed with ESPHome, not through Matter.
