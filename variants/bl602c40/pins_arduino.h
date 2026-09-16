#ifndef Pins_Arduino_h
#define Pins_Arduino_h

#include <stdint.h>

#define NUM_DIGITAL_PINS        (32)
#define NUM_ANALOG_INPUTS       (6)

/* Default On-Board LEDs / Buttons (Ai-WB2-M1-I) */
#define LED_BUILTIN             (1)

/* UART0 Pins (Console) */
#define PIN_SERIAL_TX           (16)
#define PIN_SERIAL_RX           (7)

/* UART1 Pins */
#define PIN_SERIAL1_TX          (11)
#define PIN_SERIAL1_RX          (17)

/* Default I2C Pins */
#define PIN_WIRE_SDA            (4)
#define PIN_WIRE_SCL            (3)
#define SDA                     PIN_WIRE_SDA
#define SCL                     PIN_WIRE_SCL

/* Default SPI Pins */
#define PIN_SPI_MOSI            (1)
#define PIN_SPI_MISO            (2)
#define PIN_SPI_SCK             (3)
#define PIN_SPI_SS              (4)
#define MOSI                    PIN_SPI_MOSI
#define MISO                    PIN_SPI_MISO
#define SCK                     PIN_SPI_SCK
#define SS                      PIN_SPI_SS

/* Analog pins */
#define A0                      (22)
#define A1                      (23)
#define A2                      (24)
#define A3                      (25)
#define A4                      (26)
#define A5                      (27)

/* Interrupt mapping */
#define digitalPinToInterrupt(p) ((p) < NUM_DIGITAL_PINS ? (p) : -1)

#ifdef __cplusplus
extern "C" {
#endif

extern const uint8_t digital_pin_to_gpio[NUM_DIGITAL_PINS];
extern const uint8_t analog_pin_to_gpio[NUM_ANALOG_INPUTS];

#ifdef __cplusplus
}
#endif

#endif /* Pins_Arduino_h */
