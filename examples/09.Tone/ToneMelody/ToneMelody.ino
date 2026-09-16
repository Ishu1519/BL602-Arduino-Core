/*
  ToneMelody - tone()/noTone() demo for the Ai-WB2-M1-I Arduino core.

  Plays a melody on a piezo buzzer connected to GPIO4.
*/

#include "Arduino.h"

#define BUZZER_PIN 4

void setup() {
  Serial.begin(115200);
  pinMode(BUZZER_PIN, OUTPUT);
  delay(500);
  Serial.println("ToneMelody: buzzer on GPIO4...");
}

void loop() {
  tone(BUZZER_PIN, 262, 250);  delay(300);   /* C4 */
  tone(BUZZER_PIN, 330, 250);  delay(300);   /* E4 */
  tone(BUZZER_PIN, 392, 250);  delay(300);   /* G4 */
  tone(BUZZER_PIN, 523, 500);  delay(600);   /* C5 */
  noTone(BUZZER_PIN);
  delay(1000);
}
