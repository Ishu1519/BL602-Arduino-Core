import argparse
import asyncio
import hashlib
import os
import struct
import sys
import time
from bleak import BleakScanner, BleakClient

TARGET_NAME = "BL602_BLE_TEST"
UUID_FFF1 = "0000fff1-0000-1000-8000-00805f9b34fb"
UUID_FFF3 = "0000fff3-0000-1000-8000-00805f9b34fb"
UUID_FFF4 = "0000fff4-0000-1000-8000-00805f9b34fb"

CMD_START = 0x01
CMD_DATA = 0x02
CMD_ABORT = 0x04

DEFAULT_OTA = os.path.join("build_out", "ota", "dts40M_pt2M_boot2release_c84016", "FW_OTA.bin.ota")


def load_and_verify_ota(path: str) -> bytes:
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < 512:
        raise ValueError(f"OTA file too small: {len(data)} bytes")
    hdr = data[:512]
    body = data[512:]
    magic = hdr[:16]
    img_type = hdr[16:20].split(b"\x00")[0].decode("ascii", errors="ignore")
    decl_len = struct.unpack("<I", hdr[20:24])[0]
    decl_sha = hdr[64:96].hex()
    calc_sha = hashlib.sha256(body).hexdigest()

    if magic != b"BL60X_OTA_Ver1.0":
        raise ValueError(f"Invalid magic: {magic!r}")
    if len(body) != decl_len:
        raise ValueError(f"Size mismatch: body={len(body)} vs header={decl_len}")
    if calc_sha.lower() != decl_sha.lower():
        raise ValueError(f"SHA-256 mismatch: {calc_sha} != {decl_sha}")

    print(f"[PKG] Verified {path}")
    print(f"      Total={len(data)} B (Header=512 B, Payload={decl_len} B, Type={img_type})")
    print(f"      SHA256={calc_sha}")
    return data


async def ota_upload(ota_data: bytes, target_name: str, corrupt_test: bool = False) -> int:
    if corrupt_test:
        # Flip one byte inside payload body while leaving header SHA untouched -> must be rejected!
        buf = bytearray(ota_data)
        buf[1024] ^= 0xFF
        ota_data = bytes(buf)
        print("[TEST] Corrupt-package mode enabled (flipped byte at offset 1024)")

    print(f"[1/5] Scanning for '{target_name}'...")
    dev = await BleakScanner.find_device_by_name(target_name, timeout=12.0)
    if dev is None:
        print(f"[FAIL] Device '{target_name}' not found.")
        return 1
    print(f"[PASS] Found {dev.name} @ {dev.address}")

    msg_queue: asyncio.Queue[str] = asyncio.Queue()

    def on_status(_sender, raw: bytearray):
        msg = raw.decode("utf-8", errors="replace")
        msg_queue.put_nowait(msg)

    async def wait_msg(timeout: float = 15.0) -> str:
        return await asyncio.wait_for(msg_queue.get(), timeout=timeout)

    print(f"[2/5] Connecting to {dev.address}...")
    async with BleakClient(dev, timeout=15.0) as client:
        ver_before = bytes(await client.read_gatt_char(UUID_FFF1)).decode("utf-8", errors="replace")
        await client.write_gatt_char(UUID_FFF1, b"VER?", response=True)
        ver_str = bytes(await client.read_gatt_char(UUID_FFF1)).decode("utf-8", errors="replace")
        print(f"[INFO] Device version before OTA: {ver_str} (FFF1 was '{ver_before}')")

        await client.start_notify(UUID_FFF4, on_status)

        print(f"[3/5] Sending CMD_START (total={len(ota_data)} bytes)...")
        start_pkt = struct.pack("<BI", CMD_START, len(ota_data))
        await client.write_gatt_char(UUID_FFF3, start_pkt, response=True)

        chunk_max = 128
        while True:
            msg = await wait_msg(timeout=20.0)
            print(f"  [DEV] {msg}")
            if msg.startswith("READY:"):
                parts = msg.split(":")
                chunk_max = min(int(parts[1]), 220)
                print(f"[PASS] Target ready: slot={parts[2]} addr={parts[3]} cap={parts[4]} B, chunk={chunk_max} B")
                break
            if msg.startswith("ERR:"):
                print(f"[FAIL] Device rejected OTA start: {msg}")
                return 2

        print("[4/5] Streaming header (512 B) + firmware payload (4 KB windows)...")
        t0 = time.time()
        offset = 0
        total = len(ota_data)

        # Window 0 = 512 bytes (OTA Header), then 4096-byte windows
        while offset < total:
            win_size = 512 if offset == 0 else min(4096, total - offset)
            win_end = offset + win_size

            pos = offset
            while pos < win_end:
                n = min(chunk_max, win_end - pos)
                pkt = struct.pack("<BI", CMD_DATA, pos) + ota_data[pos : pos + n]
                await client.write_gatt_char(UUID_FFF3, pkt, response=False)
                pos += n
                await asyncio.sleep(0.008)

            # Wait for device window ACK or final OK/ERR
            while True:
                msg = await wait_msg(timeout=15.0)
                if msg.startswith("ACK:"):
                    ack_off = int(msg.split(":")[1])
                    pct = (ack_off / total) * 100.0
                    elapsed = max(0.01, time.time() - t0)
                    kbps = (ack_off / 1024.0) / elapsed
                    print(f"\r  Progress: {ack_off:,}/{total:,} B ({pct:.1f}%) @ {kbps:.1f} KB/s", end="", flush=True)
                    offset = ack_off
                    break
                elif msg.startswith("OK:"):
                    elapsed = max(0.01, time.time() - t0)
                    print(f"\n  [DEV] {msg} ({total/1024.0/elapsed:.1f} KB/s)")
                    offset = total
                    break
                elif msg.startswith("ERR:"):
                    print(f"\n  [DEV_ERR] {msg}")
                    return 3 if not corrupt_test else 0
                else:
                    print(f"\n  [DEV] {msg}")

    if corrupt_test:
        print("[FAIL] Corrupt package was NOT rejected!")
        return 4

    print("\n[5/5] Waiting 6.5s for BL602 hal_reboot() into new slot and verifying over BLE...")
    await asyncio.sleep(6.5)
    dev2 = await BleakScanner.find_device_by_name(target_name, timeout=15.0)
    if dev2 is None:
        print(f"[FAIL] '{target_name}' did not reappear after reboot.")
        return 5

    async with BleakClient(dev2, timeout=15.0) as client2:
        await client2.write_gatt_char(UUID_FFF1, b"VER?", response=True)
        ver_after = bytes(await client2.read_gatt_char(UUID_FFF1)).decode("utf-8", errors="replace")
        print(f"[PASS] Reconnected after reboot! New device version: {ver_after}")

    print("[SUCCESS] BLE OTA End-to-End Upgrade PASSED!")
    return 0


def main():
    ap = argparse.ArgumentParser(description="BL602 Battery-Efficient BLE OTA Uploader")
    ap.add_argument("--file", "-f", default=DEFAULT_OTA, help="Path to FW_OTA.bin.ota")
    ap.add_argument("--name", "-n", default=TARGET_NAME, help="Target BLE device name")
    ap.add_argument("--corrupt-test", action="store_true", help="Flip 1 byte to verify SHA-256 rejection")
    args = ap.parse_args()

    ota_data = load_and_verify_ota(args.file)
    return asyncio.run(ota_upload(ota_data, args.name, args.corrupt_test))


if __name__ == "__main__":
    sys.exit(main())
