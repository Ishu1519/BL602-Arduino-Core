/*
  WiFiConnect - connect the Ai-WB2-M1-I to your router as a station.
*/
#include <Arduino.h>
#include <WiFi.h>

const char *SSID = "YOUR_SSID";
const char *PASS = "YOUR_PASSWORD";

void setup() {
  Serial.begin(115200);
  delay(300);

  Serial.print("Connecting to ");
  Serial.println(SSID);

  WiFi.mode(WIFI_STA);
  WiFi.begin(SSID, PASS);

  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("Connected!");
    Serial.print("IP:      "); Serial.println(WiFi.localIP().toString());
    Serial.print("Gateway: "); Serial.println(WiFi.gatewayIP().toString());
    Serial.print("Mask:    "); Serial.println(WiFi.subnetMask().toString());
    Serial.print("MAC:     "); Serial.println(WiFi.macAddress());
    Serial.print("RSSI:    "); Serial.println(WiFi.RSSI());
  } else {
    Serial.println("Connection status: not connected yet (connecting in background).");
  }
}

void loop() {
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("RSSI: "); Serial.println(WiFi.RSSI());
  }
  delay(10000);
}
