/*
  StringAndMath - Arduino compatibility layer demo.
*/
#include <Arduino.h>

void setup() {
  Serial.begin(115200);
  delay(300);

  String name = "Ai-WB2-M1-I";
  String msg = String("Hello ") + name + " #" + String(42);
  msg.toUpperCase();
  Serial.println(msg);
  Serial.println(msg.indexOf("M1-I"));
  Serial.println(msg.substring(6));

  Serial.println(F("F() flash string macro works properly."));
  Serial.println(map(128, 0, 255, 0, 100));  // 50
  Serial.println(constrain(300, 0, 255));    // 255

  randomSeed(analogRead(A0));
  Serial.println(random(0, 100));
}

void loop() {
  delay(1000);
}
