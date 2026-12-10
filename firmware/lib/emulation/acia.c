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
 * @file
 * @ingroup guest
 * @brief 6850 ACIA emulation over the AVR UARTs.
 */

#include <stdint.h>

#include "ff.h"

#include "avr_uart.h"

#include "ffwrap.h"
#include "harvard.h"

#include "acia.h"

/** @brief One direction of a virtual serial interface. */
typedef struct {
    FIL file;     /**< FAT handle owned by the endpoint in file mode. */
    uint8_t mode; /**< Physical UART number, file mode, or unattached. */
} endpoint_t;

/** @brief Input and output routing indexed by virtual unit and direction. */
static endpoint_t endpoints[2][2] = {
    [0] = { [ACIA_OUTPUT] = { .mode = ACIA_UART0 }, [ACIA_INPUT] = { .mode = ACIA_UART0 } },
    [1] = { [ACIA_OUTPUT] = { .mode = ACIA_UART1 }, [ACIA_INPUT] = { .mode = ACIA_UART1 } },
};

/** @brief Stored 6850 control byte for each virtual unit. */
static uint8_t ctrl[2] = { 0, 0 };

void acia_reset(void)
{
    ctrl[0] = 0;
    ctrl[1] = 0;
}

/** @brief CP/M end-of-file byte returned by file-backed serial input. */
#define EOF_CHAR 0x1A

/** @brief Resolve the endpoint for an emulated unit and direction.
 * @param port Virtual unit, checked for range.
 * @param dir ACIA_INPUT or ACIA_OUTPUT.
 * @return Endpoint pointer or NULL for an invalid unit.
 */
static endpoint_t* get_endpoint(uint8_t port, uint8_t dir)
{
    if (port > 1) {
        printf_P(PSTR("error: valid port numbers are 0-1\n"));
        return NULL;
    }
    return &endpoints[port][dir];
}

/** @brief Close a file attachment and disable the selected endpoint.
 * @param port Virtual unit.
 * @param dir Direction to detach.
 */
static void unattach(uint8_t port, uint8_t dir)
{
    endpoint_t* ep = get_endpoint(port, dir); /* Endpoint selected for this operation. */
    if (!ep)
        return;
    if (ep->mode == ACIA_FILE)
        ffw_close(&ep->file);
    ep->mode = ACIA_UNATTACHED;
}

void acia_attach(uint8_t port, uint8_t dir, uint8_t mode, char* filename)
{
    endpoint_t* ep = get_endpoint(port, dir); /* Endpoint selected for this operation. */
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

uint8_t acia_read(uint8_t port)
{
    endpoint_t* ep = get_endpoint(port, ACIA_INPUT); /* Endpoint selected for this operation. */
    if (!ep)
        return 0;
    if (ep->mode == ACIA_FILE) {
        UINT br; /* Count distinguishes a byte read from EOF. */
        uint8_t data; /* Byte read from the FAT endpoint. */
        if (ffw_read(&ep->file, &data, 1, &br) != FR_OK)
            return 0;
        return br == 0 ? EOF_CHAR : data;
    }
    if (ep->mode != ACIA_UNATTACHED)
        return uart_getc(ep->mode);
    return 0;
}

void acia_write(uint8_t port, uint8_t data)
{
    endpoint_t* ep = get_endpoint(port, ACIA_OUTPUT); /* Endpoint selected for this operation. */
    if (!ep)
        return;
    if (ep->mode == ACIA_FILE) {
        UINT bw; /* Actual byte count reported by FatFs. */
        ffw_write(&ep->file, &data, 1, &bw);
    } else if (ep->mode != ACIA_UNATTACHED) {
        uart_putc(ep->mode, data);
    }
}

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

/** @brief Report readiness for a file or buffered UART input.
 * @param in Input endpoint, which may be NULL.
 * @return One for file input or a queued UART byte, otherwise zero.
 */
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

/** @brief Apply the emulated 6850 RTS setting to receive readiness.
 * @param port Valid virtual unit.
 * @param in Resolved input endpoint.
 * @return One when the backend is ready and RTS permits reception.
 */
static uint8_t rx_ready(uint8_t port, const endpoint_t* in)
{
    if ((ctrl[port] & 0x60) == 0x40) /* ACIA_RTSOFF pauses RX */
        return 0;
    return endpoint_rx_ready(in);
}

uint8_t acia_status(uint8_t port)
{
    endpoint_t* in = get_endpoint(port, ACIA_INPUT); /* Receive endpoint. */
    endpoint_t* out = get_endpoint(port, ACIA_OUTPUT); /* Transmit endpoint. */
    if (!in || !out)
        return 0;
    if ((ctrl[port] & 0x03) == 0x03)
        return 0;

    uint8_t status = 0; /* Accumulated 6850 status bits. */
    if (out->mode == ACIA_FILE)
        status |= (1 << 1);
    else if (out->mode != ACIA_UNATTACHED)
        status |= (uart_txfree(out->mode) > 0) << 1;

    uint8_t rx = rx_ready(port, in); /* RX-ready after applying the RTS setting. */
    status |= rx;
    if (rx && (ctrl[port] & 0x80))
        status |= 0x80;
    return status;
}

uint8_t acia_uart_status(uint8_t port)
{
    endpoint_t* in = get_endpoint(port, ACIA_INPUT); /* Receive endpoint. */
    endpoint_t* out = get_endpoint(port, ACIA_OUTPUT); /* Transmit endpoint. */
    if (!in || !out)
        return 0;

    uint8_t status = endpoint_rx_ready(in); /* UART status bits, starting with RX-ready. */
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

void acia_uart_control(uint8_t port, uint8_t data)
{
    endpoint_t* in = get_endpoint(port, ACIA_INPUT); /* Receive endpoint. */
    if (!in || !(data & 0x01))
        return;
    if (in->mode != ACIA_FILE && in->mode != ACIA_UNATTACHED) {
        while (uart_testrx(in->mode) > 0)
            (void)uart_getc(in->mode);
    }
}