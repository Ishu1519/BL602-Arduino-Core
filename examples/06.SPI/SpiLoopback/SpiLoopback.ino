/*
  SpiLoopback - SPI demo for the Ai-WB2-M1-I Arduino core.

  Jumper MOSI (GPIO1) to MISO (GPIO2), run, and every byte sent should come
  back identical (loopback).
  Default pins on Ai-WB2-M1-I:
    SCK = GPIO3, MOSI = GPIO1, MISO = GPIO2, SS = GPIO4 (see pins_arduino.h)
*/

#include "Arduino.h"
#include <SPI.h>

void setup() {
  Serial.begin(115200);
  SPI.begin();            /* SCK=3, MOSI=1, MISO=2, SS=4 */
  delay(500);
  Serial.println("SpiLoopback: jumper MOSI(1) to MISO(2)...");
}

void loop() {
  byte tx = 0x55, rx;

  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  rx = SPI.transfer(tx);
  SPI.endTransaction();

  Serial.print("tx=0x");
  Serial.print(tx, HEX);
  Serial.print("  rx=0x");
  Serial.print(rx, HEX);
  Serial.println(rx == tx ? "  OK (loopback)" : "  MISMATCH");
  delay(500);
}
