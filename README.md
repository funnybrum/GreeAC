# Gree AC Controller

Local Wi-Fi interface for the Gree Airy 18, built on a Shelly 1PM Gen4. The Shelly switches mains power to the AC, measures its electrical consumption, and reads its operating state from the stock Gree Wi-Fi module. A local HTTP API exposes the AC and Shelly status and controls the mains relay.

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

The relay turns on at startup. Use `/on` to restore mains power and `/off` to cut it. AutoOff cuts mains after the measured load stays below 80 W for more than one hour. This limits the energy used by the AC's pan heater while the unit is idle. Without this a cold thay can consume 1.7kWh with the AC staying off.

### Local HTTP API

| Endpoint | Function |
| --- | --- |
| `GET /get` | Read AC status, mains relay state, and electrical measurements. |
| `GET /on` | Restore mains power to the AC. |
| `GET /off` | Cut mains power to the AC. |
| `GET /settings` | Open the configuration page. The root path redirects here. |
| `GET /logs` | Show recent controller logs. |
| `GET /blink` | Flash the Shelly's status LED. |
| `GET /reboot` | Restart the Shelly. |
| `POST /update` | Upload a firmware image over the air. |

In `/get`, `load` is the mains relay state and `ac.power` is the Gree operating state. For example, `load` can be `"on"` while `ac.power` is `"off"`. The `ac` object also reports `mode`, `setpoint` in whole degrees Celsius, `fan`, `horizontal_vane`, and `vertical_vane`. Vane positions are reported as Gree position codes.

The first Gree poll can start once the relay reports 11 seconds on. Further polls run every 10 seconds. AC fields are `null` while mains is off, during startup, or when the corresponding reading is unavailable. Direct AC setting changes are planned in the [integration spec](docs/gree-airy-integration-spec.md).

### Verify Gree AC status

```sh
curl -sS http://gree-ac/get
```

With the relay off, check that `load` is `"off"` and all fields under `ac` are `null`. Restore mains through `/on`, then check `/get` during startup and again after the first poll. Change an AC setting with the IR remote and check that `/get` reflects it after the next poll. If the readings stay unavailable, check `/logs` for Gree polling messages.

## InfluxDB integration

The Shelly can publish power, current, voltage, power factor, and free heap to a local InfluxDB database without authentication. Configure the database and intervals in `/settings`. A 30-second collection interval and a 1,800-second push interval are a starting point. The controller also pushes when its telemetry buffer nears capacity.

## OTA update

Build the firmware first, then run this from the project root. Use the controller hostname or its IP address.

```sh
device=http://gree-ac
curl -H "Origin: $device" -F 'image=@.pio/build/SHELLY_1PM_GEN4/firmware.bin' "$device/update"
```
