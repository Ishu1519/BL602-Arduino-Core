/*
 * wiring_pulse.c - pulseIn() implementation for BL602.
 *
 * Measures high/low pulse width in microseconds using bl_timer hardware clock.
 *
 * SPDX-License-Identifier: MIT
 */
#include "Arduino.h"
#include <bl_gpio.h>

unsigned long pulseIn(uint8_t pin, uint8_t state, unsigned long timeout)
{
    if (pin >= NUM_DIGITAL_PINS) {
        return 0;
    }
    uint8_t gpio = digital_pin_to_gpio[pin];

    unsigned long start = micros();
    while (bl_gpio_input_get_value(gpio) == state) {
        if ((unsigned long)(micros() - start) > timeout) {
            return 0;
        }
    }

    while (bl_gpio_input_get_value(gpio) != state) {
        if ((unsigned long)(micros() - start) > timeout) {
            return 0;
        }
    }

    unsigned long t0 = micros();
    while (bl_gpio_input_get_value(gpio) == state) {
        if ((unsigned long)(micros() - t0) > timeout) {
            return 0;
        }
    }
    return (unsigned long)(micros() - t0);
}
