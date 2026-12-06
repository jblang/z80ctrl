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
 * @file sio.c Serial I/O emulation
 */

#include <stdint.h>

#include "ff.h"

#include "avr_uart.h"

#include "ffwrap.h"
#include "harvard.h"

#include "sio.h"

/**
 * Physical to virtual UART mapping.
 */

typedef struct {
    FIL file;
    uint8_t mode;
} sio_endpoint_t;

static sio_endpoint_t sio[2][2] = {
    [0] = { [SIO_OUTPUT] = { .mode = SIO_UART0 }, [SIO_INPUT] = { .mode = SIO_UART0 } },
    [1] = { [SIO_OUTPUT] = { .mode = SIO_UART1 }, [SIO_INPUT] = { .mode = SIO_UART1 } },
};

static uint8_t sio_ctrl[2] = { 0, 0 };

void sio_reset(void)
{
    sio_ctrl[0] = 0;
    sio_ctrl[1] = 0;
}

#define SIO_EOF 0x1A

static sio_endpoint_t* sio_get(uint8_t port, uint8_t dir)
{
    if (port > 1) {
        printf_P(PSTR("error: valid port numbers are 0-1\n"));
        return NULL;
    }
    return &sio[port][dir];
}

void sio_unattach(uint8_t port, uint8_t dir)
{
    sio_endpoint_t* ep = sio_get(port, dir);
    if (!ep)
        return;
    if (ep->mode == SIO_FILE)
        ffw_close(&ep->file);
    ep->mode = SIO_UNATTACHED;
}

/**
 * Attach a file to serial port
 */
void sio_attach(uint8_t port, uint8_t dir, uint8_t mode, char* filename)
{
    sio_endpoint_t* ep = sio_get(port, dir);
    if (!ep)
        return;
    if (ep->mode == SIO_FILE)
        sio_unattach(port, dir);

    ep->mode = mode;
    if (mode == SIO_FILE) {
        if (ffw_open(&ep->file, NULL, filename, (dir == SIO_INPUT ? FA_READ : FA_WRITE) | FA_OPEN_ALWAYS) != FR_OK)
            ep->mode = SIO_UNATTACHED;
    }
}

/**
 * Read from serial port
 */
uint8_t sio_read(uint8_t port)
{
    sio_endpoint_t* ep = sio_get(port, SIO_INPUT);
    if (!ep)
        return 0;
    if (ep->mode == SIO_FILE) {
        UINT br;
        uint8_t data;
        if (ffw_read(&ep->file, &data, 1, &br) != FR_OK)
            return 0;
        return br == 0 ? SIO_EOF : data;
    }
    if (ep->mode != SIO_UNATTACHED)
        return uart_getc(ep->mode);
    return 0;
}

/**
 * Write to serial port
 */
void sio_write(uint8_t port, uint8_t data)
{
    sio_endpoint_t* ep = sio_get(port, SIO_OUTPUT);
    if (!ep)
        return;
    if (ep->mode == SIO_FILE) {
        UINT bw;
        ffw_write(&ep->file, &data, 1, &bw);
    } else if (ep->mode != SIO_UNATTACHED) {
        uart_putc(ep->mode, data);
    }
}

/**
 * Write to serial control register
 */
void sio_control(uint8_t port, uint8_t data)
{
    if (port > 1)
        return;
    sio_ctrl[port] = data;
}

static uint8_t sio_rx_ready(uint8_t port, const sio_endpoint_t* in)
{
    if (!in || (sio_ctrl[port] & 0x60) == 0x40) /* ACIA_RTSOFF pauses RX */
        return 0;
    if (in->mode == SIO_FILE)
        return 1;
    if (in->mode != SIO_UNATTACHED)
        return uart_testrx(in->mode) > 0 ? 1 : 0;
    return 0;
}

/**
 * Get serial port status
 */
uint8_t sio_status(uint8_t port)
{
    sio_endpoint_t* in = sio_get(port, SIO_INPUT);
    sio_endpoint_t* out = sio_get(port, SIO_OUTPUT);
    if (!in || !out)
        return 0;
    if ((sio_ctrl[port] & 0x03) == 0x03)
        return 0;

    uint8_t status = 0;
    if (out->mode == SIO_FILE)
        status |= (1 << 1);
    else if (out->mode != SIO_UNATTACHED)
        status |= (uart_txfree(out->mode) > 0) << 1;

    uint8_t rx_ready = sio_rx_ready(port, in);
    status |= rx_ready;
    if (rx_ready && (sio_ctrl[port] & 0x80))
        status |= 0x80;
    return status;
}

uint8_t sio0_irq_pending(void)
{
    if ((sio_ctrl[0] & 0x03) == 0x03 || !(sio_ctrl[0] & 0x80))
        return 0;
    return sio_rx_ready(0, sio_get(0, SIO_INPUT));
}

#define DEFINE_SIO_PORT(n)                                       \
    uint8_t sio##n##_read(void) { return sio_read(n); }          \
    void sio##n##_write(uint8_t data) { sio_write(n, data); }    \
    uint8_t sio##n##_status(void) { return sio_status(n); }      \
    void sio##n##_control(uint8_t data) { sio_control(n, data); }

DEFINE_SIO_PORT(0)
DEFINE_SIO_PORT(1)