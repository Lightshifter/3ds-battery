# 3DS Battery - Lightshifter

[![QR code for FBI Remote Install](qr/fbi-cia.png)](https://github.com/Lightshifter/3ds-battery/releases/download/v1.0/Lightshifter-3DS-Battery-v1.0.cia)

**Install on your 3DS:** in FBI choose *Remote Install*, then *Scan QR Code*, and scan the code above. Or download [Lightshifter-3DS-Battery-v1.0.cia](https://github.com/Lightshifter/3ds-battery/releases/download/v1.0/Lightshifter-3DS-Battery-v1.0.cia) from the [v1.0 release](https://github.com/Lightshifter/3ds-battery/releases/tag/v1.0) and install it with FBI.

A standalone battery monitor for the New Nintendo 3DS. It shows the exact battery percentage, voltage, charging state, estimated time to full charge and estimated play time left, plus a history graph.

- **Version:** 1.0
- **Title ID:** `000400000F3B7100`
- **Console:** New Nintendo 3DS only. Confirmed working on a New Nintendo 3DS XL.
- **Author:** Lightshifter
- **License:** MIT

## Setup

No setup is needed. Install the CIA and open 3DS Battery from the HOME Menu.

## Screenshots

![3DS Battery](screenshots/screenshot.png)

Screenshots are rendered from the app with sample data.

---

Standalone battery monitor for the Nintendo 3DS.

- Install `3DS-Battery.cia` with FBI, or launch `3DS-Battery.3dsx` from the Homebrew Launcher.
- Title ID: `000400000F3B7100`
- Product code: `CTR-P-BATT`

## Build and verify

```sh
make
python3 verify_cia.py
make screenshots-host
```

`make screenshots-host` renders the screens on a computer using simulated readings.

## Controls

- **RESET GRAPH** clears the history and restarts session and rate tracking.
- **EXIT (START)** or the START button returns to the HOME Menu.

## Readings and estimates

The app polls hardware once per second. Exact battery percentage comes from MCU; if unavailable, PTM provides an approximate five-level fallback.
Voltage is calculated as `raw * 5.0 / 256.0`, as documented by 3dbrew for MCUHWC:GetBatteryVoltage. libctru describes this approximately as 20 mV increments.

Time to Full Charge and Play Time Left are available immediately using New 3DS XL estimates. After a 2% change in the current power mode, the estimate blends in the measured rate. Changing between charging and battery power restarts rate tracking. The voltage guide is a general reference, not a battery health check.

## Third-party notices

The app code is MIT licensed (see LICENSE). It is built with devkitARM and libctru (zlib license). The bitmap fonts are rasterised from Barlow (and, where used, Rajdhani or Marcellus), which are licensed under the SIL Open Font License 1.1; see licenses/OFL-1.1.txt.

## Disclaimer

Unofficial homebrew, use at your own risk. Not affiliated with Nintendo.
