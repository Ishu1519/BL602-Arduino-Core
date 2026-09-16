/*
 * esp_utils.c - ESP32-compatible system utilities for BL602.
 *
 * Provides heap monitoring, CPU frequency, unique chip ID, and interrupt control.
 *
 * SPDX-License-Identifier: MIT
 */
#include "Arduino.h"

#include <FreeRTOS.h>
#include <cmsis_compatible_gcc.h>
#include <bl_efuse.h>

uint32_t esp_get_free_heap_size(void)
{
    return (uint32_t)xPortGetFreeHeapSize();
}

void noInterrupts(void)
{
    __disable_irq();
}

void interrupts(void)
{
    __enable_irq();
}

uint32_t getCpuFrequencyMhz(void)
{
#ifdef F_CPU
    return (uint32_t)(F_CPU / 1000000UL);
#else
    return 160;
#endif
}

uint32_t esp_get_chip_id(void)
{
    uint8_t mac[6] = {0};

    if (bl_efuse_read_mac(mac) == 0) {
        return (uint32_t)(((uint32_t)mac[0] << 24) | ((uint32_t)mac[1] << 16) |
                          ((uint32_t)mac[2] << 8)  | (uint32_t)mac[3]);
    }
    return 0;
}
