# Development Status

## Purpose
Minimal end-to-end BLE control for LilyGo T-Watch S3 from a laptop Python client.

Current goals implemented:
- Trigger watch vibration over BLE with a duration in milliseconds.
- Read latest battery status over BLE (`voltage`, `percent`).
- Export full battery history log over BLE to CSV.
- Support multi-watch deployment with per-device watch IDs.

Non-goals:
- No auth/pairing flow.
- No notifications/indications.
- No cloud/backend dependency.

## Current Repo State (as of 2026-04-27)
Firmware:
- `src/main.cpp`: BLE service, vibration write endpoint, battery log export endpoints, button behavior.
- `src/user_config.h`: per-device configuration, including BLE watch ID.

Python client:
- `scripts/ble_io.py`: shared scan/connect/disconnect/read/write helpers.
- `scripts/ble_vibrate.py`: `watch_vibrate(...)`.
- `scripts/ble_battery_check.py`: `watch_battery_check(...)`.
- `scripts/ble_download_battery_log.py`: full log export to CSV.
- `scripts/example_usage.py`: minimal examples of vibrate + battery check.

## BLE Contract (Source of Truth)
Device identity:
- BLE device name comes from `user_config::watch_id` (e.g. `W01`, `W02`, ...).
- All watches currently share one BLE service UUID:
  - `f9c0f6d0-3fdd-4ebf-a4e6-97f2e57b2811`

Characteristics:
- Vibration command write:
  - UUID: `5e98b6ae-586f-4891-b4a5-389f5b012718`
  - Payload: little-endian unsigned duration (up to 4 bytes used by firmware).
- Battery log control write:
  - UUID: `b3a72113-c485-4dd1-9ae9-a43f6d6f0c69`
  - `0x01`: begin export, `0x02`: clear log.
- Battery log data read:
  - UUID: `67303a8d-e976-42ab-8bd5-61a4171c6a5d`
  - Returns packetized records (`uptime_s`, `battery_mv`) until end packet.

## Multi-Watch Behavior
Firmware side:
- Each watch can advertise a unique BLE name by setting `user_config::watch_id`.

Python side:
- All high-level functions support optional `watch_id`.
- If `watch_id` is set:
  - client matches by advertised name/local name only.
- If `watch_id` is not set:
  - client selects first discovered device advertising the shared service UUID.

This avoids accidental random targeting when multiple watches are nearby, as long as `watch_id` is passed.

## Python API
Vibration:
```python
from ble_vibrate import watch_vibrate
watch_vibrate(duration=100, watch_id="W01")
```

Battery check:
```python
from ble_battery_check import watch_battery_check
voltage, percent = watch_battery_check(watch_id="W01")
```

Fallback behavior (no explicit target):
```python
watch_vibrate(duration=100)  # first matching watch by service UUID
```

## Device Configuration
Set per-watch ID before flashing:
- File: `src/user_config.h`
- Field: `user_config::watch_id`
- Example values: `W01`, `W02`, `W03`

## Build / Flash
From repo root:
```bash
~/.platformio/penv/bin/pio run
~/.platformio/penv/bin/pio run -t upload
```

Upload stability settings are in `platformio.ini`:
- `upload_speed = 115200`
- `upload_flags = --no-stub`

## Validation Checklist
- Watch advertises as configured `watch_id`.
- `watch_vibrate(..., watch_id="Wxx")` vibrates only target watch.
- `watch_battery_check(watch_id="Wxx")` returns expected values.
- Repeated connect/write/disconnect cycles handle occasional BlueZ teardown EOF safely.
- Battery log export script saves CSV without packet parse errors.
