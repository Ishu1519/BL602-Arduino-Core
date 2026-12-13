# BL-NOW: Router-Free Real-Time 802.11 Messaging (ESP-NOW Compatible)

**BL-NOW** ([`native/bl602_ble_ota`](../native/bl602_ble_ota) sibling project [`native/bl602_blnow`](../native/bl602_blnow)) implements connectionless, sub-millisecond 802.11 peer-to-peer messaging on the BL602 using `wifi_mgmr_raw_80211_send()` and `wifi_mgmr_sniffer_register_phy()`, locked to **802.11b 1 Mbps DSSS** (`0x0600`) for long range without any Wi-Fi router, AP association, or TCP/IP overhead.

Because it formats frames as standard **unencrypted ESP-NOW v1.0 802.11 Vendor-Specific Action frames** (`0xD0` Action, Category `0x7F`, Espressif OUI `18:FE:34`, Type `0x04`), it interoperates out-of-the-box across:
- **BL602 ↔ ESP32 / ESP32-S3** (verified live over the air)
- **BL602 ↔ ESP8266**
- **BL602 ↔ BL602**

---

## Live Two-Board Verification (`BL602` + `ESP32-S3`)

Tested on **Channel 1** (`115200` baud) between:
- **BL602C40 (Ai-WB2-M1-I):** `COM8`, MAC `A8:17:10:D8:CF:3B`
- **ESP32-S3 (QFN56):** `COM10`, MAC `34:CD:B0:33:7B:9C` running [`espnow_bl602_peer.ino`](../native/bl602_blnow/espnow_peer/espnow_bl602_peer.ino)

Observed bidirectional results:
- **ESP32-S3 → BL602 (Broadcast RX):**
  ```text
  [BLNOW_RX] from=34:CD:B0:33:7B:9C rssi=-46dBm len=15 data='ESP32S3_HELLO_2'
  ```
- **BL602 → ESP32-S3 (Unicast & Broadcast TX/RX):**
  - `blnow_sendto 34:cd:b0:33:7b:9c BL602_UNICAST_OK` → `[ESP32S3_RX] from=A8:17:10:D8:CF:3B len=16 data='BL602_UNICAST_OK'`
  - `blnow_send BL602_BCAST_OK` → `[ESP32S3_RX] from=A8:17:10:D8:CF:3B len=14 data='BL602_BCAST_OK'`

---

## Build & Run

1. Build [`native/bl602_blnow`](../native/bl602_blnow) in `bl_iot_sdk/customer_app/bl602_blnow`:
   ```bash
   cd /home/ishant/bl_iot_sdk/customer_app/bl602_blnow
   make -j4
   ```
2. Package (`40 MHz` XTAL, `c84016` flash) and flash to your active Boot2 slot (`0x010000` or `0x110000`):
   ```powershell
   python -m bflb_iot_tool --chipname bl602 --xtal 40M --build --firmware build_out/bl602_blnow.bin --outdir blnow_pkg
   python -m bflb_iot_tool --chipname bl602 --interface uart --port COM8 --baudrate 2000000 --xtal 40M --single --addr 0x110000 --firmware blnow_pkg/whole_img.bin
   ```
3. Flash [`espnow_bl602_peer.ino`](../native/bl602_blnow/espnow_peer/espnow_bl602_peer.ino) onto any ESP32, ESP32-S3, or ESP8266 (keep `encrypt = false` and standard 802.11b/g/n without Espressif proprietary `WIFI_PROTOCOL_LR`).
4. Use serial CLI commands on BL602 (`115200` baud):
   - `blnow_info` — print MAC, channel, PHY rate, and TX/RX counters
   - `blnow_chan <1-14>` — set channel
   - `blnow_send <msg>` — broadcast ESP-NOW/BL-NOW frame
   - `blnow_sendto <mac> <msg>` — unicast ESP-NOW/BL-NOW frame
   - `blnow_ping [count]` — burst ping test
