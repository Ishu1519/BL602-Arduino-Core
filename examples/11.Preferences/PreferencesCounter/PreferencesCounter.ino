/*
  PreferencesCounter - ESP32-style key-value storage.
*/
#include <Arduino.h>
#include <Preferences.h>

Preferences prefs;

void setup() {
  Serial.begin(115200);
  delay(300);

  prefs.begin("counter", false);
  int32_t n = prefs.getInt("boot", 0) + 1;
  prefs.putInt("boot", n);
  prefs.putString("chip", "M1-I");
  Serial.printf("Boot #%d, chip=%s, free=%u\n",
                (int)n,
                prefs.getString("chip", "none").c_str(),
                (unsigned)prefs.freeEntries());
  prefs.end();
}

void loop() {
  delay(1000);
}
