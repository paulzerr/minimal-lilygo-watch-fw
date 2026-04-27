#!/usr/bin/env python3
from __future__ import annotations

import asyncio
import struct
from typing import Iterable

from ble_io import WRITE_WITH_RESPONSE, read_char, with_watch_client, write_char

LOG_CTRL_CHAR_UUID = "b3a72113-c485-4dd1-9ae9-a43f6d6f0c69"
LOG_DATA_CHAR_UUID = "67303a8d-e976-42ab-8bd5-61a4171c6a5d"
MAX_LOG_PACKETS = 4096

CTRL_BEGIN_EXPORT = 0x01
PACKET_DATA = 0x00
PACKET_END = 0x01
RECORD_STRUCT = struct.Struct("<IH")

BATTERY_EMPTY_MV = 3300
BATTERY_FULL_MV = 4200


def battery_percent_from_mv(battery_mv: int) -> int:
    if battery_mv <= BATTERY_EMPTY_MV:
        return 0
    if battery_mv >= BATTERY_FULL_MV:
        return 100
    numerator = (
        (battery_mv - BATTERY_EMPTY_MV) * 100 + ((BATTERY_FULL_MV - BATTERY_EMPTY_MV) // 2)
    )
    return numerator // (BATTERY_FULL_MV - BATTERY_EMPTY_MV)


def parse_packet(payload: bytes) -> tuple[int, list[tuple[int, int]]]:
    if len(payload) < 2:
        raise RuntimeError(f"Invalid packet length {len(payload)}; expected >= 2")

    packet_type = payload[0]
    record_count = payload[1]

    if packet_type == PACKET_END:
        return packet_type, []
    if packet_type != PACKET_DATA:
        raise RuntimeError(f"Unknown packet type {packet_type}")

    expected_length = 2 + (record_count * RECORD_STRUCT.size)
    if len(payload) < expected_length:
        raise RuntimeError(
            f"Invalid data packet length {len(payload)}; expected at least {expected_length}"
        )

    records: list[tuple[int, int]] = []
    offset = 2
    for _ in range(record_count):
        uptime_s, battery_mv = RECORD_STRUCT.unpack_from(payload, offset)
        records.append((uptime_s, battery_mv))
        offset += RECORD_STRUCT.size
    return packet_type, records


def last_record(records: Iterable[tuple[int, int]]) -> tuple[int, int] | None:
    latest: tuple[int, int] | None = None
    for record in records:
        latest = record
    return latest


async def watch_battery_check_async(
    *,
    watch_id: str | None = None,
    write_with_response: bool = WRITE_WITH_RESPONSE,
) -> tuple[float, int]:
    latest_record: tuple[int, int] | None = None

    async def _read_latest(client) -> None:
        nonlocal latest_record
        print("Battery: requesting latest sample")
        await write_char(
            client,
            LOG_CTRL_CHAR_UUID,
            bytes([CTRL_BEGIN_EXPORT]),
            response=write_with_response,
        )

        for packet_idx in range(1, MAX_LOG_PACKETS + 1):
            payload = await read_char(client, LOG_DATA_CHAR_UUID)
            packet_type, chunk = parse_packet(payload)
            if packet_type == PACKET_END:
                print(f"Battery: export complete after {packet_idx} packets")
                break
            if chunk:
                latest_record = last_record(chunk)
        else:
            raise RuntimeError(
                f"Battery export exceeded MAX_LOG_PACKETS={MAX_LOG_PACKETS}; aborting"
            )

    await with_watch_client(_read_latest, watch_id=watch_id)

    if latest_record is None:
        raise RuntimeError("No battery samples available from watch")

    _, battery_mv = latest_record
    voltage = battery_mv / 1000.0
    percent = battery_percent_from_mv(battery_mv)
    print(f"Battery: {voltage:.3f} V ({percent}%)")
    return voltage, percent


def watch_battery_check(
    *,
    watch_id: str | None = None,
    write_with_response: bool = WRITE_WITH_RESPONSE,
) -> tuple[float, int]:
    return asyncio.run(
        watch_battery_check_async(
            watch_id=watch_id,
            write_with_response=write_with_response,
        )
    )


def main() -> None:
    watch_battery_check()


if __name__ == "__main__":
    main()
