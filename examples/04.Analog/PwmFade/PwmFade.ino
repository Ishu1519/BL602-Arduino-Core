/*
  PwmFade - PWM demo (analogWrite) for the Ai-WB2-M1-I Arduino core.

  Fades the onboard LED (LED_BUILTIN = GPIO1, PWM CH1) up and down.
  BL602 has 5 PWM channels (CH0..CH4) mapped dynamically or via GPIO % 5.
*/

#include "Arduino.h"

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("PwmFade: fading LED_BUILTIN (GPIO1)...");
}

void loop() {
  for (int v = 0; v <= 255; v++) {
    analogWrite(LED_BUILTIN, v);
    delay(4);
  }
  for (int v = 255; v >= 0; v--) {
    analogWrite(LED_BUILTIN, v);
    delay(4);
  }
}
