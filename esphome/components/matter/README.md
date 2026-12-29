# Matter

Makes an ESP32 with ESPHome a [Matter](https://csa-iot.org/all-solutions/matter/) device, so that Matter controllers
such as Apple Home, Google Home, Amazon Alexa, SmartThings and Home Assistant can use it directly over the local network.
A new board is added with the app on a phone: scan a QR code, and the phone also sets up the Wi-Fi.

It uses Espressif's official SDK, [esp_matter](https://components.espressif.com/components/espressif/esp_matter).

This component is experimental. See [what has been tested](#what-has-been-tested) and the [limitations](#limitations).

## Example

A lamp on GPIO3. Nothing about the Wi-Fi network is in the configuration, so the same firmware works in every home.

```yaml
esphome:
  name: desk-lamp
  friendly_name: Desk lamp

esp32:
  variant: esp32c3
  toolchain: esp-idf  # Needed for Matter
  framework:
    type: esp-idf

logger:

wifi:  # Empty: the phone sends the network

matter:
  endpoints:
    - light: lamp

light:
  - platform: monochromatic
    id: lamp
    name: Lamp
    output: lamp_output

output:
  - platform: ledc
    id: lamp_output
    pin: GPIO3

# Hold the BOOT button for 10 seconds to start over
binary_sensor:
  - platform: gpio
    pin:
      number: GPIO9
      mode: INPUT_PULLUP
      inverted: true
    id: boot_button
    on_click:
      min_length: 10s
      max_length: 60s
      then:
        - matter.factory_reset:
```

To use this branch with a development version of ESPHome:

```yaml
external_components:
  - source: github://kadziej/esphome@matter
    components: [matter, wifi]
```

## Pairing

1. Install the firmware over USB and open the log. It shows a QR code. If the log distorts it, as in the browser, open the
   link that the log repeats every 30 seconds until the board is paired. It shows the same QR code.
2. Open the smart home app on the phone, choose to add a device, and scan the QR code or type the pairing code. Bluetooth
   has to be on.
3. The app warns that the device is not certified. That is expected: choose to add it anyway.

The phone finds the board over Bluetooth and sends the name and password of the Wi-Fi network that it uses itself. The
board only supports 2.4 GHz Wi-Fi (the ESP32-C5 also 5 GHz). After pairing, Bluetooth is turned off.

What the app needs besides that:

| App            | Preparation                                                                                                     |
| -------------- | --------------------------------------------------------------------------------------------------------------- |
| Apple Home     | A home hub (HomePod or Apple TV)                                                                                |
| Amazon Alexa   | An Echo that supports Matter                                                                                    |
| SmartThings    | A SmartThings hub                                                                                               |
| Google Home    | A Google hub. Once: [create a Matter integration](https://developers.home.google.com/matter/integration/create) with vendor ID `0xFFF1` and product ID `0x8000`, with the same Google account |
| Home Assistant | The Matter integration and the companion app. In the settings of the Matter server, enable the test-net DCL. On Android, the step for Google Home can be needed too |

Good to know:

- Every board generates its own pairing code and keeps it, also after an update or `matter.factory_reset`. So the QR code
  can be printed and put on the board. The log also has it as a number, such as `3497-011-2332`.
- A new board can be paired for 48 hours after it starts. Restart it to get another 48 hours.
- If pairing fails, for example because of a wrong password, just try again. The board keeps nothing of a failed attempt.
- To use the board in another home, use `matter.factory_reset`. It also erases the Wi-Fi network.
- To add a second app, use the "share device" function of the first one, or the action
  `matter.open_commissioning_window`.
- With a network under `wifi:`, the board connects to it at once. It can then be paired over that network or Bluetooth.
- With `api:`, set `reboot_timeout: 0s` if Home Assistant doesn't use it. Otherwise the board restarts every 15 minutes.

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
- **bluetooth_pairing** (*Optional*, boolean): Whether a phone can pair the device over Bluetooth and set up the Wi-Fi. The
  default is `true` on chips with Bluetooth. It can't be used together with ESPHome's own Bluetooth components, such as
  `esp32_ble_tracker`. If it's `false`, the network has to be configured under `wifi:`.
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
- `matter.factory_reset`: Remove all controllers and the Wi-Fi network that the phone sent, and restart. ESPHome's own
  settings are kept.
- `matter.is_commissioned` (condition): Whether at least one controller is paired.

```yaml
button:
  - platform: template
    name: Remove from Matter
    on_press:
      - matter.factory_reset:
```

## What has been tested

Tested on an emulated ESP32, with the open source controller [matter.js](https://github.com/matter-js/matter.js):

- The control of all seven kinds of entities, reports of changes made in ESPHome, and staying paired after a restart.
- Setting up the Wi-Fi from the controller: the right network, a wrong password, a network that doesn't exist, another
  attempt after a failure, the restart, and the factory reset. The emulator has no radio, so the Wi-Fi was simulated and
  the messages went over Ethernet instead of Bluetooth.
- The QR code from the log can be read by a scanner.

Not tested yet: a real board, real Bluetooth and Wi-Fi, and the apps of Apple, Google, Amazon and Samsung.

## Limitations

- Only ESP32 chips with ESP-IDF, and only over Wi-Fi or Ethernet. The firmware was built for the ESP32, ESP32-C3, ESP32-C6
  and ESP32-S3. The ESP32-P4 is not supported.
- Ethernet needs the internal Ethernet controller of the original ESP32, not an SPI module such as the W5500.
- Matter over Thread is not supported yet.
- The device uses the test vendor ID of the Matter SDK. That is fine for your own devices, but it causes the warning during
  pairing. Devices to sell need their own certified IDs.
- Matter needs about 640 KB of flash and a significant part of the RAM, so a big configuration may not fit in 4 MB of flash.
- Updates are installed with ESPHome, not through Matter.
