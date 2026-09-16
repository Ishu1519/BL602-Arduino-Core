/*
 * wiring_digital.c - Arduino digital I/O for BL602.
 *
 * Implements pinMode, digitalWrite, and digitalRead using bl_gpio and GLB.
 * Enables input buffer on outputs to support output state readback.
 *
 * SPDX-License-Identifier: MIT
 */
#include "Arduino.h"
#include <bl_gpio.h>
#include <bl602_glb.h>

static uint8_t pin_modes[NUM_DIGITAL_PINS];

void pinMode(uint8_t pin, uint8_t mode)
{
    if (pin >= NUM_DIGITAL_PINS) {
        return;
    }
    uint8_t gpio = digital_pin_to_gpio[pin];

    switch (mode) {
    case OUTPUT:
        bl_gpio_enable_output(gpio, 0, 0);
        GLB_GPIO_INPUT_Enable((GLB_GPIO_Type)gpio);
        break;
    case INPUT_PULLUP:
        bl_gpio_enable_input(gpio, 1, 0);
        break;
    case INPUT_PULLDOWN:
        bl_gpio_enable_input(gpio, 0, 1);
        break;
    case INPUT:
    default:
        bl_gpio_enable_input(gpio, 0, 0);
        break;
    }
    pin_modes[pin] = mode;
}

void digitalWrite(uint8_t pin, uint8_t val)
{
    if (pin >= NUM_DIGITAL_PINS) {
        return;
    }
    uint8_t gpio = digital_pin_to_gpio[pin];

    if (pin_modes[pin] != OUTPUT) {
        bl_gpio_enable_output(gpio, 0, 0);
        GLB_GPIO_INPUT_Enable((GLB_GPIO_Type)gpio);
        pin_modes[pin] = OUTPUT;
    }
    bl_gpio_output_set(gpio, val ? 1 : 0);
}

int digitalRead(uint8_t pin)
{
    if (pin >= NUM_DIGITAL_PINS) {
        return LOW;
    }
    uint8_t gpio = digital_pin_to_gpio[pin];

    if (pin_modes[pin] != INPUT && pin_modes[pin] != INPUT_PULLUP &&
        pin_modes[pin] != INPUT_PULLDOWN && pin_modes[pin] != OUTPUT) {
        bl_gpio_enable_input(gpio, 0, 0);
        pin_modes[pin] = INPUT;
    }
    return bl_gpio_input_get_value(gpio) ? HIGH : LOW;
}
