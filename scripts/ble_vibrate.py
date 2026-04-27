#!/usr/bin/env python3
import asyncio
import struct

WATCH_NAME = "LilyWatch"
SERVICE_UUID = "f9c0f6d0-3fdd-4ebf-a4e6-97f2e57b2811"
CHAR_UUID = "5e98b6ae-586f-4891-b4a5-389f5b012718"
VIBRATION_MS = 70
SCAN_TIMEOUT_S = 10.0
WRITE_WITH_RESPONSE = True
DISCONNECT_MAX_ATTEMPTS = 12
DISCONNECT_RETRY_DELAY_S = 0.25


async def disconnect_with_retries(client) -> None:
    if not client.is_connected:
        print("Disconnect: already disconnected")
        return

    for attempt in range(1, DISCONNECT_MAX_ATTEMPTS + 1):
        try:
            await client.disconnect()
            if not client.is_connected:
                print(f"Disconnect: success on attempt {attempt}")
                return
            print(f"Disconnect: still connected after attempt {attempt}")
        except EOFError:
            # BlueZ/dbus sometimes raises EOF during teardown even though link is down.
            if not client.is_connected:
                print(
                    f"Disconnect: success on attempt {attempt} "
                    "(EOF during teardown, link already down)"
                )
                return
            print(
                f"Disconnect: attempt {attempt} EOF during teardown; retrying"
            )
        except Exception as e:
            print(f"Disconnect: attempt {attempt} failed: {type(e).__name__}: {e}")
        await asyncio.sleep(DISCONNECT_RETRY_DELAY_S)

    raise RuntimeError(
        f"Disconnect failed after {DISCONNECT_MAX_ATTEMPTS} attempts"
    )


async def run() -> None:
    from bleak import BleakClient, BleakScanner

    def matches(d, ad) -> bool:
        uuids = {u.lower() for u in (ad.service_uuids or [])}
        return (
            d.name == WATCH_NAME
            or ad.local_name == WATCH_NAME
            or SERVICE_UUID.lower() in uuids
        )

    print(f"Scan: searching for '{WATCH_NAME}' ({SCAN_TIMEOUT_S}s)")
    dev = await BleakScanner.find_device_by_filter(
        matches,
        timeout=SCAN_TIMEOUT_S,
    )
    if not dev:
        raise RuntimeError(f"Watch '{WATCH_NAME}' not found")

    print(f"Scan: found {dev.address}")
    client = BleakClient(dev)
    try:
        print("Connect: starting")
        await client.connect()
        if not client.is_connected:
            raise RuntimeError("Connect failed: not connected")
        print("Connect: success")

        print(f"Write: sending {VIBRATION_MS} ms")
        await client.write_gatt_char(
            CHAR_UUID, struct.pack("<I", VIBRATION_MS), response=WRITE_WITH_RESPONSE
        )
        print(f"Write: success ({VIBRATION_MS} ms)")
    finally:
        await disconnect_with_retries(client)


def main() -> None:
    asyncio.run(run())


if __name__ == "__main__":
    main()
