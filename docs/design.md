# Bike Computer Design Doc

Draft, December 2026. Decisions are marked **Decided**. Anything marked **Proposed** is a working suggestion that still needs a final call.

## 1. Overview

A handlebar cycling computer built on the Adafruit ESP32-S3 Feather with a GPS FeatherWing and a 3.2" Nextion Enhanced display (NX4024K032, 400 x 240). It shows speed, distance, elapsed time and elevation gain, supports laps, and logs rides.

## 2. Software architecture

**Decided: the display is dumb.**

- The Nextion only draws pages and reports touch events.
- The S3 owns everything else: ride state, GPS, the physical button, laps, logging, power and settings.
- The S3 tells the display what to show. The display never makes decisions.

Why: the screen stays swappable, and all the real logic lives in firmware that can be tested.

### 2.1 Data flow

**Proposed, for review.** Every step from the satellites to the personal site.

```mermaid
flowchart TD
    SAT(["GPS satellites"]) -->|radio signals| RCV["GPS FeatherWing receiver<br/>computes position, speed, UTC time"]
    RCV -->|"NMEA text, UART1, 9600 baud, 1 Hz"| GPS["gps_task<br/>assemble + parse RMC, GGA"]
    BARO["BMP390 barometer"] -->|"I2C, 4 Hz"| BT["baro_task<br/>pressure to altitude, smoothing"]
    BTN["Physical button"] -->|"GPIO interrupt"| BI["button handler<br/>debounce, tap vs hold"]
    NXIN["Nextion touch"] -->|"UART2 touch events"| DRX["display_rx_task<br/>decode taps"]

    GPS -->|gps_fix| Q[["Event queue"]]
    BT -->|baro_sample| Q
    BI -->|tap / hold| Q
    DRX -->|touch event| Q
    TICK["1 Hz timer"] -->|tick| Q

    Q --> RIDE["ride_task<br/>state machine + all calculations<br/>owns one RideState struct<br/>incl. lap snapshots"]

    RIDE -->|"snapshot, mutex"| UI["ui_task, 5 Hz<br/>keeps copy of last sent values<br/>sends only what changed"]
    UI -->|"UART2 commands<br/>speed.txt=&quot;17.4&quot;"| NX["Nextion<br/>draws the page"]

    RIDE -->|"track point, 1 Hz<br/>whole ride"| LOG["log_task<br/>buffer in RAM, write every 10 s"]
    LOG --> FS[("Flash, LittleFS<br/>packed binary, ~20 B per point<br/>+ summary JSON")]

    OFF["Hold to power off<br/>screen dark, boost off"] --> SYNC
    RETRY["Timer wake every 30 min<br/>while rides pending, max 4 h"] --> SYNC
    ON["Power on"] --> SYNC
    FS -->|"pending rides"| SYNC{"sync_task<br/>home Wi-Fi in range?"}
    SYNC -->|"yes: HTTPS POST"| SITE[("Personal site<br/>/api/rides<br/>decodes raw values")]
    SITE -->|"200 OK: delete local copy"| FS
    SYNC -->|"no: keep queued"| SLEEP(["Deep sleep"])
    SITE -.->|"later, optional"| STRAVA(["Strava"])
```

#### Step by step

**1. Satellites to receiver.** The satellites only broadcast timing signals. The receiver on the FeatherWing does the hard math and works out position, altitude, UTC time and speed. Speed comes from the Doppler shift of the signals, which is far more accurate than differencing positions, so the firmware uses the receiver's speed directly.

**2. Receiver to S3.** The receiver sends NMEA text sentences over UART1 (RX 38, TX 39) at 9600 baud, once a second.

- On boot, the S3 tells the receiver to send only `RMC` and `GGA`, the two sentences that matter. Less text, less parsing.
- `RMC`: fix valid, speed over ground, lat/lon, UTC date and time.
- `GGA`: fix quality, satellite count, HDOP, GPS altitude.
- 1 Hz to start. The receiver can go to 5 or 10 Hz later if speed feels laggy.

**3. Input tasks.** Each input source gets its own small FreeRTOS task (or interrupt) that turns raw bytes into a clean, typed event and drops it on one shared **event queue**.

| Source | Task | Event |
|---|---|---|
| GPS | `gps_task` | `gps_fix` (valid, speed, lat, lon, time, sats, HDOP) |
| Barometer | `baro_task` | `baro_sample` (smoothed altitude) |
| Button | GPIO interrupt + debounce | `button_tap`, `button_hold` |
| Touchscreen | `display_rx_task` | `touch` (page, component) |
| Timer | 1 Hz FreeRTOS timer | `tick` |

