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
#include "compiler.h"
#include "cpmfs.h"
#include "diskimg.h"
#include "fat.h"
#include "ffwrap.h"
#include "harvard.h"

/** @brief One direction of an emulated ACIA. */
typedef struct {
    FIL file;          /**< Open only in file mode. */
    char name[13];     /**< FAT 8.3 basename for the monitor. */
    uint8_t mode;      /**< ACIA_UART0, ACIA_UART1, ACIA_FILE or ACIA_UNATTACHED. */
} endpoint_t;

/** @brief Independent receive and transmit attachments. Zero means disconnected. */
static endpoint_t endpoints[ACIA_COUNT * 2];

/** @brief Locate one direction of an emulated ACIA in the endpoint table.
 * @param port Zero-based ACIA number.
 * @param dir ACIA_OUTPUT or ACIA_INPUT.
 * @return Index of the selected endpoint.
 */
static inline uint8_t endpoint_index(uint8_t port, uint8_t dir)
{
    return port * 2 + dir;
}

/** @brief Latched 6850 control bits for each pair. */
static uint8_t ctrl[ACIA_COUNT];
uint8_t acia_attached_units[ACIA_COUNT];

#if FEAT_SIMH
/* Tape status is independent of the 6850 controls. A pending read masks
 * the previous endpoint even if deferred bus acquisition fails. */
/* Both pending and exhausted readers suppress further input. */
enum { TAPE_NORMAL, TAPE_READY, TAPE_BLOCKED = 0x80, TAPE_PENDING = TAPE_BLOCKED, TAPE_EOF };
enum { TAPE_OUTPUT_OWNED = 1, TAPE_INPUT_OWNED = 2, TAPE_WRITE_FAILED = 4 };
static uint8_t tape_reader;
static uint8_t tape_flags;

static void tape_update_attachment(void)
{
    acia_attached_units[1] = endpoints[endpoint_index(1, ACIA_INPUT)].mode |
                             endpoints[endpoint_index(1, ACIA_OUTPUT)].mode | tape_reader;
}

static NOINLINE void tape_clear(uint8_t dir)
{
    if (dir == ACIA_INPUT) {
        tape_flags &= (uint8_t)~TAPE_INPUT_OWNED;
        tape_reader = TAPE_NORMAL;
    } else {
        tape_flags &= (uint8_t)~(TAPE_OUTPUT_OWNED | TAPE_WRITE_FAILED);
    }
    tape_update_attachment();
}
#endif

void acia_init(void)
{
    endpoints[endpoint_index(0, ACIA_INPUT)].mode = endpoints[endpoint_index(0, ACIA_OUTPUT)].mode = ACIA_UART0;
    endpoints[endpoint_index(1, ACIA_INPUT)].mode = endpoints[endpoint_index(1, ACIA_OUTPUT)].mode = ACIA_UNATTACHED;
    memset(acia_attached_units, 0, sizeof acia_attached_units);
    acia_attached_units[0] = 1;
}

uint8_t acia_uart_pairs(void)
{
    uint8_t pairs = 0;
    for (uint8_t port = 0; port < 2; ++port) {
        uint8_t uart = ACIA_UART0 + port;
        if (endpoints[endpoint_index(port, ACIA_INPUT)].mode == uart &&
            endpoints[endpoint_index(port, ACIA_OUTPUT)].mode == uart)
            pairs |= 1u << port;
    }
    return pairs;
}

void acia_reset(void)
{
    memset(ctrl, 0, sizeof ctrl);
    for (uint8_t i = 0; i < ACIA_COUNT; i++) {
        endpoint_t* out = &endpoints[endpoint_index(i, ACIA_OUTPUT)];
        if (out->mode == ACIA_FILE && f_sync(&out->file) != FR_OK)
            printf_P(PSTR("error syncing ACIA%u output\n"), i);
    }
}

bool acia_conflict(const FIL* file, bool writing)
{
    /* Outputs occupy even indices. A second reader may share an input. */
    uint8_t step = writing ? 1 : 2;
    for (const endpoint_t* ep = endpoints; ep < endpoints + ACIA_COUNT * 2; ep += step) {
        if (ep->mode == ACIA_FILE && ffw_same_file(file, &ep->file))
            return true;
    }
    return false;
}

/** @brief Replace an endpoint after checking file ownership.
 * @param ep Current endpoint.
 * @param mode New route.
 * @param filename File path, if any.
 * @param flags FatFs open mode for a file attachment.
 * @param next Temporary file object when replacing a live attachment.
 *             A detached endpoint can use its own file object.
 * @return True if the route is installed.
 */
