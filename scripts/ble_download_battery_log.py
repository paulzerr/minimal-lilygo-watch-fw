#!/usr/bin/env python3
import asyncio
import csv
import os
import struct
from datetime import datetime, timedelta, timezone

WATCH_ID = None  # e.g., "W01"; None -> first watch found by service UUID
SERVICE_UUID = "f9c0f6d0-3fdd-4ebf-a4e6-97f2e57b2811"
LOG_CTRL_CHAR_UUID = "b3a72113-c485-4dd1-9ae9-a43f6d6f0c69"
LOG_DATA_CHAR_UUID = "67303a8d-e976-42ab-8bd5-61a4171c6a5d"
SCAN_TIMEOUT_S = 10.0
WRITE_WITH_RESPONSE = True
DISCONNECT_MAX_ATTEMPTS = 12
DISCONNECT_RETRY_DELAY_S = 0.25
MAX_LOG_PACKETS = 4096
OUTPUT_CSV_PATH = ""  # Empty -> auto-name in current working directory.

CTRL_BEGIN_EXPORT = 0x01
PACKET_DATA = 0x00
PACKET_END = 0x01
RECORD_STRUCT = struct.Struct("<IH")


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


def parse_packet(payload: bytes) -> tuple[int, list[tuple[int, int]]]:
    if len(payload) < 2:
        raise RuntimeError(f"Invalid packet length {len(payload)}; expected >= 2")
    packet_type = payload[0]
    record_count = payload[1]

    if packet_type == PACKET_END:
        return packet_type, []

    if packet_type != PACKET_DATA:
        raise RuntimeError(f"Unknown packet type {packet_type}")

    expected = 2 + (record_count * RECORD_STRUCT.size)
    if len(payload) < expected:
        raise RuntimeError(
            f"Invalid data packet length {len(payload)}; expected at least {expected}"
        )

    records: list[tuple[int, int]] = []
    offset = 2
    for _ in range(record_count):
        uptime_s, battery_mv = RECORD_STRUCT.unpack_from(payload, offset)
        records.append((uptime_s, battery_mv))
        offset += RECORD_STRUCT.size
    return packet_type, records


def write_csv(records: list[tuple[int, int]], output_path: str) -> str:
    finished_at = datetime.now(timezone.utc)
    if not output_path:
        stamp = finished_at.strftime("%Y%m%dT%H%M%SZ")
        output_path = f"battery_log_{stamp}.csv"

    latest_uptime = max((uptime for uptime, _ in records), default=0)

    with open(output_path, "w", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        writer.writerow(
            [
                "index",
                "uptime_s",
                "battery_mv",
                "battery_v",
                "estimated_sample_utc",
                "downloaded_at_utc",
            ]
        )

        for idx, (uptime_s, battery_mv) in enumerate(records):
            delta_s = latest_uptime - uptime_s
            estimated_utc = finished_at - timedelta(seconds=delta_s)
            writer.writerow(
                [
                    idx,
                    uptime_s,
                    battery_mv,
                    f"{battery_mv / 1000.0:.3f}",
                    estimated_utc.isoformat(),
                    finished_at.isoformat(),
                ]
            )

    return os.path.abspath(output_path)


async def run() -> None:
    from bleak import BleakClient, BleakScanner

    def matches(d, ad) -> bool:
        uuids = {u.lower() for u in (ad.service_uuids or [])}
        if WATCH_ID:
            return d.name == WATCH_ID or ad.local_name == WATCH_ID
        return SERVICE_UUID.lower() in uuids

    if WATCH_ID:
        print(f"Scan: searching for watch_id '{WATCH_ID}' ({SCAN_TIMEOUT_S}s)")
    else:
        print(
            "Scan: searching for first watch advertising "
            f"{SERVICE_UUID} ({SCAN_TIMEOUT_S}s)"
        )
    dev = await BleakScanner.find_device_by_filter(
        matches,
        timeout=SCAN_TIMEOUT_S,
    )
    if not dev:
        if WATCH_ID:
            raise RuntimeError(f"Watch with id '{WATCH_ID}' not found")
        raise RuntimeError("No watch found advertising target service UUID")

    print(f"Scan: found {dev.address}")
    client = BleakClient(dev)
    records: list[tuple[int, int]] = []
    try:
        print("Connect: starting")
        await client.connect()
        if not client.is_connected:
            raise RuntimeError("Connect failed: not connected")
        print("Connect: success")

        print("Export: begin")
        await client.write_gatt_char(
            LOG_CTRL_CHAR_UUID,
            bytes([CTRL_BEGIN_EXPORT]),
            response=WRITE_WITH_RESPONSE,
        )

        for packet_idx in range(1, MAX_LOG_PACKETS + 1):
            payload = bytes(await client.read_gatt_char(LOG_DATA_CHAR_UUID))
            packet_type, chunk = parse_packet(payload)
            if packet_type == PACKET_END:
                print(f"Export: complete after {packet_idx} packets")
                break
            records.extend(chunk)
        else:
            raise RuntimeError(
                f"Export exceeded MAX_LOG_PACKETS={MAX_LOG_PACKETS}; aborting"
            )
    finally:
        await disconnect_with_retries(client)

    output_path = write_csv(records, OUTPUT_CSV_PATH)
    print(f"Saved: {output_path}")
    print(f"Samples: {len(records)}")


def main() -> None:
    asyncio.run(run())


if __name__ == "__main__":
    main()
