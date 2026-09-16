/*
  ButtonInterrupt - GPIO external interrupt demo for Ai-WB2-M1-I.

  Wire a button between GPIO3 and GND. INPUT_PULLUP enables the internal
  pull-up; every press fires the ISR on the falling edge and increments a counter.
*/

#include "Arduino.h"

#define BUTTON_PIN 3

volatile unsigned long pressCount = 0;

void onButton() {
  pressCount++;
}

void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(BUTTON_PIN), onButton, FALLING);
  delay(500);
  Serial.println("ButtonInterrupt: press the button on GPIO3...");
}

void loop() {
  if (pressCount != 0) {
    Serial.print("presses: ");
    Serial.println(pressCount);
    delay(200);
  }
}
