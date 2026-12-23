# Gree AC Controller

Local Wi-Fi interface for the Gree Airy 18, built on a Shelly 1PM Gen4. The Shelly switches mains power to the AC and measures its electrical consumption. The local HTTP API controls the relay and reads and sets AC operating settings through the stock Gree Wi-Fi module.

## Hardware

The controller runs on the Shelly 1PM Gen4 with an ESP32-C6, a BL0942 power meter, and an onboard temperature sensor. The Gree Airy 18 retains its stock Wi-Fi module. See the [Shelly hardware notes](docs/shelly-1pm-gen4-hardware.md) for the board and service connector.

## Building the project

Run `pio run` from the project root. PlatformIO builds the `SHELLY_1PM_GEN4` environment and fetches the pinned [ESP32Base dependency](https://github.com/funnybrum/ESP32Base).

For initial serial flashing, follow the [service connector and reset notes](docs/shelly-1pm-gen4-hardware.md#service-connector-and-reset-behavior). With the board in download mode, run `pio run -t upload`.

## Using the controller

### First boot

On first boot, connect to the Wi-Fi access point named `gree-ac` and open [the setup page](http://192.168.0.1/). Set the hostname and Wi-Fi credentials, then save and restart. After the controller joins the LAN, open `/settings` at its hostname or IP address to update network, meter calibration, or telemetry settings. If it cannot join the configured network, it returns to access point mode.

The Shelly must be able to reach the Gree module on the LAN. The firmware contacts `192.168.1.215:7000` and learns the module's MAC address during discovery. The IP and port are defined in [GreeAc.cpp](src/GreeAc.cpp).

### Mains power and AutoOff

The relay turns on at startup. Use `/on` to restore mains power and `/off` to cut it. While the relay is on, AutoOff counts time when the AC reports off or its power state is unavailable. It cuts mains after 30 continuous minutes in either state, including transitions between them. The timer resets when the AC reports on or the relay turns off. This limits the energy used by the AC's pan heater, which can consume 1.7 kWh on a cold day while the AC is idle.

### Local HTTP API

| Endpoint | Function |
| --- | --- |
| `GET /get` | Read AC status, mains relay state, and electrical measurements. |
| `GET /set` | Stage one or more AC settings from query parameters. |
| `GET /help` | List the supported `/set` settings and values in plain text. |
| `GET /on` | Restore mains power to the AC. |
| `GET /off` | Cut mains power to the AC. |
| `GET /settings` | Open the configuration page. The root path redirects here. |
| `GET /logs` | Show recent controller logs. |
| `GET /blink` | Flash the Shelly's status LED. |
| `GET /reboot` | Restart the Shelly. |
| `POST /update` | Upload a firmware image over the air. |

#### Read current AC state

`GET /get` returns JSON with electrical measurements, board temperature, the mains relay state (`load`), and the `ac` object. The relay can be `"on"` while `ac.power` is `"off"`.

| Field under `ac` or in the `/set` query | Values |
| --- | --- |
| `power` | `on`, `off` |
| `mode` | `auto`, `cool`, `dry`, `fan`, `heat` |
| `setpoint` | Target temperature in whole degrees Celsius. The controller accepts `8`–`30`. |
| `fan` | `auto`, `low`, `medium-low`, `medium`, `medium-high`, `high` |
| `horizontal_vane` | `default`, `full-swing`, `left`, `center-left`, `center`, `center-right`, `right` |
| `vertical_vane` | `default`, `full-swing`, `top`, `upper`, `middle`, `lower`, `bottom`, `top-swing`, `upper-swing`, `middle-swing`, `lower-swing`, `bottom-swing` |

All six fields are always present. An unavailable reading is JSON `null`, including while mains is off or before the first successful poll. Polling can start once the relay reports 11 whole seconds on and repeats every 10 seconds.

#### Set AC operating settings

`GET /set` takes `name=value` query parameters separated by `&`. A valid request restores mains if needed, queues the settings, and returns an empty `202 Accepted`. With no parsed parameters, it returns the same response without switching the relay or queuing settings. An invalid value, duplicate field, or unknown parameter returns `400 Bad Request`.

The HTTP server skips query segments without an equals sign. Use `fan=` to send an explicit empty value, which returns `400`.

Include `power=on` to also switch on AC operating power. The controller sends queued fields together once the relay reports at least 11 whole seconds on and the Gree session is ready. If several accepted requests update the same field before the send, the latest value wins.

For setpoints below 16 °C, check `ac.setpoint` after a poll to see whether the AC applied the requested value.

```sh
device=http://workshop-ac

# Switch the AC on in heat mode at 22 °C with medium fan speed.
curl -i "$device/set?power=on&mode=heat&setpoint=22&fan=medium"

# Center the horizontal vane and use full vertical swing.
curl -i "$device/set?horizontal_vane=center&vertical_vane=full-swing"
```

#### Sanity-check the mode, set temperature, and vanes

After running the heat and vane commands, allow for startup if mains was off and check what the AC reports after a poll. With `jq` installed, select the fields below. The sample shows the reported values when the AC applies all four settings.

```sh
curl -sS "$device/get" | jq '.ac | {mode, setpoint, horizontal_vane, vertical_vane}'
```

```json
{
  "mode": "heat",
  "setpoint": 22,
  "horizontal_vane": "center",
  "vertical_vane": "full-swing"
}
```

If a reading stays unavailable or a setting does not appear, check `curl -sS "$device/logs"` for polling or command failures. The AC can constrain fan or vane settings in some operating modes. Use the polled values to confirm what it applied.

To change the mode by itself after this check, run the following command.

```sh
curl -i "$device/set?mode=cool"
```

## InfluxDB integration

The Shelly can publish power, current, voltage, power factor, and free heap to a local InfluxDB database without authentication. Configure the database and intervals in `/settings`. A 30-second collection interval and a 1,800-second push interval are a starting point. The controller also pushes when its telemetry buffer nears capacity.

## OTA update

Build the firmware first, then run this from the project root. Use the controller hostname or its IP address.

```sh
device=http://gree-ac
curl -H "Origin: $device" -F 'image=@.pio/build/SHELLY_1PM_GEN4/firmware.bin' "$device/update"
```
