/*
 * HardwareSerial.h - Arduino Serial/Serial1 on BL602 UARTs.
 *
 * Serial  = UART0 (TX=GPIO16 / RX=GPIO7 on Ai-Thinker Ai-WB2-M1-I)
 * Serial1 = UART1 (default TX=GPIO11 / RX=GPIO17)
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef HardwareSerial_h
#define HardwareSerial_h

#include "Stream.h"
#include <stdint.h>

#ifndef SERIAL_RX_BUFFER_SIZE
#define SERIAL_RX_BUFFER_SIZE 256
#endif

class HardwareSerial : public Stream
{
public:
    HardwareSerial(uint8_t uart_id = 0)
        : _uart_id(uart_id), _rx_head(0), _rx_tail(0), _started(0) {}

    void begin(uint32_t baud);
    void begin(uint32_t baud, uint8_t tx_pin, uint8_t rx_pin);
    void end();

    int available(void);
    int peek(void);
    int read(void);

    void flush(void);

    size_t write(uint8_t c);
    size_t write(const uint8_t *buf, size_t size);
    using Print::write;

    operator bool() { return _started != 0; }

private:
    uint8_t _uart_id;
    volatile uint8_t _rxbuf[SERIAL_RX_BUFFER_SIZE];
    volatile uint16_t _rx_head;
    volatile uint16_t _rx_tail;
    uint8_t _started;

    friend void uart_rx_notify(void *arg);
};

extern HardwareSerial Serial;
extern HardwareSerial Serial1;

#endif /* HardwareSerial_h */