Input tasks never do ride math. They just translate.

**4. The ride task.** One task, `ride_task`, owns all ride state and does every calculation. It's the only thing allowed to change `RideState`, so there are no races between tasks.

**Decided:** `RideState` is one struct that holds everything, including lap data. It stays simple. Working out what changed is the UI task's job, not the ride state's.

| Value | How it's calculated |
|---|---|
| Speed | Receiver's speed over ground, converted from knots to mph, lightly smoothed. Shows dashes with no fix. |
| Distance | Haversine distance between consecutive fixes. Ignored when speed is under about 1.5 mph or HDOP is poor, so GPS drift at a red light doesn't add miles. |
| Elapsed time | Wall clock since the ride started, from the 1 Hz tick. Moving time is tracked separately for the log. |
| Elevation gain | Barometer altitude, counted only when it climbs past a dead band (start at 2 m, tune on real rides) so sensor noise doesn't add up. |
| Lap | Each lap press saves a snapshot of the current time, distance and gain inside `RideState`. Lap stats are "now minus the last snapshot". |
| Average speed | Distance divided by moving time. |

It also runs the screen state machine: start, ride, stop confirm, summary, settings, sleep.

**5. Ride task to display.** The ride task never talks to the display directly.

- After each update, it copies `RideState` into a shared **snapshot** guarded by a mutex.
- `ui_task` keeps its own copy of what it last sent to the display. 5 times a second it reads the snapshot, compares field by field against that copy, and sends only the values that changed.
- Commands are Nextion text like `speed.txt="17.4"` or `page ride`, each ending in three `0xFF` bytes, over UART2 (pins 9, 10) at 115200 baud.
- Animations like the lap roll-up are triggered by one command and run on the Nextion's own timers.

Why split it: the ride math runs at its own pace, the screen refreshes at its own pace, and a slow serial write never delays a calculation.

**6. Display draws.** The Nextion holds every page, font and image in its own flash (built in the Nextion Editor). When a `speed.txt` command arrives, it redraws that one text box. The S3 never sends pixels.

**7. Logging.** Logging runs the whole ride, not just at the end. Once a second the ride task sends a **track point** to `log_task`.

- Track point: time, lat, lon, speed, barometric altitude, lap number. Raw values only. All interpretation and visuals happen later on the site.
- `log_task` buffers points in RAM and appends them to flash every 10 seconds, since flash writes are slow and shouldn't stall the ride. A crash or dead battery loses at most 10 seconds.
- **Decided: packed binary, not text.** Each point is a fixed-size record of about 20 bytes:

  | Field | Type | Size |
  |---|---|---|
  | Seconds since ride start | `uint32` | 4 |
  | Latitude, degrees x 10^7 | `int32` | 4 |
  | Longitude, degrees x 10^7 | `int32` | 4 |
  | Speed, cm/s | `uint16` | 2 |
  | Baro altitude, decimetres | `int32` | 4 |
  | Lap number | `uint8` | 1 |
  | Flags (fix valid, etc.) | `uint8` | 1 |

  The file starts with a small header holding a format version and the ride's UTC start time, so the site can decode it and old files stay readable if the format changes.
- At stop, a small **summary JSON** is written next to it (totals, laps, start and end time). Stopping just closes the file. **There is no save button.** The ride is already on flash.
- File names come from GPS UTC time, e.g. `2026-12-16_0830.bin`.
- Space: a 2 hour ride is 7,200 points at about 20 bytes, roughly 145 KB. With about 2 MB of storage that's about a dozen rides. Text CSV would be about 430 KB a ride (4 or 5 rides), and GPX about three times that.

**8. Upload to the personal site.** Automatic. No button to press.

You usually stop the ride at home and then power off, so upload hooks into power off:

1. Hold to power off. The screen goes dark and the boost converter shuts off right away, so it feels off.
2. Behind the scenes the S3 stays awake and looks for a saved Wi-Fi network for a few seconds.
3. If it finds one, `sync_task` sends each pending ride to an API endpoint on the personal site, e.g. `POST /api/rides`, with the summary JSON and the binary file.
4. Once the site answers with success, the local file is deleted. Otherwise it stays queued.
5. The S3 goes into deep sleep.

