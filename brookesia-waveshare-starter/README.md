# Brookesia Waveshare Starter

This is a small ESP-IDF starter project for the `Waveshare ESP32-S3-Touch-AMOLED-1.8` board.

It uses:

- the public Waveshare BSP component for display, touch, audio, and SPIFFS
- public `esp-brookesia` components for logging, task scheduling, and service structure
- LVGL for the on-device UI

This is not the closed Waveshare factory launcher. It is a clean starting point for your own firmware.

## What It Does

On boot the app:

- starts the Waveshare display and touch stack
- mounts the `storage` SPIFFS partition at `/spiffs`
- starts Brookesia `ServiceManager`
- binds Brookesia `CustomService`
- creates a simple home screen with:
  - a title
  - a status line
  - a tap counter
  - a heartbeat updated by Brookesia's `TaskScheduler`

It also registers two Brookesia custom service functions:

- `set_status_text(text)` updates the status line
- `get_status()` returns the current status text, tap count, and heartbeat

## Layout

- [main/main.cpp](./main/main.cpp)
- [main/idf_component.yml](./main/idf_component.yml)
- [partitions.csv](./partitions.csv)
- [spiffs/hello.txt](./spiffs/hello.txt)

## Requirements

- ESP-IDF `>= 5.5, < 6.0`
- This workspace already contains local clones of:
  - `../esp-brookesia`
  - `../Waveshare-ESP32-components`
- This workspace now also contains:
  - `../esp-idf-v5.5.4`

The project manifest uses local `override_path` entries pointing at those clones.

## Python Environment

The Python environment is intentionally local to this project and managed with `uv`.

It uses:

- project venv: `.venv`
- ESP-IDF checkout: `../esp-idf-v5.5.4`
- ESP-IDF constraint file cache: `../.espressif-local/espidf.constraints.v5.5.txt`

If you need to recreate it:

```bash
cd /home/joshua/code/espha/brookesia-waveshare-starter
rm -rf .venv
uv venv .venv
uv pip install --python .venv/bin/python \
  --constraint ../.espressif-local/espidf.constraints.v5.5.txt \
  -r ../esp-idf-v5.5.4/tools/requirements/requirements.core.txt
```

No system `pip` or global Python environment is required for that flow.

## Build

```bash
cd /home/joshua/code/espha/brookesia-waveshare-starter
./scripts/idf set-target esp32s3
./scripts/idf build
./scripts/idf -p /dev/ttyACM0 app-flash monitor
```

## Next Steps

- replace the demo UI in `main.cpp` with your own screens
- add more Brookesia custom service functions for board actions
- use `/spiffs` for assets or config
- split the UI and service code into separate modules once the app grows

## Note

`idf.py` is provided by the local ESP-IDF checkout, not by a globally installed package. Use `./scripts/idf ...` so it always runs with the project-local venv and the pinned ESP-IDF checkout.