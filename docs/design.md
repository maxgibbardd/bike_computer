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

### Display protocol

The two halves talk over UART. The S3 sends commands like setting a value or changing page. The display sends back tap events.

**Next step:** write the command vocabulary, one entry per page, value and event. This is the contract between the two halves and should be settled before building the Nextion pages.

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

- Power off is a deep sleep, not a true cutoff.
- The S3 also switches off the display's boost converter through its enable pin. A sleeping Nextion still draws current, and through the boost that would drain the battery in a few days.
- Only the physical button can wake the device, since a sleeping screen can't sense a tap.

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
- [ ] Ride logging format and storage
- [ ] Button choice, placement on the case, and how it's sealed
- [ ] Connector choice for the button and boost converter
- [ ] Final pin assignments
- [ ] Handlebar mount design
- [ ] Battery upgrade timing
