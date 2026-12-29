# Resin air quality monitor

A small USB-powered desktop monitor for a resin printing area. It shows a VOC index on an OLED and on a bar of eight LEDs that glows through the front of the case.

> **It does not tell you the air is safe.** The SGP41 shows whether VOCs are rising or falling compared with recent air. It doesn't measure ppm or identify resin fumes. Green only means close to usual. Keep using ventilation, gloves and a respirator, and keep the monitor away from resin and IPA splashes.

## Status

- The firmware compiles and links with no warnings for the ESP32-C3 (Arduino cores 2.0.17 and 3.0.7). Its logic was tested against a simulated sensor.
- Not yet confirmed on real hardware: the firmware, the circuit, the case fit, and how the glow looks through the printed wall.

## What's here

| Folder | Contents |
|---|---|
| `firmware/resin_air_monitor` | Arduino sketch |
| `platformio.ini` | PlatformIO setup |
| `docs/wiring.svg` | Wiring diagram |
| `hardware/sensor-in-lid` | Case with all the electronics in the lid |
| `hardware/sensor-on-base` | Earlier case, with the sensor on the base |

Each hardware folder has `BUILD.md`, `print/` (STL files, and a 3MF for Bambu Studio), `assembly.step`, and `source/` (the editable model, from a Claude 3D Builds design). The lid and base don't mix between the two versions. The clamp plate is the same.

## Parts

- ESP32-C3 SuperMini
- SGP41 breakout (small generic board)
- 1.3" SH1106 OLED, 4-pin I2C
- WS2812 stick, 8 LEDs, 54 mm long
- 1N4007 (or 1N4001) diode, 330 ohm resistor
- Six M3 x 8 mm screws

Measure your boards before printing. Generic ones vary.

## Wiring

![Wiring diagram](docs/wiring.svg)

| ESP32-C3 | Goes to |
|---|---|
| 3V3 | Screen VCC, sensor VCC |
| GPIO4 | Screen SDA, sensor SDA |
| GPIO5 | Screen SCL, sensor SCL |
| GPIO6 | 330 ohm resistor, then LED stick DIN |
| 5V | Diode (stripe toward the stick), then LED stick 5V |
| GND | Screen, sensor and LED stick GND |

## Load the firmware

Use either the Arduino IDE or PlatformIO.

### Arduino IDE

1. In Arduino IDE 2, add this under Settings > Additional boards manager URLs: `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. Install **esp32 by Espressif Systems** in Boards Manager.
3. Install **U8g2**, **Adafruit NeoPixel** and **Sensirion Gas Index Algorithm** in Library Manager.
4. Open `firmware/resin_air_monitor/resin_air_monitor.ino`.
5. Choose board **ESP32C3 Dev Module**, and set **USB CDC On Boot** to **Enabled**.
6. Pick the port and upload. If that fails, hold BOOT, tap RESET, release BOOT, and try again.

### PlatformIO

`platformio.ini` is set up for the ESP32-C3 SuperMini.

1. Install the PlatformIO extension in VS Code and open this folder.
2. Click **Upload** in the bottom bar. The first build downloads the tools and libraries.
3. Click **Serial Monitor** to see the readings.

From a terminal: `pio run -t upload`, then `pio device monitor`. If the upload fails, use the same BOOT and RESET steps.

### Serial output

Serial output is CSV at 115200 baud: `seconds,voc_index,nox_index,voc_raw,nox_raw`.

## Reading the bar

| LEDs lit | VOC index | Color |
|---|---|---|
| 1 / 2 / 3 | 1 / 80 / 120 and up | Green |
| 4 / 5 | 150 / 200 and up | Amber |
| 6 / 7 / 8 | 250 / 325 / 400 and up | Red |

- The bar is off while the sensor warms up. Green waits for 10 minutes of readings.
- The whole bar blinks red if the sensor stops responding.
- Start it in clean air, since it treats the air it starts in as normal.
- After 10 minutes in clean air, hold BOOT for 2 seconds to save a fixed reference.

The levels, brightness and startup light demo are settings at the top of the sketch.
