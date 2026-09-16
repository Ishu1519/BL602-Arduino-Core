/*
 * HardwareSerial.cpp - Serial (UART0) and Serial1 (UART1) for BL602.
 *
 * TX: Polled writes through bl_uart_data_send().
 * RX: Shared UART IRQ drains FIFO into ring buffer.
 *
 * Configured specifically for Ai-Thinker Ai-WB2-M1-I (UART0: TX=16, RX=7).
 *
 * SPDX-License-Identifier: MIT
 */
#include "HardwareSerial.h"
#include "Arduino.h"

extern "C" {
#include <bl_uart.h>
#include <bl_irq.h>
#include <bl602_uart.h>
}

HardwareSerial Serial(0);
HardwareSerial Serial1(1);

void uart_rx_notify(void *arg)
{
    HardwareSerial *s = (HardwareSerial *)arg;
    int c;

    while ((c = bl_uart_data_recv(s->_uart_id)) >= 0) {
        uint16_t next = (uint16_t)((s->_rx_head + 1) & (SERIAL_RX_BUFFER_SIZE - 1));
        if (next == s->_rx_tail) {
            break; /* Ring full */
        }
        s->_rxbuf[s->_rx_head] = (uint8_t)c;
        s->_rx_head = next;
    }
}

static void uart_irq_handler(void)
{
    for (uint8_t id = 0; id <= 1; id++) {
        UART_ID_Type u = (UART_ID_Type)id;

        if (UART_GetIntStatus(u, UART_INT_RX_END) == SET ||
            UART_GetIntStatus(u, UART_INT_RX_FIFO_REQ) == SET ||
            UART_GetIntStatus(u, UART_INT_RTO) == SET) {
            uart_rx_notify((id == 0) ? (void *)&Serial : (void *)&Serial1);
            UART_IntClear(u, UART_INT_RX_END);
            UART_IntClear(u, UART_INT_RTO);
            UART_IntClear(u, UART_INT_RX_FER);
        }
    }
}

static int ensure_irq(IRQn_Type irq, uint8_t *flag)
{
    if (*flag) {
        return 1;
    }
    bl_irq_register(irq, (void *)uart_irq_handler);
    bl_irq_enable(irq);
    *flag = 1;
    return 0;
}

void HardwareSerial::begin(uint32_t baud)
{
    uint8_t tx = (_uart_id == 0) ? PIN_SERIAL_TX : PIN_SERIAL1_TX;
    uint8_t rx = (_uart_id == 0) ? PIN_SERIAL_RX : PIN_SERIAL1_RX;

    bl_uart_init(_uart_id, tx, rx, 255, 255, baud);

    bl_uart_int_rx_notify_register(_uart_id, uart_rx_notify, this);
    bl_uart_int_rx_enable(_uart_id);

    static uint8_t irq0_done = 0, irq1_done = 0;
    if (_uart_id == 0) {
        ensure_irq(UART0_IRQn, &irq0_done);
    } else {
        ensure_irq(UART1_IRQn, &irq1_done);
    }

    _started = 1;
}

void HardwareSerial::begin(uint32_t baud, uint8_t tx_pin, uint8_t rx_pin)
{
    uint8_t tx = (tx_pin < NUM_DIGITAL_PINS) ? digital_pin_to_gpio[tx_pin] : tx_pin;
    uint8_t rx = (rx_pin < NUM_DIGITAL_PINS) ? digital_pin_to_gpio[rx_pin] : rx_pin;

    bl_uart_init(_uart_id, tx, rx, 255, 255, baud);

    bl_uart_int_rx_notify_register(_uart_id, uart_rx_notify, this);
    bl_uart_int_rx_enable(_uart_id);

    static uint8_t irq0_done = 0, irq1_done = 0;
    if (_uart_id == 0) {
        ensure_irq(UART0_IRQn, &irq0_done);
    } else {
        ensure_irq(UART1_IRQn, &irq1_done);
    }

    _started = 1;
}

void HardwareSerial::end(void)
{
    bl_uart_int_rx_disable(_uart_id);
    bl_uart_int_rx_notify_unregister(_uart_id, uart_rx_notify, this);
    _started = 0;
}

int HardwareSerial::available(void)
{
    return (int)((_rx_head - _rx_tail) & (SERIAL_RX_BUFFER_SIZE - 1));
}

int HardwareSerial::peek(void)
{
    if (_rx_head == _rx_tail) {
        return -1;
    }
    return _rxbuf[_rx_tail];
}

int HardwareSerial::read(void)
{
    if (_rx_head == _rx_tail) {
        return -1;
    }
    int c = _rxbuf[_rx_tail];
    _rx_tail = (uint16_t)((_rx_tail + 1) & (SERIAL_RX_BUFFER_SIZE - 1));
    return c;
}

void HardwareSerial::flush(void)
{
    bl_uart_flush(_uart_id);
}

size_t HardwareSerial::write(uint8_t c)
{
    bl_uart_data_send(_uart_id, c);
    return 1;
}

size_t HardwareSerial::write(const uint8_t *buf, size_t size)
{
    if (!buf || size == 0) return 0;
    for (size_t i = 0; i < size; i++) {
        bl_uart_data_send(_uart_id, buf[i]);
    }
    return size;
}
