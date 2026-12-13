#ifndef __BLE_OTA_H__
#define __BLE_OTA_H__

#include <stdint.h>
#include <stdbool.h>
#include "conn.h"
#include "gatt.h"

#define BLE_OTA_CMD_START   0x01
#define BLE_OTA_CMD_DATA    0x02
#define BLE_OTA_CMD_ABORT   0x04

void ble_ota_init(const struct bt_gatt_attr *status_attr);
void ble_ota_set_notify_enabled(bool enabled);
void ble_ota_on_disconnect(void);
bool ble_ota_is_active(void);
void ble_ota_get_status_str(char *out, uint16_t max_len);
ssize_t ble_ota_on_rx(struct bt_conn *conn, const void *buf, u16_t len);

#endif
