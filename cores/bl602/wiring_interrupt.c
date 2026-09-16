/*
 * wiring_interrupt.c - attachInterrupt / detachInterrupt for BL602.
 *
 * BL602 uses a shared GPIO interrupt vector handled by HOSAL GPIO.
 * CHANGE mode is emulated by flipping the pulse polarity inside the ISR.
 *
 * SPDX-License-Identifier: MIT
 */
#include "Arduino.h"
#include <string.h>
#include <hosal_gpio.h>
#include <bl_gpio.h>
#include <bl602_glb.h>

typedef struct {
    voidFuncPtr fn;
    uint8_t gpio;
    uint8_t mode;
} irq_entry_t;

static irq_entry_t irq_entries[NUM_DIGITAL_PINS];

static void arduino_isr_dispatch(void *arg)
{
    irq_entry_t *e = (irq_entry_t *)arg;

    if (e->mode == CHANGE) {
        uint8_t lvl = bl_gpio_input_get_value(e->gpio);
        bl_set_gpio_intmod(e->gpio, GLB_GPIO_INT_CONTROL_ASYNC,
                           lvl ? GLB_GPIO_INT_TRIG_NEG_PULSE
                               : GLB_GPIO_INT_TRIG_POS_PULSE);
    }
    if (e->fn) {
        e->fn();
    }
}

void attachInterrupt(uint8_t pin, voidFuncPtr userFunc, int mode)
{
    hosal_gpio_dev_t g;
    hosal_gpio_irq_trigger_t trig;

    if (pin >= NUM_DIGITAL_PINS || userFunc == NULL) {
        return;
    }

    switch (mode) {
    case RISING:
        trig = HOSAL_IRQ_TRIG_POS_PULSE;
        break;
    case FALLING:
        trig = HOSAL_IRQ_TRIG_NEG_PULSE;
        break;
    case LOW:
        trig = HOSAL_IRQ_TRIG_NEG_LEVEL;
        break;
    case HIGH:
        trig = HOSAL_IRQ_TRIG_POS_LEVEL;
        break;
    case CHANGE:
        trig = HOSAL_IRQ_TRIG_POS_PULSE;
        break;
    default:
        return;
    }

    pinMode(pin, INPUT);
    irq_entries[pin].fn = userFunc;
    irq_entries[pin].gpio = digital_pin_to_gpio[pin];
    irq_entries[pin].mode = (uint8_t)mode;

    memset(&g, 0, sizeof(g));
    g.port = irq_entries[pin].gpio;
    hosal_gpio_irq_set(&g, trig, arduino_isr_dispatch, &irq_entries[pin]);
}

void detachInterrupt(uint8_t pin)
{
    hosal_gpio_dev_t g;

    if (pin >= NUM_DIGITAL_PINS) {
        return;
    }
    irq_entries[pin].fn = NULL;

    memset(&g, 0, sizeof(g));
    g.port = digital_pin_to_gpio[pin];
    hosal_gpio_irq_mask(&g, 1);
}
