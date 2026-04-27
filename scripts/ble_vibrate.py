#!/usr/bin/env python3
from __future__ import annotations

import asyncio
import struct

from ble_io import WRITE_WITH_RESPONSE, with_watch_client, write_char

VIBRATION_CHAR_UUID = "5e98b6ae-586f-4891-b4a5-389f5b012718"
DEFAULT_VIBRATION_MS = 70


def _validate_duration_ms(duration: int) -> int:
    if duration < 0:
        raise ValueError("duration must be >= 0 ms")
    if duration > 0xFFFFFFFF:
        raise ValueError("duration must be <= 4294967295 ms")
    return duration


async def watch_vibrate_async(
    duration: int = DEFAULT_VIBRATION_MS,
    *,
    watch_id: str | None = None,
    write_with_response: bool = WRITE_WITH_RESPONSE,
) -> None:
    duration_ms = _validate_duration_ms(duration)

    async def _send(client) -> None:
        print(f"Write: sending {duration_ms} ms")
        await write_char(
            client,
            VIBRATION_CHAR_UUID,
            struct.pack("<I", duration_ms),
            response=write_with_response,
        )
        print(f"Write: success ({duration_ms} ms)")

    await with_watch_client(_send, watch_id=watch_id)


def watch_vibrate(
    duration: int = DEFAULT_VIBRATION_MS,
    *,
    watch_id: str | None = None,
    write_with_response: bool = WRITE_WITH_RESPONSE,
) -> None:
    asyncio.run(
        watch_vibrate_async(
            duration=duration,
            watch_id=watch_id,
            write_with_response=write_with_response,
        )
    )


def main() -> None:
    watch_vibrate()


if __name__ == "__main__":
    main()