static NOINLINE bool replace_endpoint(endpoint_t* ep, uint8_t mode,
                                      const char* filename, uint8_t flags, FIL* next)
{
    if (mode == ACIA_FILE) {
        // A guest stopped in the debugger can still have dirty CP/M records.
        if (FEAT_CPM_FAT && cpmfs_close_cache() != FR_OK) {
            puts_P(PSTR("error closing CP/M files"));
            return false;
        }
        if (!filename || ffw_open(next, NULL, filename, flags) != FR_OK)
            return false;
        if ((flags & FA_WRITE) && ep->mode == ACIA_FILE && ffw_same_file(next, &ep->file))
            return ffw_close(next) == FR_OK;
        /* ffw_open guards FA_CREATE_ALWAYS before truncation. */
        if (!(flags & FA_CREATE_ALWAYS) &&
            (diskimg_has_file(next) || fat_check_open(next, flags & FA_WRITE) != FR_OK)) {
            ffw_close(next);
            puts_P(PSTR("file in use"));
            return false;
        }
    }
    if (ep->mode == ACIA_FILE) {
        FRESULT fr = ffw_close(&ep->file);
        // An invalidated volume has no live handle to retry.
        if (fr != FR_OK && fr != FR_INVALID_OBJECT) {
            if (mode == ACIA_FILE)
                ffw_close(next);
            return false;
        }
    }
    if (mode == ACIA_FILE) {
        if (next != &ep->file)
            ep->file = *next;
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

    if (!mode && !acia_attached(port))
        return true;
    FIL next;
    uint8_t flags = dir == ACIA_OUTPUT ? FA_WRITE | FA_OPEN_APPEND : FA_READ;
    bool ok = replace_endpoint(&endpoints[endpoint_index(port, dir)], mode, filename, flags, &next);
    if (ok) {
#if FEAT_SIMH
        if (port == 1) {
            tape_clear(dir);
            if (!acia_attached(1))
                ctrl[1] = 0;
            return true;
        }
#endif
        acia_attached_units[port] = endpoints[endpoint_index(port, ACIA_INPUT)].mode |
                                    endpoints[endpoint_index(port, ACIA_OUTPUT)].mode;
        if (!acia_attached(port))
            ctrl[port] = 0;
    }
    return ok;
}

#if FEAT_SIMH
void acia_simh_prepare_read(void)
{
    tape_reader = TAPE_PENDING;
    if ((ctrl[1] & 3) == 3)
        ctrl[1] = 0;
    tape_update_attachment();
}

bool acia_simh_detach(uint8_t dir)
{
    endpoint_t* ep = &endpoints[endpoint_index(1, dir)];
    if (ep->mode == ACIA_FILE && !replace_endpoint(ep, ACIA_UNATTACHED, NULL, 0, NULL))
        return false;
    tape_clear(dir);
    return true;
}

bool acia_simh_attach(uint8_t dir, const char* filename)
{
    endpoint_t* ep = &endpoints[endpoint_index(1, dir)];
    if (ep->mode == ACIA_UART0 || ep->mode == ACIA_UART1) {
        puts_P(PSTR("SIMH: ACIA1 connected to UART"));
        return false;
    }
    if (!acia_simh_detach(dir))
        return false;
    if (dir == ACIA_INPUT)
        acia_simh_prepare_read();
    bool writing = dir == ACIA_OUTPUT;
    if (!replace_endpoint(ep, ACIA_FILE, filename, writing ? FA_WRITE | FA_CREATE_ALWAYS : FA_READ, &ep->file))
        return false;
    tape_flags |= dir == ACIA_INPUT ? TAPE_INPUT_OWNED : TAPE_OUTPUT_OWNED;
    if (!writing)
        tape_reader = TAPE_READY;
    tape_update_attachment();
    return true;
}

void acia_simh_rewind(void)
{
    endpoint_t* ep = &endpoints[endpoint_index(1, ACIA_INPUT)];
    if (ep->mode == ACIA_FILE) {
        acia_simh_prepare_read();
        if (ffw_seek(&ep->file, 0) == FR_OK)
            tape_reader = TAPE_READY;
    }
}

void acia_simh_end(void)
{
    if (tape_flags & TAPE_OUTPUT_OWNED)
        acia_simh_detach(ACIA_OUTPUT);
    if (tape_flags & TAPE_INPUT_OWNED)
        acia_simh_detach(ACIA_INPUT);
    tape_reader = TAPE_NORMAL;
    tape_update_attachment();
}
#endif

/** @brief Print one attachment without storing device names in SRAM.
 * @param ep Direction to display.
 */
static void print_endpoint(const endpoint_t* ep)
{
    if (ep->mode == ACIA_FILE)
        fputs(ep->name, stdout);
    else if (ep->mode == ACIA_UNATTACHED)
        fputs_P(PSTR("none"), stdout);
    else
        printf_P(PSTR("uart%u"), ep->mode - ACIA_UART0);
}

void acia_list(void)
{
    for (uint8_t i = 0; i < ACIA_COUNT; i++) {
        printf_P(PSTR("acia%u read "), i);
        print_endpoint(&endpoints[endpoint_index(i, ACIA_INPUT)]);
        fputs_P(PSTR(" write "), stdout);
        print_endpoint(&endpoints[endpoint_index(i, ACIA_OUTPUT)]);
        putchar('\n');
    }
}

NOINLINE uint8_t acia_read(uint8_t port)
{
    if (port >= ACIA_COUNT)
        return 0;
    endpoint_t* ep = &endpoints[endpoint_index(port, ACIA_INPUT)];
#if FEAT_SIMH
    uint8_t reader = port == 1 ? tape_reader : TAPE_NORMAL;
    if (reader & TAPE_BLOCKED)
        return 0;
#endif
    if (ep->mode == ACIA_FILE) {
        UINT count;
        uint8_t data;
        FRESULT fr = ffw_read(&ep->file, &data, 1, &count);
        if (fr == FR_OK && count)
            return data;
#if FEAT_SIMH
        if (reader == TAPE_READY) {
            tape_reader = TAPE_EOF;
            return 0x1a;
        }
#endif
        return fr == FR_OK ? 0x1a : 0;
    }
    return ep->mode ? uart_getc(ep->mode - ACIA_UART0) : 0;
}

NOINLINE void acia_write(uint8_t port, uint8_t data)
{
    if (port >= ACIA_COUNT)
        return;
    endpoint_t* ep = &endpoints[endpoint_index(port, ACIA_OUTPUT)];
    if (ep->mode == ACIA_FILE) {
        UINT count;
#if FEAT_SIMH
        /* Keep punch-ready after a failure so WRITE can finish and
         * detach. Report the first error and discard subsequent bytes. */
        if (port == 1 && (tape_flags & TAPE_WRITE_FAILED))
            return;
        if (ffw_write(&ep->file, &data, 1, &count) != FR_OK &&
            port == 1 && (tape_flags & TAPE_OUTPUT_OWNED))
            tape_flags |= TAPE_WRITE_FAILED;
#else
        ffw_write(&ep->file, &data, 1, &count);
#endif
    } else if (ep->mode) {
        uart_putc(ep->mode - ACIA_UART0, data);
    }
}

NOINLINE void acia_control(uint8_t port, uint8_t data)
{
    if (port < ACIA_COUNT)
        ctrl[port] = data;
}

NOINLINE uint8_t acia_status(uint8_t port)
{
    enum { MASTER_RESET = 0x03, TX_CONTROL = 0x60, RTS_HIGH = 0x40, RX_IRQ = 0x80 };
    if (port >= ACIA_COUNT)
        return 0;
    uint8_t control = ctrl[port];
    uint8_t in = endpoints[endpoint_index(port, ACIA_INPUT)].mode;
    uint8_t out = endpoints[endpoint_index(port, ACIA_OUTPUT)].mode;
    bool tape = false;
#if FEAT_SIMH
    tape = port == 1 && tape_reader != TAPE_NORMAL;
    if (tape) {
        // Tape ready and EOF use the same status bits as the ordinary routes.
        control = 0;
        uint8_t reader = tape_reader;
        /* READ checks once immediately after attach. Then return control
         * to a refused UART without consuming its queued input. */
        if (reader == TAPE_PENDING && (in == ACIA_UART0 || in == ACIA_UART1))
            tape_reader = TAPE_NORMAL;
        in = reader == TAPE_READY ? ACIA_FILE : ACIA_UNATTACHED;
    }
#endif
    if ((control & MASTER_RESET) == MASTER_RESET) {
        // A 6850 probe expects zero after reset. SIMH CP/M writes 03h
        // and immediately polls, without a second initialization write.
        ctrl[port] = 0;
        return 0;
    }
    uint8_t status = 0;
    if (out == ACIA_FILE || (out ? uart_txfree(out - ACIA_UART0) : tape))
        status |= 2;
    if ((control & TX_CONTROL) != RTS_HIGH && (in == ACIA_FILE || (in && uart_testrx(in - ACIA_UART0))))
        status |= 1 | (control & RX_IRQ);
    return status;
}
