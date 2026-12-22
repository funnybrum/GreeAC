# Power monitor
## Summary

Custom firmware for the following smart plugs:
 * Sonoff Pow R2 (with CSE7789B)
 * Koogeek P1EU (same as BlitzWolf BW-SHP2)
 * Shelly 1PM Gen4 (ESP32-C6 with 8 MB flash and BL0942 power meter)

This branch targets the Shelly 1PM Gen4. See the [Shelly hardware notes](docs/shelly-1pm-gen4-hardware.md) for the board revision and pinout.

## Note

Dedicated branch for an AC. The AC is used rarely and when outside temperautre is below
 2C it turns on a pan heater. That pan heater consumes ~1.7kWh per day even if the AC stays off.
 The power monitor has dedicated shut down timer that monitors the AC consumption. If it stays in
 the predefined range of ~70W for more than an hour - the AC gets turned off.

 The relay is not most suitable for that purpose, but hopefully the AC has an inrush current
 limiting. The AC is Gree Airy 18.

On the Shelly, the relay turns on at startup. One press of the onboard button turns it on, and two or more quick presses turn it off.


## Compiling

The Shelly build uses the [ESP32Base](https://github.com/funnybrum/ESP32Base) library. PlatformIO fetches the pinned dependency and builds the default `SHELLY_1PM_GEN4` environment when you run `pio run` from the project root.

Initial flashing should be done with a USB to 3.3 V serial adapter. Disconnect mains and follow the [Shelly service connector notes](docs/shelly-1pm-gen4-hardware.md#service-connector-and-reset-behavior). With the board in download mode, run `pio run -t upload`.

The Sonoff Pow R2 uses ESP8266 with 4MB flash and the Koogeek P1EU uses ESP8258 with 1MB flash. The original flashing references for those devices are below.

 * [Sonoff POW R2](https://github.com/xoseperez/espurna/wiki/Hardware-Itead-Sonoff-POW-R2)
 * [Koogeek P1EU](https://github.com/xoseperez/espurna/wiki/Hardware-BLITZWOLF-BW-SHP2)
 * [Koogeek P1EU v2.3](https://github.com/arendst/Sonoff-Tasmota/issues/4303)

## Over-the-air programming

The firmware supports OTA update. Below curl command executed from the project root will perform the update:

```sh
device=http://power-monitor
curl -H "Origin: $device" -F 'image=@.pio/build/SHELLY_1PM_GEN4/firmware.bin' "$device/update"
```

## Network configuring

After the firmware is successfully flashed and the microcontroler restarted it will enter in access point mode and open a network named power-monitor. Join that network. If your computer needs a manual IP address, use 192.168.0.2 with network mask 255.255.255.0. Go to http://192.168.0.1/ and you'll see the settings page.

Configure the desired network preferences. If the controller fail to join the specified WiFi network - it will enter AP mode again and can be accessed for reconfiguration as noted above.

## InfluxDB integration

On the settings page there is a section with InfluxDB parameters. Most of them are self-explaining. The DB must not be password protected. After proper configuration the controller will push the telemetry data to the InfluxDB on regular intervals (specified by push interval). Wi-Fi stays on while telemetry is collected and pushed, so the HTTP endpoints remain available.

As guide for configuring the push and collect intervals - I use 30 seconds for collection interval and 1800 seconds for push interval. If the internal buffer used for telemetry data gets full before the next push cycle - the microcontroller will flush the buffer to the configured InfluxDB database.

## Debugging

There are several log messages produced by the firmware. In order to access them - go to the http://ip_addr/logs and you'll see the last 1024 bytes of log messages.

## HTTP API endpoints
Once flashed the microcontroller will start a web server with the following endpoints
 * http://{ip_addr}/ -> redirect to http://{ip_addr}/settings
 * http://{ip_addr}/settings -> Configuration page.
 * http://{ip_addr}/get -> Returns power, current, voltage, power factor, energy, board temperature and `load`. The `load` field reports the relay output as `"on"` or `"off"` and defaults to `"off"` if the state is unknown.
 * http://{ip_addr}/on -> Turn on the power to the connected device.
 * http://{ip_addr}/off -> Turn of the power to the connected device.
 * http://{ip_addr}/reboot -> Reboots the microcontroller.
 * http://{ip_addr}/blink -> Flash the status LED.
 * http://{ip_addr}/logs -> Return the logs from the microcontroller.
 * http://{ip_addr}/update -> ESP32 OTA firmware update endpoint.
