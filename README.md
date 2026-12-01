# ESP8266 VESC duty console

Control VESC duty from a USB serial console and read back motor status. The sketch uses the ESP8266's software UART for the VESC link and the VescUart library for sending motor commands. [VescUart](https://github.com/SolidGeek/VescUart)

## Wiring

Power the ESP8266 dev board over USB. The diagram shows the two 3.3 V UART signal wires and the shared ground.

| ESP8266 NodeMCU | A50S V2.2 |
| --- | --- |
| **D5 / GPIO14**, TX | **SDA / RX** |
| **D6 / GPIO12**, RX | **SCL / TX** |
| **G** directly below the printed **TX** | **GND** (bottom-right in the diagram) |

![Wires from the A50S connector pinout to the D5, D6, and lower G pads on the ESP8266 photo](docs/a50s-esp8266-wiring.png)

The A50S shares its UART pins with SDA and SCL. Select the UART app to use them for VESC packets. [A50S V2.2 pin definitions](https://github.com/vedderb/bldc/blob/26af69484014b6771d02e68c22f4cb96645b5f22/hwconf/teamtriforceuk/a50s_v22/hw_a50s_v22_core.h#L148-L173)

## VESC Tool

1. Set **App Settings → General → APP to Use** to **UART**.
2. Open **App Settings → UART** and set **Baudrate** to **38400 bps**.
3. Click **↓A (Write app configuration)** on the far-right toolbar.

Keep the VESC's command **Timeout** enabled so it can stop the drive if the ESP8266 loses power. The VESC applies its configured motor and battery current limits to duty commands. Check those limits under **Motor Settings → General → Current**.

## Build and use

```sh
pio run
pio run --target upload
pio device monitor --echo
```

The `nodemcuv2` environment targets NodeMCU 1.0 (ESP-12E). The ESP8266 **USB monitor stays at 115200 baud**. Select the ESP8266 port if PlatformIO prompts you.

Wait for `READY`. Enter a signed duty percentage such as `5` or `-5`, or enter `0` to release motor drive. Enter `status` to see the link state, requested and reported duty, electrical RPM, motor current, input voltage, and the VESC fault number.

At startup the console sends zero current and waits for a valid VESC reply. A missing or corrupt reply or a VESC fault clears the requested duty. The console keeps polling. Once it prints `READY` again, enter a fresh duty command to run. The ESP8266 refreshes an active command every 100 ms. Enter `0` before closing the monitor.

## Startup pulse example

Power the VESC first, then upload the [startup example](src/startup_pulse.cpp).

```sh
pio run -e startup_pulse -t upload
```

At boot the ESP8266 sends 20% duty every 100 ms for about five seconds, then releases motor drive. Press **RST** on the ESP8266 to repeat.

## Console diagnostics

| Code | Meaning |
| --- | --- |
| `101` | Enter a duty between -100 and 100 or use `status`. |
| `102` | The line was too long, contained a null byte, or crossed a link transition. Enter it again. |
| `103` | The VESC link is still waiting for a healthy reply. Check `link_error` and `rx_bytes`. |
| `201` | No reply bytes arrived. Check VESC power, UART mode and baud rate, both signal wires, and ground. |
| `202` | Bytes arrived, but the reply was incomplete or failed validation. Check baud rate and wiring. |
| `203` | The VESC reported a fault. The console prints the VESC's numeric fault code. |

The ESP8266 ROM emits its boot log at 74880 baud, which appears garbled in a 115200-baud monitor. The matching-speed `BOOT` line prints the ESP8266 reset code and reason. If it repeats, the ESP8266 is restarting. This project's monitor leaves DTR and RTS inactive. [ESP8266 boot log](https://docs.espressif.com/projects/esptool/en/latest/esp8266/advanced-topics/boot-mode-selection.html#boot-log)
