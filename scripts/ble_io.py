#!/usr/bin/env python3
from __future__ import annotations

import asyncio
from typing import Any, Awaitable, Callable, TypeVar

SERVICE_UUID = "f9c0f6d0-3fdd-4ebf-a4e6-97f2e57b2811"
SCAN_TIMEOUT_S = 10.0
WRITE_WITH_RESPONSE = True
DISCONNECT_MAX_ATTEMPTS = 12
DISCONNECT_RETRY_DELAY_S = 0.25

T = TypeVar("T")


def watch_matches(
    device: Any,
    advertisement_data: Any,
    *,
    watch_id: str | None = None,
) -> bool:
    uuids = {uuid.lower() for uuid in (advertisement_data.service_uuids or [])}
    if watch_id:
        return device.name == watch_id or advertisement_data.local_name == watch_id
    return SERVICE_UUID.lower() in uuids


async def find_watch(
    *,
    watch_id: str | None = None,
    scan_timeout_s: float = SCAN_TIMEOUT_S,
) -> Any:
    from bleak import BleakScanner

    if watch_id:
        print(f"Scan: searching for watch_id '{watch_id}' ({scan_timeout_s}s)")
    else:
        print(
            "Scan: searching for first watch advertising "
            f"{SERVICE_UUID} ({scan_timeout_s}s)"
        )
    device = await BleakScanner.find_device_by_filter(
        lambda d, ad: watch_matches(d, ad, watch_id=watch_id),
        timeout=scan_timeout_s,
    )
    if not device:
        if watch_id:
            raise RuntimeError(f"Watch with id '{watch_id}' not found")
        raise RuntimeError("No watch found advertising target service UUID")
    print(f"Scan: found {device.address}")
    return device


async def connect_watch(
    *,
    watch_id: str | None = None,
    scan_timeout_s: float = SCAN_TIMEOUT_S,
) -> Any:
    from bleak import BleakClient

    device = await find_watch(watch_id=watch_id, scan_timeout_s=scan_timeout_s)
    client = BleakClient(device)

    print("Connect: starting")
    await client.connect()
    if not client.is_connected:
        raise RuntimeError("Connect failed: not connected")
    print("Connect: success")
    return client


async def disconnect_with_retries(
    client: Any,
    max_attempts: int = DISCONNECT_MAX_ATTEMPTS,
    retry_delay_s: float = DISCONNECT_RETRY_DELAY_S,
) -> None:
    if not client.is_connected:
        print("Disconnect: already disconnected")
        return

    for attempt in range(1, max_attempts + 1):
        try:
            await client.disconnect()
            if not client.is_connected:
                print(f"Disconnect: success on attempt {attempt}")
                return
            print(f"Disconnect: still connected after attempt {attempt}")
        except EOFError:
            if not client.is_connected:
                print(
                    f"Disconnect: success on attempt {attempt} "
                    "(EOF during teardown, link already down)"
                )
                return
            print(f"Disconnect: attempt {attempt} EOF during teardown; retrying")
        except Exception as exc:
            print(
                "Disconnect: attempt "
                f"{attempt} failed: {type(exc).__name__}: {exc}"
            )
        await asyncio.sleep(retry_delay_s)

    raise RuntimeError(f"Disconnect failed after {max_attempts} attempts")


async def with_watch_client(
    operation: Callable[[Any], Awaitable[T]],
    *,
    watch_id: str | None = None,
) -> T:
    client = await connect_watch(watch_id=watch_id)
    try:
        return await operation(client)
    finally:
        await disconnect_with_retries(client)


async def write_char(
    client: Any,
    char_uuid: str,
    payload: bytes,
    *,
    response: bool = WRITE_WITH_RESPONSE,
) -> None:
    await client.write_gatt_char(char_uuid, payload, response=response)


async def read_char(client: Any, char_uuid: str) -> bytes:
    return bytes(await client.read_gatt_char(char_uuid))
