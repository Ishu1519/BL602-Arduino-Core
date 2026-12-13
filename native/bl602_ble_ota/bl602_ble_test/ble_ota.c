#include <FreeRTOS.h>
#include <task.h>
#include <semphr.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include <hal_boot2.h>
#include <hal_sys.h>
#include <hal_uart.h>
#include <bl_mtd.h>
#include <utils_sha256.h>

#include "ble_ota.h"

#define OTA_HEADER_SIZE     512
#define OTA_WINDOW_SIZE     4096
#define OTA_ERASE_BLK_SIZE  (64 * 1024)

#define EVT_BIT_START   (1UL << 0)
#define EVT_BIT_WINDOW  (1UL << 1)
#define EVT_BIT_ABORT   (1UL << 2)

typedef struct __attribute__((packed)) {
    uint8_t header[16];
    uint8_t type[4];
    uint32_t len;
    uint8_t pad0[8];
    uint8_t ver_hardware[16];
    uint8_t ver_software[16];
    uint8_t sha256[32];
} ota_hdr_fields_t;

typedef enum {
    OTA_IDLE = 0,
    OTA_PREPARE,
    OTA_WAIT_HEADER,
    OTA_RECEIVING,
    OTA_DONE,
    OTA_ERROR
} ota_state_t;

static struct {
    volatile ota_state_t state;
    struct bt_conn *conn;
    const struct bt_gatt_attr *status_attr;
    volatile bool notify_enabled;
    TaskHandle_t task;

    uint32_t total_stream_len;
    uint32_t bin_size;
    uint32_t win_start;
    uint32_t win_target;
    uint32_t win_pos;
    uint8_t win_buf[OTA_WINDOW_SIZE];

    uint8_t expected_sha256[32];
    uint8_t inactive_slot;
    uint32_t inactive_addr;
    uint32_t inactive_cap;
    HALPartition_Entry_Config pt_entry;
    bl_mtd_handle_t mtd;
    iot_sha256_context sha_ctx;
    char status_msg[96];
} g_ota;

static void ota_notify(const char *msg)
{
    snprintf(g_ota.status_msg, sizeof(g_ota.status_msg), "%s", msg);
    printf("[BLE_OTA] %s\r\n", g_ota.status_msg);
    if (g_ota.conn && g_ota.notify_enabled && g_ota.status_attr) {
        bt_gatt_notify(g_ota.conn, g_ota.status_attr, g_ota.status_msg, strlen(g_ota.status_msg));
    }
}

static void ota_cleanup(bool keep_msg)
{
    if (g_ota.mtd) {
        bl_mtd_close(g_ota.mtd);
        g_ota.mtd = NULL;
    }
    utils_sha256_free(&g_ota.sha_ctx);
    if (g_ota.conn) {
        bt_conn_unref(g_ota.conn);
        g_ota.conn = NULL;
    }
    g_ota.state = OTA_IDLE;
    if (!keep_msg) {
        snprintf(g_ota.status_msg, sizeof(g_ota.status_msg), "IDLE");
    }
}

