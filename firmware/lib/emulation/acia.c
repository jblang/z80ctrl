/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2023 J.B. Langston
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

/**
 * @file acia.c 6850 ACIA / Serial I/O emulation
 */

#include <stdint.h>

#include "ff.h"

#include "avr_uart.h"

#include "ffwrap.h"
#include "harvard.h"

#include "acia.h"

/**
 * Physical to virtual UART mapping.
 */

typedef struct {
    FIL file;
    uint8_t mode;
} endpoint_t;

static endpoint_t endpoints[2][2] = {
    [0] = { [ACIA_OUTPUT] = { .mode = ACIA_UART0 }, [ACIA_INPUT] = { .mode = ACIA_UART0 } },
    [1] = { [ACIA_OUTPUT] = { .mode = ACIA_UART1 }, [ACIA_INPUT] = { .mode = ACIA_UART1 } },
};

static uint8_t ctrl[2] = { 0, 0 };

void acia_reset(void)
{
    ctrl[0] = 0;
    ctrl[1] = 0;
}

#define EOF_CHAR 0x1A

static endpoint_t* get_endpoint(uint8_t port, uint8_t dir)
{
    if (port > 1) {
        printf_P(PSTR("error: valid port numbers are 0-1\n"));
        return NULL;
    }
    return &endpoints[port][dir];
}

static void unattach(uint8_t port, uint8_t dir)
{
    endpoint_t* ep = get_endpoint(port, dir);
    if (!ep)
        return;
    if (ep->mode == ACIA_FILE)
        ffw_close(&ep->file);
    ep->mode = ACIA_UNATTACHED;
}

/**
 * Attach a file to serial port
 */
void acia_attach(uint8_t port, uint8_t dir, uint8_t mode, char* filename)
{
    endpoint_t* ep = get_endpoint(port, dir);
    if (!ep)
        return;
    if (ep->mode == ACIA_FILE)
        unattach(port, dir);

    ep->mode = mode;
    if (mode == ACIA_FILE) {
        if (ffw_open(&ep->file, NULL, filename, (dir == ACIA_INPUT ? FA_READ : FA_WRITE) | FA_OPEN_ALWAYS) != FR_OK)
            ep->mode = ACIA_UNATTACHED;
    }
}

/**
 * Read from serial port
 */
uint8_t acia_read(uint8_t port)
{
    endpoint_t* ep = get_endpoint(port, ACIA_INPUT);
    if (!ep)
        return 0;
    if (ep->mode == ACIA_FILE) {
        UINT br;
        uint8_t data;
        if (ffw_read(&ep->file, &data, 1, &br) != FR_OK)
            return 0;
        return br == 0 ? EOF_CHAR : data;
    }
    if (ep->mode != ACIA_UNATTACHED)
        return uart_getc(ep->mode);
    return 0;
}

/**
 * Write to serial port
 */
void acia_write(uint8_t port, uint8_t data)
{
    endpoint_t* ep = get_endpoint(port, ACIA_OUTPUT);
    if (!ep)
        return;
    if (ep->mode == ACIA_FILE) {
        UINT bw;
        ffw_write(&ep->file, &data, 1, &bw);
    } else if (ep->mode != ACIA_UNATTACHED) {
        uart_putc(ep->mode, data);
    }
}

/**
 * Write to serial control register
 */
void acia_control(uint8_t port, uint8_t data)
{
    if (port > 1)
        return;
    ctrl[port] = data;
}

uint8_t acia_get_control(uint8_t port)
{
    return port <= 1 ? ctrl[port] : 0;
}

static uint8_t endpoint_rx_ready(const endpoint_t* in)
{
    if (!in)
        return 0;
    if (in->mode == ACIA_FILE)
        return 1;
    if (in->mode != ACIA_UNATTACHED)
        return uart_testrx(in->mode) > 0 ? 1 : 0;
    return 0;
}

static uint8_t rx_ready(uint8_t port, const endpoint_t* in)
{
    if ((ctrl[port] & 0x60) == 0x40) /* ACIA_RTSOFF pauses RX */
        return 0;
    return endpoint_rx_ready(in);
}

/**
 * Get serial port status
 */
uint8_t acia_status(uint8_t port)
{
    endpoint_t* in = get_endpoint(port, ACIA_INPUT);
    endpoint_t* out = get_endpoint(port, ACIA_OUTPUT);
    if (!in || !out)
        return 0;
    if ((ctrl[port] & 0x03) == 0x03)
        return 0;

    uint8_t status = 0;
    if (out->mode == ACIA_FILE)
        status |= (1 << 1);
    else if (out->mode != ACIA_UNATTACHED)
        status |= (uart_txfree(out->mode) > 0) << 1;

    uint8_t rx = rx_ready(port, in);
    status |= rx;
    if (rx && (ctrl[port] & 0x80))
        status |= 0x80;
    return status;
}

/**
 * Get raw buffered UART status (bit 0 = RX ready, bit 1 = TX free, bit 2 = TX idle)
 */
uint8_t acia_uart_status(uint8_t port)
{
    endpoint_t* in = get_endpoint(port, ACIA_INPUT);
    endpoint_t* out = get_endpoint(port, ACIA_OUTPUT);
    if (!in || !out)
        return 0;

    uint8_t status = endpoint_rx_ready(in);
    if (out->mode == ACIA_FILE)
        status |= (1 << 1) | (1 << 2);
    else if (out->mode != ACIA_UNATTACHED) {
        if (uart_txfree(out->mode) > 0)
            status |= (1 << 1);
        if (uart_testtx(out->mode) == 0)
            status |= (1 << 2);
    }
    return status;
}

/**
 * Control raw buffered UART channel (bit 0 = flush pending RX FIFO)
 */
void acia_uart_control(uint8_t port, uint8_t data)
{
    endpoint_t* in = get_endpoint(port, ACIA_INPUT);
    if (!in || !(data & 0x01))
        return;
    if (in->mode != ACIA_FILE && in->mode != ACIA_UNATTACHED) {
        while (uart_testrx(in->mode) > 0)
            (void)uart_getc(in->mode);
    }
}