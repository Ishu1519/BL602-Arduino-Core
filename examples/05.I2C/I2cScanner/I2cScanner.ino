/*
  I2cScanner - bus scan demo for the Ai-WB2-M1-I Arduino core.

  Probes addresses 1..126 on the I2C bus.
  Ai-WB2-M1-I default pins:
    SDA = GPIO4, SCL = GPIO3 (see pins_arduino.h)
*/

#include "Arduino.h"
#include <Wire.h>

void setup() {
  Serial.begin(115200);
  Wire.begin();
  delay(500);
  Serial.println("I2C Scanner: probing bus on SDA=GPIO4, SCL=GPIO3...");
}

void loop() {
  byte error, address;
  int nDevices = 0;

  Serial.println("Scanning...");

  for (address = 1; address < 127; address++) {
    Wire.beginTransmission(address);
    error = Wire.endTransmission();

    if (error == 0) {
      Serial.printf("I2C device found at address 0x%02X\n", address);
      nDevices++;
    } else if (error == 4) {
      Serial.printf("Unknown error at address 0x%02X\n", address);
    }
  }

  if (nDevices == 0) {
    Serial.println("No I2C devices found\n");
  } else {
    Serial.printf("Done, found %d device(s)\n\n", nDevices);
  }

  delay(5000);
}
