/*
 * Companion ESP32 / ESP32-S3 / ESP8266 Arduino sketch for BL602 BL-NOW interop.
 * Compatible with ESP8266, ESP32 Arduino Core 2.x (IDF 4.x), and Core 3.x (IDF 5.x).
 */

#ifdef ESP8266
  #include <ESP8266WiFi.h>
  #include <espnow.h>
#else
  #include <WiFi.h>
  #include <esp_now.h>
  #include <esp_wifi.h>
#endif

static uint8_t bcastMac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static uint32_t seq = 0;

#ifdef ESP8266
void onDataRecv(uint8_t *mac, uint8_t *data, uint8_t len) {
#elif defined(ESP_IDF_VERSION) && (ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0))
void onDataRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  const uint8_t *mac = info->src_addr;
#else
void onDataRecv(const uint8_t *mac, const uint8_t *data, int len) {
#endif
  char buf[251];
  int n = (len < 250) ? len : 250;
  memcpy(buf, data, n);
  buf[n] = '\0';
  Serial.printf("[ESP-NOW RX] from=%02X:%02X:%02X:%02X:%02X:%02X len=%d data='%s'\r\n",
                mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], len, buf);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();

#ifdef ESP8266
  wifi_set_channel(1);
  if (esp_now_init() != 0) {
    Serial.println("ESP-NOW init failed");
    return;
  }
  esp_now_set_self_role(ESP_NOW_ROLE_COMBO);
  esp_now_register_recv_cb(onDataRecv);
  esp_now_add_peer(bcastMac, ESP_NOW_ROLE_COMBO, 1, NULL, 0);
#else
  esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed");
    return;
  }
  esp_now_register_recv_cb(onDataRecv);
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, bcastMac, 6);
  peer.channel = 1;
  peer.encrypt = false;
  esp_now_add_peer(&peer);
#endif

  Serial.print("Local MAC: ");
  Serial.println(WiFi.macAddress());
}

void loop() {
  char msg[48];
  snprintf(msg, sizeof(msg), "ESP_HELLO_%lu", (unsigned long)(++seq));
  esp_now_send(bcastMac, (uint8_t *)msg, strlen(msg));
  Serial.printf("[ESP-NOW TX] %s\r\n", msg);
  delay(1000);
}
