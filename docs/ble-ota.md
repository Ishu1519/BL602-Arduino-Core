# Battery-Efficient BL602 BLE & Wireless BLE OTA

Tested on **Ai-Thinker Ai-WB2-M1-I (BL602C40, 40 MHz XTAL, 4 MiB GD25Q32 `0xC8401680`)** using the native Bouffalo `bl_iot_sdk` BLE stack (`blecontroller` + `blestack`).

---

## Why Custom Verified BLE OTA (Instead of Wi-Fi or SDK `oad_api.c`)

1. **Battery Efficiency:** Unlike Wi-Fi OTA, the [`native/bl602_ble_ota`](../native/bl602_ble_ota) firmware never starts `hal_wifi_start_firmware_task()` or `tcpip_init()`.
   - Zero Wi-Fi TX/RX current spikes or background beacon/ARP overhead.
   - Idle CPU executes `wfi` via `vApplicationIdleHook`.
   - Runtime advertising power mode switchable via `ble_pwr fast` (`100–150 ms`) or `ble_pwr low` (`1000–1200 ms`).
   - During OTA, the device temporarily boosts connection parameters (`15–30 ms` interval via `bt_conn_le_param_update`) and erases only the needed `4K`-aligned sectors in `64 KB` steps (`bl_mtd_erase`) to minimize transfer time and flash energy.
2. **Why `bl_iot_sdk` `CONFIG_BT_OAD_SERVER` (`oad_api.c`) Was Not Used:**
   - Upstream `oad_api.c` calls ARM Cortex-M `SCB->AIRCR` reset code and legacy `bl_boot2.h` APIs rather than BL602 RISC-V `hal_reboot()` / `bl_mtd`.
   - Upstream `oad_api.c` does not verify CRC32 or SHA-256 before switching Boot2 partitions.
3. **Dual-Slot + SHA-256 Safety (`ble_ota.c`):**
   - Writes strictly to the **inactive** `FW` slot opened with `BL_MTD_OPEN_FLAG_BACKUP`.
   - Parses and validates the 512-byte `BL60X_OTA_Ver1.0` (`RAW`) header and slot capacity before erasing or writing.
   - Streams `4 KB` ACK-paced windows in a dedicated FreeRTOS worker task (`ota_worker_task`) so flash operations never stall the BLE stack.
   - Verifies full-payload SHA-256 (`utils_sha256_*`) before calling `hal_boot2_update_ptable()` and `hal_reboot()`. Corrupt or aborted transfers leave the active slot untouched.

---

## GATT Service Layout (`0xFFF0`)

| Characteristic | UUID | Properties | Function |
| :--- | :--- | :--- | :--- |
| Control / Echo | `0xFFF1` | Read, Write, WriteWithoutResp | Read/write test buffer; write `"VER?"` to query firmware version |
| Telemetry / Heartbeat | `0xFFF2` | Read, Notify | Periodic `TICK_<n>` notifications (paused automatically during OTA) & `ECHO:<msg>` |
| OTA Control / Data RX | `0xFFF3` | Write, WriteWithoutResp | `0x01` Start (`total_len`), `0x02` Data (`offset` + chunk), `0x04` Abort |
| OTA Status TX | `0xFFF4` | Read, Notify | `ERASING:...`, `READY:<chunk>:<slot>:<addr>:<cap>`, `ACK:<offset>`, `OK:VERIFIED_REBOOTING`, `ERR:...` |

---

## Build, Bootstrap Flash, and Wireless BLE OTA

### 1. Build Native Firmware (WSL / Linux `bl_iot_sdk`)

Copy or link [`native/bl602_ble_ota`](../native/bl602_ble_ota) into `bl_iot_sdk/customer_app/` and build:

```bash
cd /home/ishant/bl_iot_sdk/customer_app/bl602_ble_ota
make -j4 FW_VER=1.0.0-ble-ota
```

### 2. One-Time Wired Bootstrap Flash

Check which partition slot is active in Boot2 (`0x010000` for Slot 0, or `0x110000` for Slot 1 on the 2 MiB partition table) and flash `whole_img.bin` (`40 MHz` XTAL, `c84016` flash):

```powershell
python -m bflb_iot_tool --chipname bl602 --xtal 40M --build --firmware build_out/bl602_ble_test.bin --outdir ble_pkg
python -m bflb_iot_tool --chipname bl602 --interface uart --port COM8 --baudrate 2000000 --xtal 40M --single --addr 0x110000 --firmware ble_pkg/whole_img.bin
```

> **DTR/BOOT Wiring Note:** If using a USB-to-TTL adapter with `DTR` wired directly to `BOOT` (`GPIO8`), closing the serial port leaves `DTR` HIGH (`3.3V`), which causes `hal_reboot()` to enter BootROM download mode on reset. Open the serial port with `DTR` pulled low or disconnect the `DTR→BOOT` wire (e.g., on battery power) for normal automatic reboot after OTA.

### 3. Wireless BLE OTA & Verification (`bleak`)

Requires `pip install bleak` on Windows/Linux/macOS:

```powershell
# Verify BLE GATT advertising, read, write-echo, and notifications
python tools/verify_ble.py

# Test SHA-256 corrupt-package rejection (flips 1 byte -> expects ERR:SHA256_MISMATCH)
python tools/ota_ble.py --file path/to/FW_OTA.bin.ota --corrupt-test

# Perform wireless BLE OTA upgrade
python tools/ota_ble.py --file path/to/FW_OTA.bin.ota
```

---

## Hardware Verification Summary (Ai-WB2-M1-I)

1. **Corrupt Package Rejection:** `1.0.0-ble-ota` received a 1-byte-corrupted `360,320`-byte image at `10.4 KB/s`, rejected it with `ERR:SHA256_MISMATCH`, and preserved Slot 1 (`1.0.0-ble-ota`).
2. **Slot 1 → Slot 0 Upgrade:** Flashed `2.0.0-ble-ota` (`360,320` B @ `9.7 KB/s`) over BLE, verified SHA-256 (`OK:VERIFIED_REBOOTING`), flipped Boot2 `activeIndex` (`1 → 0`, `age = 4`), and verified `2.0.0-ble-ota` over UART (`115200` baud) and `verify_ble.py`.
3. **Slot 0 → Slot 1 Upgrade:** Flashed `3.0.0-ble-ota` (`360,320` B @ `11.2 KB/s`) over BLE, verified SHA-256, flipped Boot2 `activeIndex` (`0 → 1`, `age = 5`), and verified `3.0.0-ble-ota` via `ble_info` and `verify_ble.py`.
