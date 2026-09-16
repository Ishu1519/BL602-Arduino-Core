/*
 * wiring_tone.c - tone() / noTone() implementation for BL602.
 *
 * Drives square waves using a dedicated FreeRTOS task with hardware delayMicroseconds.
 *
 * SPDX-License-Identifier: MIT
 */
#include "Arduino.h"
#include <FreeRTOS.h>
#include <task.h>

#define TONE_TASK_PRIORITY 10

static TaskHandle_t tone_task = NULL;
static volatile uint8_t  tone_pin = 0xFF;
static volatile uint32_t tone_half_us = 0;
static volatile uint32_t tone_cycles_left = 0;

static void tone_task_fn(void *arg)
{
    (void)arg;
    for (;;) {
        uint32_t h = tone_half_us;
        uint8_t p = tone_pin;

        if (h == 0 || p >= NUM_DIGITAL_PINS) {
            vTaskDelay(pdMS_TO_TICKS(1));
            continue;
        }

        digitalWrite(p, HIGH);
        delayMicroseconds((unsigned int)h);
        digitalWrite(p, LOW);
        delayMicroseconds((unsigned int)h);

        if (tone_cycles_left && --tone_cycles_left == 0) {
            noTone(p);
        }
    }
}

void tone(uint8_t pin, unsigned int frequency, unsigned long duration)
{
    if (frequency == 0 || pin >= NUM_DIGITAL_PINS) {
        return;
    }
    pinMode(pin, OUTPUT);

    tone_pin = pin;
    tone_half_us = 500000UL / frequency;
    tone_cycles_left = (duration > 0) ? (duration * frequency) / 1000 : 0;

    if (!tone_task) {
        xTaskCreate(tone_task_fn, "tone_task", 1024, NULL, TONE_TASK_PRIORITY, &tone_task);
    }
}

void noTone(uint8_t pin)
{
    if (tone_pin == pin) {
        tone_cycles_left = 0;
        tone_half_us = 0;
        tone_pin = 0xFF;
        digitalWrite(pin, LOW);
    }
}