**Retries if Wi-Fi wasn't there:**

- **Timed wake-ups.** While rides are pending, the S3 wakes from deep sleep about every 30 minutes, tries Wi-Fi, and sleeps again. Display stays off. Each try costs very little.
- **Capped.** Retries stop after a few hours (4 hours) so a forgotten ride doesn't slowly drain the battery in a drawer.
- **Power on.** It also checks on every power on, so a ride that ended at a coffee shop still gets home eventually.

**Other details:**

- Requests carry a device token so only the bike computer can post.
- The site decodes the binary file, converts to GPX where needed, stores the raw points, and shows the ride however it likes: map, stats, laps.
- Later, optional: the site forwards GPX to Strava through its upload API.

Why the site and not the device does the conversion: the device stays simple, and the site can change formats without a firmware update.

### 2.2 Task summary

| Task | Runs | Job |
|---|---|---|
| `gps_task` | On UART data | Read and parse NMEA |
| `baro_task` | 4 Hz | Read pressure, compute altitude |
| `display_rx_task` | On UART data | Decode touch events |
| `ride_task` | On every event | State machine and all math |
| `ui_task` | 5 Hz | Push changed values to the display |
| `log_task` | Every 10 s | Write track points to flash |
| `sync_task` | At power off, timed retries, power on | Upload pending rides over Wi-Fi |

### 2.3 Display protocol

The two halves talk over UART. The S3 sends commands like setting a value or changing page. The display sends back tap events.

**Next step:** write the command vocabulary, one entry per page, value and event. This is the contract between the two halves and should be settled before building the Nextion pages.

### 2.4 Decisions to review

- [ ] One central event queue and a single `ride_task` owning state
- [ ] GPS at 1 Hz to start
- [ ] Speed from the receiver's Doppler speed, not position differences
- [ ] Distance drift filter: ignore under 1.5 mph or poor HDOP
- [ ] 2 m dead band for elevation gain
- [ ] UI refresh at 5 Hz, send only changes
- [x] One `RideState` struct, lap data as snapshots, UI task does the diffing
- [x] Packed binary on device, about 20 bytes a point, with a versioned header; site interprets the raw values
- [x] Automatic upload at power off, no save button
- [x] Retry every 30 minutes, capped at 4 hours
- [ ] Upload to `POST /api/rides`, delete local copy only after success

## 3. User experience

### 3.1 Power on

- Long press the physical button to wake the device.
- The S3 turns the display's boost converter back on and the display boots.

### 3.2 Start screen

- A "Start your ride" screen. When you start, the letters morph into a bike, the bike zooms off screen, and the ride values appear.
- **Built as a flip book.** The Enhanced series has no GIF or video player, so each frame is an image and a timer swaps them.
- **Tap to skip** straight to the ride screen.
- The animation also covers the GPS cold start, which takes roughly 30 seconds.

### 3.3 GPS fix indicator

- Small GPS icon in the top status strip.
- Grey and blinking while searching, solid once locked.
- **You can start before a fix.** The timer runs, speed shows dashes, and values fill in once the GPS locks.

### 3.4 Ride screen

```
┌─────────────────────────────────────────┐
│ [STOP]                         🛰  ⚙     │  status strip
├─────────────────────────────────────────┤
│                           │             │
│     17.4                  │   0:48:12   │
│      mph                  │   elapsed   │
│   (about 2/3 width)       │             │
│                           │             │
├─────────────┬─────────────┼─────────────┤
│   12.6 mi   │  ▲ 340 ft   │   [ LAP ]   │
│   distance  │  elevation  │             │
└─────────────┴─────────────┴─────────────┘
```

**Decided**

- Speed in mph, biggest digits, upper left. It's the number you glance at most.
- Elapsed time upper right.
- Distance in miles bottom left.
- Elevation gain bottom middle.
- Lap button bottom right, directly under the time, so the right side reads as the time column.
- Settings icon top right, GPS fix icon just left of it.

**Proposed**

- Speed takes about two thirds of the width.
- A slim status strip along the top, with stop at the far left. That puts it diagonally opposite the lap button, as far from it as the screen allows.

### 3.5 Laps

- Works like a phone stopwatch. Each lap press logs the time, speed and distance since the previous lap.
- Triggered by a short press on the physical button or the on-screen lap button.
- **Slot machine summary:** a panel rolls up in the right column, covers the clock for a few seconds, then rolls away. Speed is never covered.
- Summary shows lap time, lap speed, average speed and lap distance.
- Easy on the Nextion: a timer slides the panel, no flip book needed.

