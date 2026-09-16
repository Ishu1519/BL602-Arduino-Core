/*
 * wiring_time.c - Arduino timing implementation for BL602.
 *
 * Uses RISC-V hardware mtime counter (bl_timer) for microsecond precision,
 * FreeRTOS vTaskDelay() for non-blocking millisecond delays, and taskYIELD()
 * for cooperative scheduling.
 *
 * SPDX-License-Identifier: MIT
 */
#include "Arduino.h"

#include <FreeRTOS.h>
#include <task.h>
#include <bl_timer.h>

unsigned long millis(void)
{
    return (unsigned long)(bl_timer_now_us64() / 1000ULL);
}

unsigned long micros(void)
{
    return (unsigned long)bl_timer_now_us();
}

void delay(unsigned long ms)
{
    if (ms == 0) return;
    vTaskDelay(pdMS_TO_TICKS(ms));
}

void delayMicroseconds(unsigned int us)
{
    if (us == 0) return;
    bl_timer_delay_us((uint32_t)us);
}

void yield(void)
{
    taskYIELD();
}
