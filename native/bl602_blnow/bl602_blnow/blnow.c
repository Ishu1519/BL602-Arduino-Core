#include <FreeRTOS.h>
#include <task.h>
#include <semphr.h>
#include <stdio.h>
#include <string.h>

#include <wifi_mgmr_ext.h>
#include <bl_wifi.h>
#include "blnow.h"

/* Standard ESP-NOW 802.11 Action frame offsets (unencrypted v1.0) */
#define ESPNOW_MAC_HDR_LEN     24
#define ESPNOW_ACTION_HDR_LEN  8   /* Cat(1) + OUI(3) + Random(4) */
#define ESPNOW_VENDOR_HDR_LEN  7   /* ElemID(1) + Len(1) + OUI(3) + Type(1) + Ver(1) */
#define ESPNOW_TOTAL_HDR_LEN   (ESPNOW_MAC_HDR_LEN + ESPNOW_ACTION_HDR_LEN + ESPNOW_VENDOR_HDR_LEN)

static uint8_t g_my_mac[6] = {0};
static uint8_t g_channel = 1;
static uint16_t g_seq = 0;
static volatile uint32_t g_tx_count = 0;
static volatile uint32_t g_rx_count = 0;
static blnow_rx_cb_t g_rx_cb = NULL;
static SemaphoreHandle_t g_tx_mutex = NULL;

/* Persistent TX buffer because wifi_mgmr_raw_80211_send dispatches pointer asynchronously */
static uint8_t g_tx_frame[ESPNOW_TOTAL_HDR_LEN + BLNOW_MAX_PAYLOAD];

static void blnow_sniffer_phy_cb(void *env, uint8_t *pkt, int len, const bl_rx_phy_info_t *phy)
{
    if (!pkt || len < ESPNOW_TOTAL_HDR_LEN) {
        return;
    }

    /* 802.11 Frame Control: Type=0 (Mgmt), Subtype=0xD (Action -> 0xD0) */
    uint8_t fc0 = pkt[0];
    uint8_t type = (fc0 >> 2) & 0x03;
    uint8_t subtype = (fc0 >> 4) & 0x0F;
    if (type != 0 || subtype != 0x0D) {
        return;
    }

    /* Ignore self-transmitted frames */
    const uint8_t *src_mac = pkt + 10;
    if (memcmp(src_mac, g_my_mac, 6) == 0) {
        return;
    }

    /* Check Action Category = 0x7F (Vendor Specific) & Espressif OUI 18:FE:34 */
    if (pkt[24] != 0x7F || pkt[25] != 0x18 || pkt[26] != 0xFE || pkt[27] != 0x34) {
        return;
    }

    /* Check Vendor-Specific IE: 0xDD, len, 18:FE:34, type=0x04 (ESP-NOW), ver */
    if (pkt[32] != 0xDD || pkt[34] != 0x18 || pkt[35] != 0xFE || pkt[36] != 0x34 || pkt[37] != 0x04) {
        return;
    }

    uint8_t ie_len = pkt[33];
    if (ie_len < 5) {
        return;
    }
    uint8_t payload_len = ie_len - 5;
    if (ESPNOW_TOTAL_HDR_LEN + payload_len > len) {
        return;
    }

    g_rx_count++;
    if (g_rx_cb) {
        int8_t rssi = phy ? (int8_t)phy->rssi1 : 0;
        g_rx_cb(src_mac, rssi, pkt + ESPNOW_TOTAL_HDR_LEN, payload_len);
    }
}

int blnow_init(uint8_t channel, blnow_rx_cb_t cb)
{
    if (channel < 1 || channel > 14) {
        channel = 1;
    }
    g_channel = channel;
    g_rx_cb = cb;

    if (!g_tx_mutex) {
        g_tx_mutex = xSemaphoreCreateMutex();
    }

    wifi_mgmr_sta_mac_get(g_my_mac);
    wifi_mgmr_sniffer_enable();
    wifi_mgmr_channel_set(g_channel, 0);

    /* Lock TX rate to 802.11b 1 Mbps DSSS (0x0600) for maximum range */
    wifi_mgmr_rate_config(0x0600);
    wifi_mgmr_sniffer_register_phy(NULL, blnow_sniffer_phy_cb);

    return 0;
}

int blnow_set_channel(uint8_t channel)
{
    if (channel < 1 || channel > 14) {
        return -1;
    }
    g_channel = channel;
    return wifi_mgmr_channel_set(g_channel, 0);
}

uint8_t blnow_get_channel(void)
{
    return g_channel;
}

void blnow_get_mac(uint8_t mac[6])
{
    memcpy(mac, g_my_mac, 6);
}

int blnow_send(const uint8_t dst_mac[6], const uint8_t *data, uint8_t len)
{
    if (!data || len == 0 || len > BLNOW_MAX_PAYLOAD) {
        return -1;
    }
    if (g_tx_mutex) {
        xSemaphoreTake(g_tx_mutex, portMAX_DELAY);
    }

    /* 1. 802.11 Management Action Header (24 bytes) */
    g_tx_frame[0] = 0xD0; /* Frame Control: Action */
    g_tx_frame[1] = 0x00;
    g_tx_frame[2] = 0x00; /* Duration */
    g_tx_frame[3] = 0x00;
    memcpy(&g_tx_frame[4], dst_mac, 6);            /* DA */
    memcpy(&g_tx_frame[10], g_my_mac, 6);          /* SA */
    memset(&g_tx_frame[16], 0xFF, 6);              /* BSSID = broadcast */
    g_tx_frame[22] = (uint8_t)((g_seq << 4) & 0xFF);
    g_tx_frame[23] = (uint8_t)(((g_seq << 4) >> 8) & 0xFF);
    g_seq++;

    /* 2. Vendor Action Header (8 bytes) */
    g_tx_frame[24] = 0x7F; /* Category: Vendor-Specific */
    g_tx_frame[25] = 0x18; /* Espressif OUI */
    g_tx_frame[26] = 0xFE;
    g_tx_frame[27] = 0x34;
    /* 4-byte random/nonce */
    g_tx_frame[28] = (uint8_t)(g_seq & 0xFF);
    g_tx_frame[29] = (uint8_t)((g_seq >> 8) & 0xFF);
    g_tx_frame[30] = 0xA5;
    g_tx_frame[31] = 0x5A;

    /* 3. Vendor-Specific Element (7 bytes + payload) */
    g_tx_frame[32] = 0xDD; /* Element ID */
    g_tx_frame[33] = (uint8_t)(5 + len);
    g_tx_frame[34] = 0x18;
    g_tx_frame[35] = 0xFE;
    g_tx_frame[36] = 0x34;
    g_tx_frame[37] = 0x04; /* Type: ESP-NOW */
    g_tx_frame[38] = 0x01; /* Version: 1.0 */

    memcpy(&g_tx_frame[ESPNOW_TOTAL_HDR_LEN], data, len);

    int total_len = ESPNOW_TOTAL_HDR_LEN + len;
    int ret = wifi_mgmr_raw_80211_send(g_tx_frame, total_len);
    vTaskDelay(pdMS_TO_TICKS(5)); /* Allow wifi_mgmr task to copy/send static buffer */
    if (ret == 0) {
        g_tx_count++;
    }

    if (g_tx_mutex) {
        xSemaphoreGive(g_tx_mutex);
    }
    return ret;
}

void blnow_get_stats(uint32_t *tx_cnt, uint32_t *rx_cnt)
{
    if (tx_cnt) *tx_cnt = g_tx_count;
    if (rx_cnt) *rx_cnt = g_rx_count;
}
