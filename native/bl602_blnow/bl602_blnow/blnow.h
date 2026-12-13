#ifndef __BLNOW_H__
#define __BLNOW_H__

#include <stdint.h>
#include <stdbool.h>

#define BLNOW_MAX_PAYLOAD 250

typedef void (*blnow_rx_cb_t)(const uint8_t src_mac[6], int8_t rssi, const uint8_t *data, uint8_t len);

int blnow_init(uint8_t channel, blnow_rx_cb_t cb);
int blnow_set_channel(uint8_t channel);
uint8_t blnow_get_channel(void);
void blnow_get_mac(uint8_t mac[6]);
int blnow_send(const uint8_t dst_mac[6], const uint8_t *data, uint8_t len);
void blnow_get_stats(uint32_t *tx_cnt, uint32_t *rx_cnt);

#endif