static uint32_t read_le32(const uint8_t *p)
{
    return ((uint32_t)p[0]) |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static void ota_worker_task(void *pvParameters)
{
    uint32_t notified = 0;

    while (1) {
        xTaskNotifyWait(0, 0xFFFFFFFFUL, &notified, portMAX_DELAY);

        if (notified & EVT_BIT_ABORT) {
            ota_notify("ERR:ABORTED");
            ota_cleanup(true);
            continue;
        }

        if (notified & EVT_BIT_START) {
            uint32_t est_payload = (g_ota.total_stream_len > OTA_HEADER_SIZE)
                                       ? (g_ota.total_stream_len - OTA_HEADER_SIZE)
                                       : 0;

            if (est_payload == 0) {
                ota_notify("ERR:BAD_SIZE");
                ota_cleanup(true);
                continue;
            }

            if (hal_boot2_get_active_entries(BOOT2_PARTITION_TYPE_FW, &g_ota.pt_entry) != 0) {
                ota_notify("ERR:PTABLE_READ");
                ota_cleanup(true);
                continue;
            }

            g_ota.inactive_slot = g_ota.pt_entry.activeIndex ^ 1;
            g_ota.inactive_addr = g_ota.pt_entry.Address[g_ota.inactive_slot];
            g_ota.inactive_cap  = g_ota.pt_entry.maxLen[g_ota.inactive_slot];

            if (est_payload > g_ota.inactive_cap) {
                char msg[96];
                snprintf(msg, sizeof(msg), "ERR:TOO_LARGE:%lu>%lu",
                         (unsigned long)est_payload, (unsigned long)g_ota.inactive_cap);
                ota_notify(msg);
                ota_cleanup(true);
                continue;
            }

            if (bl_mtd_open(BL_MTD_PARTITION_NAME_FW_DEFAULT, &g_ota.mtd, BL_MTD_OPEN_FLAG_BACKUP) != 0) {
                ota_notify("ERR:MTD_OPEN");
                ota_cleanup(true);
                continue;
            }

            /* Boost BLE connection speed for faster, lower-energy OTA transfer */
            if (g_ota.conn) {
                struct bt_le_conn_param fast_param = {
                    .interval_min = 12,  /* 15 ms */
                    .interval_max = 24,  /* 30 ms */
                    .latency = 0,
                    .timeout = 600,      /* 6 s */
                };
                bt_conn_le_param_update(g_ota.conn, &fast_param);
            }

            char msg[96];
            snprintf(msg, sizeof(msg), "ERASING:slot%u:0x%06lX:%lu",
                     g_ota.inactive_slot,
                     (unsigned long)g_ota.inactive_addr,
                     (unsigned long)est_payload);
            ota_notify(msg);

            /* Erase only needed 4K-aligned bytes in 64KB steps so BLE stays responsive */
            uint32_t erase_total = (est_payload + 4095UL) & ~4095UL;
            uint32_t erased = 0;
            while (erased < erase_total) {
                if (g_ota.state == OTA_ERROR || !g_ota.conn) {
                    break;
                }
                uint32_t step = erase_total - erased;
                if (step > OTA_ERASE_BLK_SIZE) {
                    step = OTA_ERASE_BLK_SIZE;
                }
                bl_mtd_erase(g_ota.mtd, erased, step);
                erased += step;
                vTaskDelay(pdMS_TO_TICKS(10));
            }

            if (erased < erase_total) {
                ota_notify("ERR:ERASE_ABORTED");
                ota_cleanup(true);
                continue;
            }

            utils_sha256_init(&g_ota.sha_ctx);
            utils_sha256_starts(&g_ota.sha_ctx);

            g_ota.win_start = 0;
            g_ota.win_pos = 0;
            g_ota.win_target = OTA_HEADER_SIZE;
            g_ota.state = OTA_WAIT_HEADER;

            u16_t mtu = g_ota.conn ? bt_gatt_get_mtu(g_ota.conn) : 23;
            u16_t max_chunk = (mtu > 8) ? (mtu - 8) : 15;
            if (max_chunk > 240) {
                max_chunk = 240;
            }
            snprintf(msg, sizeof(msg), "READY:%u:%u:0x%06lX:%lu",
                     (unsigned int)max_chunk,
                     g_ota.inactive_slot,
                     (unsigned long)g_ota.inactive_addr,
                     (unsigned long)g_ota.inactive_cap);
            ota_notify(msg);
        }

        if (notified & EVT_BIT_WINDOW) {
            if (g_ota.state == OTA_WAIT_HEADER) {
                const ota_hdr_fields_t *hdr = (const ota_hdr_fields_t *)g_ota.win_buf;
                if (memcmp(hdr->header, "BL60X_OTA_Ver1.0", 16) != 0) {
                    ota_notify("ERR:BAD_MAGIC");
                    ota_cleanup(true);
                    continue;
                }
                if (memcmp(hdr->type, "RAW", 3) != 0) {
                    ota_notify("ERR:ONLY_RAW_SUPPORTED");
                    ota_cleanup(true);
                    continue;
                }
                if (hdr->len == 0 || hdr->len > g_ota.inactive_cap ||
                    (OTA_HEADER_SIZE + hdr->len) != g_ota.total_stream_len) {
                    ota_notify("ERR:HEADER_LEN_MISMATCH");
                    ota_cleanup(true);
                    continue;
                }

                g_ota.bin_size = hdr->len;
                memcpy(g_ota.expected_sha256, hdr->sha256, 32);

                uint32_t next_offset = OTA_HEADER_SIZE;
                uint32_t rem = g_ota.bin_size;
                g_ota.win_start = next_offset;
                g_ota.win_pos = 0;
                g_ota.win_target = (rem > OTA_WINDOW_SIZE) ? OTA_WINDOW_SIZE : rem;
                g_ota.state = OTA_RECEIVING;

                char msg[64];
                snprintf(msg, sizeof(msg), "ACK:%lu", (unsigned long)next_offset);
                ota_notify(msg);
            } else if (g_ota.state == OTA_RECEIVING) {
                uint32_t flash_off = g_ota.win_start - OTA_HEADER_SIZE;
                uint32_t write_len = g_ota.win_target;

                utils_sha256_update(&g_ota.sha_ctx, g_ota.win_buf, write_len);
                bl_mtd_write(g_ota.mtd, flash_off, write_len, g_ota.win_buf);

                uint32_t next_offset = g_ota.win_start + write_len;
                uint32_t bytes_written = flash_off + write_len;

                if (bytes_written >= g_ota.bin_size) {
                    uint8_t sha_calc[32];
                    utils_sha256_finish(&g_ota.sha_ctx, sha_calc);

                    if (memcmp(sha_calc, g_ota.expected_sha256, 32) != 0) {
                        ota_notify("ERR:SHA256_MISMATCH");
                        ota_cleanup(true);
                        continue;
                    }

                    g_ota.state = OTA_DONE;
                    ota_notify("OK:VERIFIED_REBOOTING");

                    /* Allow BLE notification packet to flush cleanly before rebooting */
                    vTaskDelay(pdMS_TO_TICKS(600));

                    g_ota.pt_entry.len = g_ota.bin_size;
                    printf("[BLE_OTA] SHA-256 verified! Switching active slot -> Slot %u (0x%06lX, len=%lu)...\r\n",
                           g_ota.inactive_slot,
                           (unsigned long)g_ota.inactive_addr,
                           (unsigned long)g_ota.bin_size);
                    hal_boot2_update_ptable(&g_ota.pt_entry);
                    ota_cleanup(true);
                    vTaskDelay(pdMS_TO_TICKS(100));
                    hal_reboot();
                } else {
                    uint32_t rem = g_ota.bin_size - bytes_written;
                    g_ota.win_start = next_offset;
                    g_ota.win_pos = 0;
                    g_ota.win_target = (rem > OTA_WINDOW_SIZE) ? OTA_WINDOW_SIZE : rem;

                    char msg[64];
                    snprintf(msg, sizeof(msg), "ACK:%lu", (unsigned long)next_offset);
                    ota_notify(msg);
                }
            }
        }
    }
}

void ble_ota_init(const struct bt_gatt_attr *status_attr)
{
    memset(&g_ota, 0, sizeof(g_ota));
    g_ota.status_attr = status_attr;
    g_ota.state = OTA_IDLE;
    snprintf(g_ota.status_msg, sizeof(g_ota.status_msg), "IDLE");
    xTaskCreate(ota_worker_task, "ble_ota", 1024, NULL, 12, &g_ota.task);
}

void ble_ota_set_notify_enabled(bool enabled)
{
    g_ota.notify_enabled = enabled;
    printf("[BLE_OTA] Status notifications %s\r\n", enabled ? "ENABLED" : "DISABLED");
}

void ble_ota_on_disconnect(void)
{
    if (g_ota.state != OTA_IDLE && g_ota.state != OTA_DONE && g_ota.task) {
        g_ota.state = OTA_ERROR;
        xTaskNotify(g_ota.task, EVT_BIT_ABORT, eSetBits);
    }
}

bool ble_ota_is_active(void)
{
    return (g_ota.state != OTA_IDLE);
}

void ble_ota_get_status_str(char *out, uint16_t max_len)
{
    snprintf(out, max_len, "%s", g_ota.status_msg);
}

ssize_t ble_ota_on_rx(struct bt_conn *conn, const void *buf, u16_t len)
{
    const uint8_t *p = (const uint8_t *)buf;
    if (len < 1 || !g_ota.task) {
        return len;
    }

    uint8_t cmd = p[0];

    if (cmd == BLE_OTA_CMD_START) {
        if (len < 5 || g_ota.state != OTA_IDLE) {
            ota_notify("ERR:BUSY_OR_BAD_START");
            return len;
        }
        g_ota.conn = bt_conn_ref(conn);
        g_ota.total_stream_len = read_le32(p + 1);
        g_ota.state = OTA_PREPARE;
        xTaskNotify(g_ota.task, EVT_BIT_START, eSetBits);
    } else if (cmd == BLE_OTA_CMD_ABORT) {
        g_ota.state = OTA_ERROR;
        xTaskNotify(g_ota.task, EVT_BIT_ABORT, eSetBits);
    } else if (cmd == BLE_OTA_CMD_DATA) {
        if (len <= 5 || (g_ota.state != OTA_WAIT_HEADER && g_ota.state != OTA_RECEIVING)) {
            return len;
        }
        uint32_t offset = read_le32(p + 1);
        uint32_t chunk_len = len - 5;
        uint32_t expected = g_ota.win_start + g_ota.win_pos;

        if (offset != expected) {
            char msg[64];
            snprintf(msg, sizeof(msg), "ERR:OFFSET:%lu!=%lu",
                     (unsigned long)offset, (unsigned long)expected);
            ota_notify(msg);
            g_ota.state = OTA_ERROR;
            xTaskNotify(g_ota.task, EVT_BIT_ABORT, eSetBits);
            return len;
        }
        if (g_ota.win_pos + chunk_len > g_ota.win_target) {
            ota_notify("ERR:WINDOW_OVERFLOW");
            g_ota.state = OTA_ERROR;
            xTaskNotify(g_ota.task, EVT_BIT_ABORT, eSetBits);
            return len;
        }

        memcpy(&g_ota.win_buf[g_ota.win_pos], p + 5, chunk_len);
        g_ota.win_pos += chunk_len;

        if (g_ota.win_pos == g_ota.win_target) {
            xTaskNotify(g_ota.task, EVT_BIT_WINDOW, eSetBits);
        }
    }

    return len;
}
