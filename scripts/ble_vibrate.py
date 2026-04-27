#!/usr/bin/env python3
import asyncio
import struct

WATCH_NAME = "LilyWatch"
CHAR_UUID = "5e98b6ae-586f-4891-b4a5-389f5b012718"
VIBRATION_MS = 100
SCAN_TIMEOUT_S = 10.0
WRITE_WITH_RESPONSE = False


async def run() -> None:
    from bleak import BleakClient, BleakScanner

    dev = await BleakScanner.find_device_by_filter(
        lambda d, ad: d.name == WATCH_NAME or ad.local_name == WATCH_NAME,
        timeout=SCAN_TIMEOUT_S,
    )
    if not dev:
        raise RuntimeError(f"Watch '{WATCH_NAME}' not found")

    async with BleakClient(dev) as client:
        await client.write_gatt_char(
            CHAR_UUID, struct.pack("<I", VIBRATION_MS), response=WRITE_WITH_RESPONSE
        )
    print(f"Triggered vibration: {VIBRATION_MS} ms")


def main() -> None:
    asyncio.run(run())


if __name__ == "__main__":
    main()
