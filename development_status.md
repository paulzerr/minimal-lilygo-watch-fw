# Development Status

## Purpose
Minimal end-to-end BLE control for LilyGo T-Watch S3 from a laptop Python script.

Goal implemented:
- Python client finds watch over BLE.
- Python client connects.
- Python client sends vibration duration `X` (ms).
- Firmware receives command and vibrates for that duration.

Non-goals (intentionally not implemented):
- No multi-command protocol.
- No auth/pairing flow.
- No notifications/indications.
- No cloud/backend dependency.

## Current Repo State (as of 2026-04-27)
Key files:
- `src/main.cpp`: watch firmware with BLE write endpoint and vibration trigger.
- `scripts/ble_vibrate.py`: laptop BLE client (top-of-file params only, no CLI args).
- `platformio.ini`: PlatformIO environment for T-Watch S3.

Local git worktree currently has uncommitted changes in:
- `src/main.cpp`
- `scripts/ble_vibrate.py`

## Why This Exists
Original need was a super-minimal proof that a laptop can remotely trigger watch vibration with a duration defined in Python, with minimal code and clear behavior.

## BLE Contract (Source of Truth)
Device identity:
- Device name: `LilyWatch`
- Service UUID: `f9c0f6d0-3fdd-4ebf-a4e6-97f2e57b2811`
- Vibration characteristic UUID: `5e98b6ae-586f-4891-b4a5-389f5b012718`

Write payload:
- Unsigned integer duration in milliseconds.
- Encoded little-endian.
- Firmware reads up to first 4 bytes.

Firmware behavior on write:
- Stores requested ms in `pendingVibrationMs`.
- In `loop()`, if non-zero: vibrates for that duration, then clears pending value.

## Firmware Details
Implemented in `src/main.cpp`:
- BLE constants and UUIDs.
- GATT service + writable characteristic (`WRITE` + `WRITE_NR`).
- Characteristic callback parses little-endian ms and queues command.
- Disconnect callback restarts advertising to keep device discoverable after each client disconnect.

Relevant logic blocks:
- BLE constants, write parsing, callbacks.
- `bleInit()` creates service/characteristic and starts advertising.
- `setup()` calls `bleInit()`.
- `loop()` executes queued vibration command.

## Python Client Details
Implemented in `scripts/ble_vibrate.py`:
- Top-of-script params only (no CLI).
- Scan filter matches by name OR service UUID.
- Explicit connect -> write -> disconnect sequence.
- Write uses response mode (`WRITE_WITH_RESPONSE = True`) to avoid silent write failures.
- Disconnect has retries with terminal output on every unexpected condition.

Current top parameters:
- `WATCH_NAME`
- `SERVICE_UUID`
- `CHAR_UUID`
- `VIBRATION_MS`
- `SCAN_TIMEOUT_S`
- `WRITE_WITH_RESPONSE`
- `DISCONNECT_MAX_ATTEMPTS`
- `DISCONNECT_RETRY_DELAY_S`

## Problems Encountered and Fixes
### 1) Watch found once, then later "Watch not found"
Symptom:
- First run worked.
- Subsequent runs often failed discovery.

Root cause:
- Advertising was not reliably resumed after disconnect.
- Name-only scan is less reliable than service UUID matching.

Fixes applied:
- Firmware: restart advertising in BLE server disconnect callback.
- Python: scan match now uses name OR service UUID.

Result:
- Device discovery became consistently reliable.

### 2) Intermittent `EOFError` during disconnect after successful vibration
Symptom:
- Vibration occurs, but script sometimes errors during disconnect with `EOFError` from BlueZ/dbus stack.

Root cause:
- Linux BlueZ/dbus teardown race/intermittency, not a command-delivery failure.

Fixes applied:
- Replaced context-manager disconnect path with explicit lifecycle control.
- Added disconnect retries and explicit logging for each attempt.
- Added targeted `EOFError` handling:
  - If `EOFError` occurs and `client.is_connected` is already false, treat as successful disconnect.
- Kept hard failure if disconnect never succeeds across retries.

Result:
- No silent failures.
- Command success remains explicit.
- Disconnect behavior is robust and transparent.

Note:
- A true elimination of BlueZ/dbus EOF conditions depends on host BLE stack/runtime stability; script can only handle it safely and explicitly.

## Exact Reproduction From Scratch
Run all commands from repo root:
- `/home/rainfern/ALL_PROJECTS/2026 - lily watch/v2`

### A) Flash firmware
1. Build:
```bash
~/.platformio/penv/bin/pio run
```
2. Upload to watch (USB connected):
```bash
~/.platformio/penv/bin/pio run -t upload
```

### B) Prepare Python environment
1. Install dependency:
```bash
python3 -m pip install bleak
```

### C) Configure desired vibration duration
Edit `scripts/ble_vibrate.py`:
- Set `VIBRATION_MS` to desired value.

### D) Trigger vibration
Run:
```bash
python3 scripts/ble_vibrate.py
```

Expected successful flow in terminal:
- `Scan: searching ...`
- `Scan: found ...`
- `Connect: success`
- `Write: success (...)`
- `Disconnect: success ...`

Also acceptable/handled outcome:
- `Disconnect: success on attempt N (EOF during teardown, link already down)`

This is treated as success because the write already completed and the link is already down.

## Quick Validation Checklist
- Button press vibration path still works on device.
- Running `python3 scripts/ble_vibrate.py` repeatedly triggers vibration each time.
- Occasional teardown EOF is handled with explicit terminal output.
- No hidden/silent failure paths in script control flow.

## Current Next Steps
None defined by user at this time.

## If a New Agent Starts Here
Do not redesign architecture. Preserve minimalist intent.
Only touch these surfaces unless explicitly requested:
- `src/main.cpp` for BLE/watch behavior.
- `scripts/ble_vibrate.py` for host control behavior.






# Upload Issue And Fix

## Problem
PlatformIO upload failed on `/dev/ttyACM0` with:

`A fatal error occurred: No serial data received.`

The log showed it connected first, then failed immediately after:

`Changing baud rate to 921600`

## What That Means
The board and port were detected correctly, but the serial link dropped when esptool switched to high-speed stub upload mode.

## Fix Applied
In `platformio.ini`, upload settings were changed to a more stable mode:

- `upload_speed = 115200` (was `921600`)
- added:
  - `upload_flags =`
  - `  --no-stub`

## File Changed
- `platformio.ini`

## Resulting Upload Command
Use:

`pio run -t upload`