### 3.6 Stopping a ride

Stopping takes two deliberate actions.

- **Same-spot undo:** after pressing stop, **cancel** appears exactly where stop was and **confirm** appears somewhere else. A double bump on a rough road lands on cancel.
- **Timeout:** no input for 5 seconds drops back to the ride screen.
- **From the button:** holding the physical button mid-ride opens the same stop screen. Hold again to confirm. A short tap cancels, same as the timeout.

The rule across the device: **hold means "I mean it", tap means "never mind".**

### 3.7 End of ride

- Stopping leads to a summary screen.
- Options: start another ride, or power off.

### 3.8 Power off

- Power off is a deep sleep, not a true cutoff. The screen goes dark immediately.
- Before sleeping, the S3 tries to upload pending rides over Wi-Fi (see 2.1, step 8).
- The S3 also switches off the display's boost converter through its enable pin. A sleeping Nextion still draws current, and through the boost that would drain the battery in a few days.
- Only the physical button can wake the device for you, since a sleeping screen can't sense a tap. The S3 may also wake itself on a timer to retry an upload, with the display left off.

### 3.9 Settings

- **Theme:** light or dark, possibly color themes later. A light background usually reads better in full sun, dark is nicer at dusk.
- **Units:** imperial by default, switchable.
- **Brightness:** sent as the Nextion `dim` command (0 to 100). The backlight is the biggest power draw, so this is also the main battery lever.

## 4. Hardware

The parts list and pin table live in the [README](../README.md). This section covers the reasoning behind them.

### 4.1 Hardware decisions

- **Barometer for elevation.** GPS altitude bounces several metres on a climb. A pressure sensor is much smoother, so elevation gain actually means something.
- **Boost converter with an enable pin.** The Nextion needs 5 V from a 3.7 V LiPo. A sleeping Nextion still draws current, so the S3 must be able to cut the boost entirely on power off.
- **Flat battery upgrade.** A flat 2500 mAh pack roughly doubles ride time, uses the same JST plug, and lies flat behind the screen. Preferred over an 18650 cell, which is too bulky.
- **Wake button on an RTC pin.** Only GPIO 0 to 21 can wake the S3 from deep sleep.

### 4.2 Serviceability

- Don't unsolder the Feather stack. It's one module, and everything else connects to it with plugs.
- Use plug-in connectors everywhere else, so any part can come out without a soldering iron. The battery (JST), barometer (STEMMA QT) and display (4-pin) already plug in. The button and boost converter still need connectors chosen.

## 5. Enclosure

### 5.1 Layout

The Feather stack is only a few mm longer than the display's short side, so it tucks behind the display and the case grows slightly. The flat battery lies behind the screen too.

### 5.2 Construction (proposed)

- **3D printed.** Printers are available at work.
- **Drafts in PLA** to check fit: does the stack slide in, do the holes line up. Expect three or four of these.
- **Final in PETG or ASA.** PLA softens in a hot car or full sun. If work doesn't stock PETG, a spool is about $20, or use an online print service.
- **Clamshell:** front half holds the screen, back half holds the electronics, closed with four screws into brass heat-set inserts so it can be opened many times without stripping threads.
- Chosen over a sliding screen, because a slide drags the gasket instead of compressing it and is hard to seal.

### 5.3 Sealing (proposed)

- No clear window over the screen, since it would block touch.
- The screen face stays exposed, sealed around its edge by a soft gasket that the bezel presses down on.
- Button sealing still to be designed.

### 5.4 Goal

Easy to open and maintain without giving up weather resistance. This is the product design and human factors part of the build.

## 6. Tooling

- The Nextion Editor is Windows only. It needs a Windows VM on the Mac.

## 7. Open questions

- [ ] Display command vocabulary (every page, value and event)
- [ ] End-of-ride summary screen contents
- [ ] Final stop button placement
- [ ] Settings page layout and how settings persist
- [ ] Review the proposed data flow in 2.4
- [ ] Rides page and API on the personal site
- [ ] How Wi-Fi credentials get onto the device
- [ ] Button choice, placement on the case, and how it's sealed
- [ ] Connector choice for the button and boost converter
- [ ] Final pin assignments
- [ ] Handlebar mount design
- [ ] Battery upgrade timing
