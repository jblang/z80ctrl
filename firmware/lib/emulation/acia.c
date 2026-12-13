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
 * @brief 6850 ACIA emulation over AVR UARTs and files.
 */

#include <string.h>

#include "acia.h"
#include "avr_uart.h"
#include "cpmfs.h"
#include "diskimg.h"
#include "fat.h"
#include "ffwrap.h"
#include "harvard.h"
#include "io.h"

/** @brief One direction of an emulated ACIA. */
typedef struct {
    FIL file;          /**< Open only in file mode. */
    char name[13];     /**< FAT 8.3 basename for the monitor. */
    uint8_t mode;      /**< ACIA_UART0, ACIA_UART1, ACIA_FILE or ACIA_UNATTACHED. */
} endpoint_t;

/** @brief Independent receive and transmit attachments. Zero means disconnected. */
static endpoint_t endpoints[ACIA_COUNT][2];
/** @brief Latched 6850 control bits for each pair. */
static uint8_t ctrl[ACIA_COUNT];

void acia_init(void)
{
    for (uint8_t i = 0; i < 2; i++)
        if (iorq_assign(ACIA_PORT(i), ACIA_DEVICE(i)))
            endpoints[i][ACIA_INPUT].mode = endpoints[i][ACIA_OUTPUT].mode = ACIA_UART0 + i;
}

bool acia_attached(uint8_t unit)
{
    return endpoints[unit][ACIA_INPUT].mode || endpoints[unit][ACIA_OUTPUT].mode;
}

void acia_reset(void)
{
    memset(ctrl, 0, sizeof ctrl);
    for (uint8_t i = 0; i < ACIA_COUNT; i++) {
        endpoint_t* out = &endpoints[i][ACIA_OUTPUT];
        if (out->mode == ACIA_FILE && f_sync(&out->file) != FR_OK)
            printf_P(PSTR("error syncing ACIA%u output\n"), i);
    }
}

uint8_t acia_routes(void)
{
    uint8_t routes = 0;
    for (uint8_t i = ACIA_COUNT; i-- > 0;) {
        uint8_t in = endpoints[i][ACIA_INPUT].mode;
        uint8_t out = endpoints[i][ACIA_OUTPUT].mode;
        routes <<= 2;
        if (iorq_at(ACIA_PORT(i)) == ACIA_DEVICE(i))
            routes |= in == out ? in : ACIA_FILE;
    }
    return routes;
}

bool acia_conflict(const FIL* file, bool writing)
{
    for (uint8_t i = 0; i < ACIA_COUNT; i++) {
        for (uint8_t dir = 0; dir < 2; dir++) {
            const endpoint_t* ep = &endpoints[i][dir];
            if (ep->mode == ACIA_FILE && (writing || dir == ACIA_OUTPUT) &&
                ffw_same_file(file, &ep->file))
                return true;
        }
    }
    return false;
}

/** @brief Replace an endpoint after checking file ownership.
 * @param ep Current endpoint.
 * @param mode New route.
 * @param filename File path, if any.
 * @param writing Open for append instead of input.
 * @return True if the route is installed.
 */
static bool replace_endpoint(endpoint_t* ep, uint8_t mode, const char* filename, bool writing)
{
    FIL next;
    if (mode == ACIA_FILE) {
        // A guest stopped in the debugger can still have dirty CP/M records.
        if (FEAT_BDOS_FAT && cpmfs_close_cache() != FR_OK) {
            printf_P(PSTR("error closing CP/M files\n"));
            return false;
        }
        uint8_t flags = writing ? FA_WRITE | FA_OPEN_APPEND : FA_READ;
        if (!filename || ffw_open(&next, NULL, filename, flags) != FR_OK)
            return false;
        if (writing && ep->mode == ACIA_FILE && ffw_same_file(&next, &ep->file))
            return ffw_close(&next) == FR_OK;
        if (diskimg_has_file(&next) || fat_check_open(&next, writing) != FR_OK) {
            ffw_close(&next);
            printf_P(PSTR("file in use\n"));
            return false;
        }
    }
    if (ep->mode == ACIA_FILE) {
        FRESULT fr = ffw_close(&ep->file);
        // An invalidated volume has no live handle to retry.
        if (fr != FR_OK && fr != FR_INVALID_OBJECT) {
            if (mode == ACIA_FILE)
                ffw_close(&next);
            return false;
        }
    }
    if (mode == ACIA_FILE) {
        ep->file = next;
        const char* base = filename;
        for (const char* p = filename; *p; p++)
            if (*p == '/' || *p == '\\' || *p == ':')
                base = p + 1;
        strncpy(ep->name, base, sizeof ep->name - 1);
    }
    ep->mode = mode;
    return true;
}

