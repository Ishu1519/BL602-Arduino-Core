import asyncio
import sys
from bleak import BleakScanner, BleakClient

TARGET_NAME = "BL602_BLE_TEST"
UUID_FFF1 = "0000fff1-0000-1000-8000-00805f9b34fb"
UUID_FFF2 = "0000fff2-0000-1000-8000-00805f9b34fb"


async def run_ble_test():
    print(f"[1/6] Scanning for BLE device '{TARGET_NAME}' (up to 10s)...")
    device = await BleakScanner.find_device_by_name(TARGET_NAME, timeout=10.0)
    if device is None:
        print(f"[FAIL] Device '{TARGET_NAME}' not found during BLE scan.")
        return 1

    print(f"[PASS] Found {device.name} @ {device.address}")

    notifications = []

    def handle_notify(_sender, data: bytearray):
        msg = data.decode("utf-8", errors="replace")
        notifications.append(msg)
        print(f"  [NOTIFY FFF2] {msg}")

    print(f"[2/6] Connecting to {device.address}...")
    async with BleakClient(device, timeout=15.0) as client:
        print(f"[PASS] Connected={client.is_connected}")

        print("[3/6] Enumerating GATT services...")
        found_fff1 = False
        found_fff2 = False
        for svc in client.services:
            print(f"  Service {svc.uuid}: {svc.description}")
            for ch in svc.characteristics:
                print(f"    Char {ch.uuid} props={ch.properties}")
                if ch.uuid.lower() == UUID_FFF1:
                    found_fff1 = True
                if ch.uuid.lower() == UUID_FFF2:
                    found_fff2 = True

        if not (found_fff1 and found_fff2):
            print("[FAIL] Expected characteristics FFF1/FFF2 not found!")
            return 2

        print("[4/6] Reading initial FFF1 value...")
        init_val = bytes(await client.read_gatt_char(UUID_FFF1)).decode("utf-8", errors="replace")
        print(f"[PASS] Initial FFF1 = '{init_val}'")

        print("[5/6] Subscribing to FFF2 notifications and waiting 2.5s...")
        await client.start_notify(UUID_FFF2, handle_notify)
        await asyncio.sleep(2.5)
        if not notifications:
            print("[FAIL] No notifications received on FFF2!")
            return 3
        print(f"[PASS] Received {len(notifications)} notification(s)")

        print("[6/6] Writing 'HELLO_BLE' to FFF1 and verifying echo + readback...")
        await client.write_gatt_char(UUID_FFF1, b"HELLO_BLE", response=True)
        await asyncio.sleep(0.5)
        readback = bytes(await client.read_gatt_char(UUID_FFF1)).decode("utf-8", errors="replace")
        print(f"[PASS] FFF1 Readback = '{readback}'")
        await client.stop_notify(UUID_FFF2)

        if readback != "HELLO_BLE":
            print("[FAIL] Readback mismatch!")
            return 4
        if not any("ECHO:HELLO_BLE" in n for n in notifications):
            print("[WARN] Readback succeeded, ECHO notification not observed yet.")

    print("\n[SUCCESS] Full BL602 BLE End-to-End Verification PASSED!")
    return 0


if __name__ == "__main__":
    sys.exit(asyncio.run(run_ble_test()))
