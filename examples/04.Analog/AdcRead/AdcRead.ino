/*
  AdcRead - SAR ADC demo for the Ai-WB2-M1-I Arduino core.

  Reads analog input on A0 (GPIO4) every 500 ms and prints raw ADC (0..4095)
  and converted millivolts.
  Ai-WB2-M1-I ADC-capable pins:
    A0 = GPIO4, A1 = GPIO12, A2 = GPIO14, A3 = GPIO11, A4 = GPIO3
*/

#include "Arduino.h"

#define ADC_PIN A0

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("AdcRead: reading A0 (GPIO4)...");
}

void loop() {
  int raw = analogRead(ADC_PIN);
  uint32_t mv = analogReadMilliVolts(ADC_PIN);

  Serial.printf("A0 raw: %4d  voltage: %4lu mV\n", raw, (unsigned long)mv);
  delay(500);
}
