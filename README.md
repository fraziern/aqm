# Resin air quality monitor

A small USB-powered desktop monitor for a resin printing area. It shows a VOC index on an OLED and on a bar of eight LEDs that glows through the front of the case.

> **It does not tell you the air is safe.** The SGP41 shows whether VOCs are rising or falling compared with recent air. It doesn't measure ppm or identify resin fumes. Green only means close to usual. Keep using ventilation, gloves and a respirator, and keep the monitor away from resin and IPA splashes.

## Status

- The firmware compiles for the ESP32-C3 on Arduino cores 2.0.17 and 3.0.7.
- On real hardware, the light demo, screen and sensor readings work. It hasn't had a long run or a VOC response test yet.
- Not yet confirmed: the case fit, and how the glow looks through the printed wall.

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

### Fit the readings to the lid

If the lid hides part of the screen, send the letter `r` over serial. A ruler shows for 2 minutes, with ticks 2 rows apart and a number every 8 rows. Set `SCREEN_BOTTOM` at the top of the sketch to the lowest row you can see, then upload again.

## Troubleshooting

Lines that start with `#` in the serial output are diagnostics. Send the letter `d` to get a report. It repeats every 15 seconds while the screen or sensor is missing.

- **SDA or SCL held low:** a short, or a board wired wrong.
- **SDA or SCL floating:** a loose wire, or no power at the boards.
- **Bar blinks amber:** neither the screen nor the sensor answers. **Blinks red:** no sensor readings.

- **"The screen missed N bytes":** the screen is refusing data. Check its solder joints. No such line means none were missed.

Tapping RESET also drops the USB connection, so Serial Monitor may hang. Press Ctrl+C and open it again.

### Why software I2C?

The firmware runs I2C in plain code instead of using the ESP32-C3's I2C hardware, which jammed on this build:

- The hardware hung while starting the screen, at both 400 kHz and 100 kHz. Each message then waited about a second, so startup took over two minutes. The 100 kHz test is on the `i2c-100khz` branch.
- With software I2C, the same screen, sensor and wires ran for 7.5 minutes with no missed bytes.
- The cause isn't proven. The main suspect is the ESP32-C3's I2C hardware or its driver (tested with Arduino core 2.0.17). A signal problem that only upsets the hardware is still possible.

Similar reports:

- [arduino-esp32 #8454](https://github.com/espressif/arduino-esp32/issues/8454): one-second hang on an ESP32-C3 after a device refuses a message
- [esp-idf #9777](https://github.com/espressif/esp-idf/issues/9777): clock line left low after a refused byte
- [LovyanGFX #960](https://github.com/lovyan03/LovyanGFX/pull/960): ESP32-C3 locks up while starting a similar OLED

## Reading the bar

| LEDs lit | VOC index | Color |
|---|---|---|
| 1 / 2 / 3 | 1 / 80 / 120 and up | Green |
| 4 / 5 | 150 / 200 and up | Amber |
| 6 / 7 / 8 | 250 / 325 / 400 and up | Red |

- The bar slowly breathes while it shows a level. Set `BREATH_MS` to 0 for a steady light.
- The bar is off while the sensor warms up. Green waits for 10 minutes of readings.
- The whole bar blinks red if the sensor stops responding.
- Start it in clean air, since it treats the air it starts in as normal.
- After 10 minutes in clean air, hold BOOT for 2 seconds to save a fixed reference.

These are levels for deciding when to ventilate, not health limits.

### NOx warning

NOx has its own index, whose normal value is 1. Above 20, the screen highlights the NOx line and shows `NOx: VENT` in turn with the VOC status. The warning ends below 15. The LED bar follows VOCs only.

The levels, brightness and startup light demo are settings at the top of the sketch.
