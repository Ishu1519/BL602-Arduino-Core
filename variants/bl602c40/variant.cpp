/*
 * variant.cpp - Pin definitions for Ai-Thinker Ai-WB2-M1-I (BL602C40).
 *
 * SPDX-License-Identifier: MIT
 */
#include "Arduino.h"

const uint8_t digital_pin_to_gpio[NUM_DIGITAL_PINS] = {
    0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15,
    16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
};

/* M1-I / BL602C40 ADC GPIO mappings:
 * A0=12(CH0), A1=4(CH1), A2=14(CH2), A3=5(CH4), A4=11(CH10), A5=13(CH3) */
const uint8_t analog_pin_to_gpio[NUM_ANALOG_INPUTS] = {
    12, 4, 14, 5, 11, 13
};
