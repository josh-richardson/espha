# espha

ESP-IDF firmware for the Waveshare ESP32-S3-Touch-AMOLED-1.8. A minimal
home-screen launcher plus a Wi-Fi app, persistent top status bar, and
auto-connect on boot, built on esp-brookesia v0.7 and LVGL v9.5.

## Layout

```
espha/
├── brookesia-waveshare-starter/   actual firmware source (tracked)
├── patches/                       local patches to upstream deps
├── scripts/bootstrap.sh           fresh-clone setup
│
├── esp-idf-v5.5.4/                (gitignored — cloned by bootstrap)
├── esp-brookesia/                 (gitignored — cloned by bootstrap)
├── Waveshare-ESP32-components/    (gitignored — cloned + patched by bootstrap)
└── .espressif-local/              (gitignored — toolchain, ~4 GB, per-platform)
```

All dependencies live inside this workspace. Nothing is installed globally.

## First-time setup

Requires `git` and [`uv`](https://docs.astral.sh/uv/).

```bash
git clone git@github.com:josh-richardson/espha.git
cd espha
./scripts/bootstrap.sh
```

This clones pinned versions of ESP-IDF (v5.5.4), esp-brookesia, and the
Waveshare BSP; applies the local SH8601 display patch; creates a uv venv
for the project; and installs the ESP-IDF toolchain under
`.espressif-local/` (~4 GB, platform-specific).

Then drop your credentials into `brookesia-waveshare-starter/main/wifi_credentials.h`
— this file is **gitignored** (never committed) and a placeholder stub is
created by the bootstrap on first run:

```c
#pragma once
#define WIFI_SSID "your-ssid"
#define WIFI_PASS "your-pass"
```

If the file is missing at build time, `main.cpp` falls back to empty
defaults and the on-screen Connect button reports "No credentials
configured" at runtime.

## Build / flash / monitor

Use the project-local wrapper — it sources the toolchain env into the
workspace venv and leaves your global shell untouched:

```bash
cd brookesia-waveshare-starter
./scripts/idf set-target esp32s3     # once
./scripts/idf build
./scripts/idf -p /dev/ttyACM0 flash monitor
```

Override the serial port with `ESPHA_PORT=/dev/tty...`.

## Persistent serial logger

Catches black-screen freezes and boot crashes without tying up a terminal:

```bash
./scripts/serial-log --bg     # detach, stream to logs/serial.log
./scripts/serial-log --stop   # kill background logger
tail -F logs/serial.log
```

Reconnects automatically when the board resets or the USB tty disappears.

## BSP patch

`patches/waveshare-bsp-sh8601.patch` fixes four bring-up bugs in the
Waveshare SH8601 panel driver (DMA-capable draw buffer, sw-rotate
disabled, buffer-size math). Applied automatically by `bootstrap.sh`.
See `brookesia-waveshare-starter/DISPLAY_BRINGUP_NOTES.md` for the
full story.

## Pinned versions

| Dep | Version |
|---|---|
| ESP-IDF | `v5.5.4` |
| esp-brookesia | `2cc1458` |
| Waveshare-ESP32-components | `e14c959` |

Update by editing the constants at the top of `scripts/bootstrap.sh`.
