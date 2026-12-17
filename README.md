# Bike Computer

A DIY handlebar cycling computer. Speed, distance, elapsed time, elevation gain and laps on a touchscreen, with rides logged on the device.

Built on an ESP32-S3 with ESP-IDF, a GPS FeatherWing and a Nextion touch display. The design decisions live in [docs/design.md](docs/design.md).

![build](https://github.com/maxgibbardd/bike_computer/actions/workflows/build.yml/badge.svg)

## Status

Early firmware. The S3 reads the GPS over UART and assembles NMEA sentences. Display, ride logic, laps, power management and the enclosure are still being designed.

## Features (planned)

- Big speed readout, plus distance, elapsed time and elevation gain
- Lap button with a roll-up lap summary
- Starts before GPS fix, fills in once it locks
- Two-step stop with same-spot cancel
- One physical button: hold to wake or stop, tap for lap
- Light and dark themes, units and brightness settings
- Deep sleep with the display fully powered down

## Hardware

| Part | Status | Notes |
|---|---|---|
| Adafruit ESP32-S3 Feather (4 MB flash, 2 MB PSRAM) | Have | Main controller |
| Adafruit Ultimate GPS FeatherWing | Have | Soldered to the Feather as one stack, about 51 mm long |
| Nextion Enhanced NX4024K032 | Have | 3.2", 400 x 240 touch display, runs on 5 V |
| 3.7 V LiPo, 1200 mAh | Have | Upgrade path: flat 2500 mAh pack, same JST plug |
| Barometric pressure sensor | To buy | e.g. Adafruit BMP390 on STEMMA QT, for smooth elevation |
| 5 V boost converter | To buy | Needs an enable pin so the S3 can cut display power |
| Momentary push button | To buy | Wake, stop, lap |
| Handlebar mount | To design | |

Enclosure: 3D printed clamshell, PLA for fit drafts and PETG or ASA for the final.

## Wiring

| Connection | Pins | Status |
|---|---|---|
| GPS UART | TX 39, RX 38 | In firmware |
| Status LED | GPIO 13 | In firmware |
| Display UART | 9, 10 | Proposed |
| Boost converter enable | GPIO 6 | Proposed |
| Button | GPIO 5 to ground, internal pull-up | Proposed |
| Barometer | STEMMA QT (I2C) | Proposed |
| Battery | Feather JST socket | Decided |

Boost converter: input from the Feather's BAT pin, ground to ground, 5 V output to the display's +5V pin.

The wake button has to sit on an RTC-capable pin (GPIO 0 to 21) to wake the S3 from deep sleep.

## Repo layout

```
firmware/      ESP-IDF project (target esp32s3)
  main/        app entry point and NMEA parsing
docs/          design doc and notes
tests/         tests (not yet written)
tools/         helper scripts (not yet written)
.github/       CI build on every push
```

## Building

Needs ESP-IDF v6.1.1.

```sh
. $IDF_PATH/export.sh      # or your own alias
cd firmware
idf.py set-target esp32s3  # first time only
idf.py build
idf.py -p <port> flash monitor
```

CI builds the firmware on every push with the same ESP-IDF version.

## Display

The Nextion is a dumb display. It draws pages and reports taps, and the S3 runs everything else. Pages are built in the Nextion Editor, which is Windows only (run it in a VM on macOS).
