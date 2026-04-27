#!/usr/bin/env python3
from ble_battery_check import watch_battery_check
from ble_vibrate import watch_vibrate


# Example 1: trigger vibration
watch_vibrate(duration=500)
# optional:
#WATCH_ID = "W01"
#watch_vibrate(duration=100, watch_id=WATCH_ID)

# Example 2: check battery
voltage, percent = watch_battery_check()
print(f"Battery voltage: {voltage:.3f} V")
print(f"Battery percent: {percent}%")
