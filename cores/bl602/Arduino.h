#ifndef Arduino_h
#define Arduino_h

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

#include "binary.h"
#include "pgmspace.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Standard Arduino Constants */
#define HIGH 0x1
#define LOW  0x0

#define INPUT        0x0
#define OUTPUT       0x1
#define INPUT_PULLUP 0x2
#define INPUT_PULLDOWN 0x3

#define PI 3.1415926535897932384626433832795
#define HALF_PI 1.5707963267948966192313216916398
#define TWO_PI 6.283185307179586476925286766559
#define DEG_TO_RAD 0.017453292519943295769236907684886
#define RAD_TO_DEG 57.295779513082320876798154814105
#define EULER 2.718281828459045235360287471352

#define SERIAL  0x0
#define DISPLAY 0x1

#define LSBFIRST 0
#define MSBFIRST 1

#define CHANGE 2
#define FALLING 3
#define RISING 4

#ifndef min
#define min(a,b) ((a)<(b)?(a):(b))
#endif
#ifndef max
#define max(a,b) ((a)>(b)?(a):(b))
#endif
#ifndef abs
#define abs(x) ((x)>0?(x):-(x))
#endif
#ifndef constrain
#define constrain(amt,low,high) ((amt)<(low)?(low):((amt)>(high)?(high):(amt)))
#endif
#define round(x)     ((x)>=0?(long)((x)+0.5):(long)((x)-0.5))
#define radians(deg) ((deg)*DEG_TO_RAD)
#define degrees(rad) ((rad)*RAD_TO_DEG)
#define sq(x)        ((x)*(x))

#define lowByte(w) ((uint8_t) ((w) & 0xff))
#define highByte(w) ((uint8_t) ((w) >> 8))

#define bitRead(value, bit) (((value) >> (bit)) & 0x01)
#define bitSet(value, bit) ((value) |= (1UL << (bit)))
#define bitClear(value, bit) ((value) &= ~(1UL << (bit)))
#define bitToggle(value, bit) ((value) ^= (1UL << (bit)))
#define bitWrite(value, bit, bitvalue) ((bitvalue) ? bitSet(value, bit) : bitClear(value, bit))
#define bit(b) (1UL << (b))

typedef uint8_t byte;
typedef bool boolean;
typedef uint16_t word;
typedef void (*voidFuncPtr)(void);

#ifdef __cplusplus
}
#endif

#include "pins_arduino.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Digital I/O Functions */
void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t val);
int digitalRead(uint8_t pin);

/* Time Functions */
unsigned long millis(void);
unsigned long micros(void);
void delay(unsigned long ms);
void delayMicroseconds(unsigned int us);
void yield(void);

/* Analog I/O Functions */
int analogRead(uint8_t pin);
void analogWrite(uint8_t pin, int value);
int analogReadMilliVolts(uint8_t pin);
void analogReadResolution(uint8_t bits);
void analogWriteFrequency(uint32_t freq);

/* External Interrupts */
void attachInterrupt(uint8_t pin, voidFuncPtr userFunc, int mode);
void detachInterrupt(uint8_t pin);

/* System Utilities (esp_utils.c / wiring_wdg.c) */
uint32_t esp_get_free_heap_size(void);
uint32_t getCpuFrequencyMhz(void);
uint32_t esp_get_chip_id(void);
void esp_restart(void);
void noInterrupts(void);
void interrupts(void);

/* Hardware Watchdog (wiring_wdg.c) */
void watchdogEnable(uint32_t timeout_ms);
void watchdogFeed(void);

/* Hardware Timer (wiring_timer.c) */
void timer_begin(uint32_t period_us, void (*cb)(void));
void timer_set_period(uint32_t period_us);
void timer_start(void);
void timer_stop(void);

/* RTC (wiring_rtc.c) */
void rtc_set_time(uint32_t sec);
uint32_t rtc_get_time(void);

/* Tone & Pulse (wiring_tone.c / wiring_pulse.c) */
void tone(uint8_t pin, unsigned int frequency, unsigned long duration);
void noTone(uint8_t pin);
unsigned long pulseIn(uint8_t pin, uint8_t state, unsigned long timeout);

/* Setup and Loop prototypes */
void setup(void);
void loop(void);

#ifdef __cplusplus
} // extern "C"

/* C++ helpers and overloads */
inline void tone(uint8_t pin, unsigned int frequency) { tone(pin, frequency, 0); }
inline unsigned long pulseIn(uint8_t pin, uint8_t state) { return pulseIn(pin, state, 1000000UL); }
#define pulseInLong pulseIn

long map(long x, long in_min, long in_max, long out_min, long out_max);
void randomSeed(unsigned long seed);
long random(long howbig);
long random(long howsmall, long howbig);

#include "HardwareSerial.h"
#endif

#endif // Arduino_h
