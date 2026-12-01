# ESP8266 VESC duty console

Set the VESC duty cycle from the ESP8266's USB serial console. The sketch sends motor commands over UART1 with the VescUart library. [VescUart](https://github.com/SolidGeek/VescUart)

## Wiring

Power the ESP8266 dev board over USB. Use the 3.3 V UART pins in this table.

| ESP8266 NodeMCU | A50S V2.2 |
| --- | --- |
| D4 / GPIO2 (UART1 TX) | SDA / RX |
| GND | GND |

In VESC Tool, set **App Settings → General → APP to Use** to **UART** and the baud rate under **App Settings → UART** to **115200**. Click **Write app configuration**.

## Build and use

Run these PlatformIO commands from the repo root with the ESP8266 connected over USB.

```sh
pio run
pio run --target upload
pio device monitor --echo
```

The `nodemcuv2` environment targets NodeMCU 1.0 (ESP-12E). The monitor uses **115200 baud**. Enter `5` for 5% duty, `-5` for reverse, or `0` to release motor drive. The console accepts percentages from `-100` to `100`, including decimals.

The ESP8266 refreshes an active command every 100 ms. Type `0` before closing the monitor. The VESC's configured command timeout applies if the ESP8266 stops sending.
