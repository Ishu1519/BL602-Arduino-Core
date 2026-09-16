/*
  BlePeripheral - advertise the Ai-WB2-M1-I as a BLE 5.0 GATT peripheral.
*/
#include <Arduino.h>
#include <BLE.h>

void onWrite(const uint8_t *data, uint16_t len);

static uint32_t counter = 0;

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("BLE peripheral demo (Ai-WB2-M1-I)");

  BLE.writeReceived(onWrite);

  if (!BLE.begin("Ai-WB2-M1-I")) {
    Serial.println("BLE begin() failed");
    while (1) { delay(1000); }
  }
  Serial.println("Advertising as Ai-WB2-M1-I ...");
}

void loop() {
  if (BLE.connected()) {
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "tick %lu", (unsigned long)(counter++));
    int ret = BLE.send((const uint8_t *)buf, (uint16_t)n);
    if (ret < 0) {
      Serial.println("send() failed (not connected?)");
    }
  }
  delay(1000);
}

void onWrite(const uint8_t *data, uint16_t len) {
  Serial.print("RX[");
  Serial.print(len);
  Serial.print("]: ");
  for (uint16_t i = 0; i < len; i++) {
    Serial.print((char)data[i]);
  }
  Serial.println();

  BLE.send(data, len);
}
