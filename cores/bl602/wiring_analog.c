/*
 * wiring_analog.c - analogWrite (PWM) and analogRead (SAR ADC) for BL602.
 *
 * PWM:
 *   - 5 hardware PWM channels mapped to GPIO % 5.
 *   - Value 0..255 maps to 0..100% duty cycle.
 *   - analogWriteFrequency() configures PWM base frequency (2k..800k Hz).
 *
 * ADC:
 *   - 12-bit SAR ADC using Bouffalo HOSAL ADC driver.
 *   - Supports A0..A5 on Ai-WB2-M1-I or any ADC-capable GPIO.
 *   - Configurable resolution (8..16 bits) via analogReadResolution().
 *   - Raw millivolts reading via analogReadMilliVolts().
 *
 * SPDX-License-Identifier: MIT
 */
#include "Arduino.h"
#include <string.h>
#include <bl_pwm.h>
#include <bl_adc.h>
#include <hosal_adc.h>

/* ---- PWM (analogWrite) ------------------------------------------------ */

#define PWM_FREQ_DEFAULT 5000
#define PWM_FREQ_MIN     2000
#define PWM_FREQ_MAX     800000

static uint32_t pwm_freq = PWM_FREQ_DEFAULT;
static uint8_t pwm_channel_pin[5] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static uint8_t pwm_channel_val[5];

void analogWrite(uint8_t pin, int value)
{
    if (pin >= NUM_DIGITAL_PINS) {
        return;
    }
    uint8_t gpio = digital_pin_to_gpio[pin];
    uint8_t ch = gpio % 5;

    if (value <= 0) {
        if (pwm_channel_pin[ch] == pin) {
            bl_pwm_stop(ch);
            pwm_channel_pin[ch] = 0xFF;
            pwm_channel_val[ch] = 0;
        }
        return;
    }

    if (pwm_channel_pin[ch] != pin && pwm_channel_pin[ch] != 0xFF) {
        bl_pwm_stop(ch);
    }
    if (pwm_channel_pin[ch] != pin) {
        bl_pwm_init(ch, gpio, pwm_freq);
        pwm_channel_pin[ch] = pin;
    }

    float duty = (value >= 255) ? 100.0f : (value * 100.0f) / 255.0f;
    bl_pwm_set_duty(ch, duty);
    bl_pwm_start(ch);
    pwm_channel_val[ch] = (uint8_t)value;
}

void analogWriteFrequency(uint32_t freq)
{
    if (freq < PWM_FREQ_MIN) freq = PWM_FREQ_MIN;
    if (freq > PWM_FREQ_MAX) freq = PWM_FREQ_MAX;
    pwm_freq = freq;

    for (uint8_t ch = 0; ch < 5; ch++) {
        uint8_t pin = pwm_channel_pin[ch];
        if (pin == 0xFF || pin >= NUM_DIGITAL_PINS) continue;

        uint8_t gpio = digital_pin_to_gpio[pin];
        bl_pwm_init(ch, gpio, pwm_freq);
        float duty = (pwm_channel_val[ch] >= 255) ? 100.0f
                    : (pwm_channel_val[ch] * 100.0f) / 255.0f;
        bl_pwm_set_duty(ch, duty);
        bl_pwm_start(ch);
    }
}

/* ---- SAR ADC (analogRead) --------------------------------------------- */

static hosal_adc_dev_t adc_dev;
static uint8_t adc_inited = 0;
static uint8_t adc_chan_added[ADC_CHANNEL_MAX];
static uint8_t adc_bits = 12;

static int pin_to_adc_channel(uint8_t pin, uint8_t *out_gpio)
{
    uint8_t gpio;

    if (pin >= A0 && pin < A0 + NUM_ANALOG_INPUTS) {
        gpio = analog_pin_to_gpio[pin - A0];
    } else if (pin < NUM_DIGITAL_PINS) {
        gpio = digital_pin_to_gpio[pin];
    } else {
        return -1;
    }

    if (out_gpio) *out_gpio = gpio;
    return bl_adc_get_channel_by_gpio(gpio);
}

int analogReadMilliVolts(uint8_t pin)
{
    uint8_t gpio = 0;
    int ch = pin_to_adc_channel(pin, &gpio);
    if (ch < 0) return 0;

    if (!adc_inited) {
        memset(&adc_dev, 0, sizeof(adc_dev));
        adc_dev.port = 0;
        adc_dev.config.mode = HOSAL_ADC_ONE_SHOT;
        adc_dev.config.pin = gpio;
        adc_dev.config.sampling_freq = 340;
        if (hosal_adc_init(&adc_dev) != 0) {
            return 0;
        }
        adc_inited = 1;
    }

    if (ch < ADC_CHANNEL_MAX && !adc_chan_added[ch]) {
        bl_adc_gpio_init(gpio);
        if (hosal_adc_add_channel(&adc_dev, ch) != 0) {
            return 0;
        }
        adc_chan_added[ch] = 1;
    }

    int mv = hosal_adc_value_get(&adc_dev, ch, 1000);
    return (mv < 0) ? 0 : mv;
}

void analogReadResolution(uint8_t bits)
{
    if (bits < 8) bits = 8;
    if (bits > 16) bits = 16;
    adc_bits = bits;
}

int analogRead(uint8_t pin)
{
    int mv = analogReadMilliVolts(pin);
    uint32_t full = (1UL << adc_bits) - 1;
    return (int)(((uint32_t)mv * full + 1600) / 3200); /* 3.2V scale */
}