bool acia_attach(uint8_t port, uint8_t dir, uint8_t mode, const char* filename)
{
    if (port >= ACIA_COUNT || dir > ACIA_INPUT || mode > ACIA_FILE)
        return false;

    uint8_t device = ACIA_DEVICE(port);
    int16_t base = iorq_find(device);
    if (base < 0) {
        if (!mode)
            return true;
        // Reserve both ports before an append can create a file.
        if (!iorq_assign(ACIA_PORT(port), device)) {
            printf_P(PSTR("ACIA%u ports in use\n"), port);
            return false;
        }
    }
    bool ok = replace_endpoint(&endpoints[port][dir], mode, filename, dir == ACIA_OUTPUT);
    if (!ok && base < 0)
        iorq_assign(ACIA_PORT(port), DEV_UNASSIGNED);
    if (ok && !acia_attached(port)) {
        ctrl[port] = 0;
        iorq_assign(base, DEV_UNASSIGNED);
    }
    return ok;
}

/** @brief Print one attachment without storing device names in SRAM.
 * @param ep Direction to display.
 */
static void print_endpoint(const endpoint_t* ep)
{
    if (ep->mode == ACIA_FILE)
        printf_P(PSTR("%s"), ep->name);
    else if (ep->mode == ACIA_UNATTACHED)
        printf_P(PSTR("none"));
    else
        printf_P(PSTR("uart%u"), ep->mode - ACIA_UART0);
}

void acia_list(void)
{
    for (uint8_t i = 0; i < ACIA_COUNT; i++) {
        printf_P(PSTR("acia%u read "), i);
        print_endpoint(&endpoints[i][ACIA_INPUT]);
        printf_P(PSTR(" write "));
        print_endpoint(&endpoints[i][ACIA_OUTPUT]);
        putchar('\n');
    }
}

uint8_t acia_read(uint8_t port)
{
    if (port >= ACIA_COUNT)
        return 0;
    endpoint_t* ep = &endpoints[port][ACIA_INPUT];
    if (ep->mode == ACIA_FILE) {
        UINT count;
        uint8_t data;
        if (ffw_read(&ep->file, &data, 1, &count) != FR_OK)
            return 0;
        return count ? data : 0x1a;
    }
    return ep->mode ? uart_getc(ep->mode - ACIA_UART0) : 0;
}

void acia_write(uint8_t port, uint8_t data)
{
    if (port >= ACIA_COUNT)
        return;
    endpoint_t* ep = &endpoints[port][ACIA_OUTPUT];
    if (ep->mode == ACIA_FILE) {
        UINT count;
        ffw_write(&ep->file, &data, 1, &count);
    } else if (ep->mode) {
        uart_putc(ep->mode - ACIA_UART0, data);
    }
}

void acia_control(uint8_t port, uint8_t data)
{
    if (port < ACIA_COUNT)
        ctrl[port] = data;
}

uint8_t acia_status(uint8_t port)
{
    enum { MASTER_RESET = 0x03, TX_CONTROL = 0x60, RTS_HIGH = 0x40, RX_IRQ = 0x80 };
    if (port >= ACIA_COUNT)
        return 0;
    uint8_t control = ctrl[port];
    if ((control & MASTER_RESET) == MASTER_RESET) {
        // A 6850 probe expects zero after reset. SIMH CP/M writes 03h
        // and immediately polls, without a second initialization write.
        ctrl[port] = 0;
        return 0;
    }
    uint8_t in = endpoints[port][ACIA_INPUT].mode;
    uint8_t out = endpoints[port][ACIA_OUTPUT].mode;
    uint8_t status = 0;
    if (out == ACIA_FILE || (out && uart_txfree(out - ACIA_UART0)))
        status |= 2;
    if ((control & TX_CONTROL) != RTS_HIGH && (in == ACIA_FILE || (in && uart_testrx(in - ACIA_UART0))))
        status |= 1 | (control & RX_IRQ);
    return status;
}

/** @brief Generate port callbacks for ACIA unit n. */
#define DEFINE_ACIA_HANDLERS(n)                                         \
    uint8_t acia_ctl##n##_read(void) { return acia_status(n); }         \
    void acia_ctl##n##_write(uint8_t d) { acia_control(n, d); }         \
    uint8_t acia_dat##n##_read(void) { return acia_read(n); }           \
    void acia_dat##n##_write(uint8_t d) { acia_write(n, d); }

DEFINE_ACIA_HANDLERS(0)
DEFINE_ACIA_HANDLERS(1)
DEFINE_ACIA_HANDLERS(2)
DEFINE_ACIA_HANDLERS(3)
