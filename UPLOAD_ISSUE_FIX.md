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
