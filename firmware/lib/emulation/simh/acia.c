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
 * @brief 6850 registers and UART or file routing for emulated serial ports.
 */

#include <string.h>
#include "acia.h"
#include "internal.h"
#include "avr_uart.h"
#include "bdos/bdos.h"
#include "image.h"
#include "fat/fat.h"
#include "ffwrap.h"
#include "harvard.h"

/** @brief One direction of an emulated ACIA. */
typedef struct {
    FIL file;          /**< Open only in file mode. */
    char name[13];     /**< FAT 8.3 basename for the monitor. */
    uint8_t mode;      /**< ACIA_UART0, ACIA_UART1, ACIA_FILE or ACIA_UNATTACHED. */
} endpoint_t;

/** @brief Latched 6850 control bits for each pair. */
static uint8_t control_bits[ACIA_COUNT];

/** @brief Independent receive and transmit attachments. Zero means disconnected. */
static endpoint_t endpoints[ACIA_COUNT * 2];

uint8_t acia_attached_units[ACIA_COUNT];

/** @brief Locate one direction of an emulated ACIA in the endpoint table.
 * @param port Zero-based ACIA number.
 * @param dir ACIA_OUTPUT or ACIA_INPUT.
 * @return Mutable route for the selected direction.
 */
static endpoint_t* endpoint(uint8_t port, uint8_t dir)
{
    uint8_t index = port * 2 + dir;
    return &endpoints[index];
}

/** @brief Refresh the attachment flags after changing a route or reader.
 * @param port Zero-based ACIA number.
 * @param reader Pending or active tape state, zero for ordinary routes.
 */
static void refresh_routes(uint8_t port, uint8_t reader)
{
    acia_attached_units[port] = endpoint(port, ACIA_INPUT)->mode |
                                endpoint(port, ACIA_OUTPUT)->mode | reader;
}

void acia_init(void)
{
    endpoint(0, ACIA_INPUT)->mode = endpoint(0, ACIA_OUTPUT)->mode = ACIA_UART0;
    endpoint(1, ACIA_INPUT)->mode = endpoint(1, ACIA_OUTPUT)->mode = ACIA_UNATTACHED;
    memset(acia_attached_units, 0, sizeof acia_attached_units);
    acia_attached_units[0] = ACIA_UART0;
}

FRESULT acia_sync(void)
{
    FRESULT result = FR_OK;
    for (uint8_t i = 0; i < ACIA_COUNT; i++) {
        endpoint_t* out = endpoint(i, ACIA_OUTPUT);
        if (out->mode == ACIA_FILE) {
            FRESULT fr = f_sync(&out->file);
            if (fr != FR_OK) {
                printf_P(PSTR("error syncing ACIA%u output\n"), i);
                if (result == FR_OK)
                    result = fr;
            }
        }
    }
    return result;
}

void acia_drop_files(void)
{
    for (uint8_t port = 0; port < ACIA_COUNT; port++) {
        for (uint8_t dir = ACIA_OUTPUT; dir <= ACIA_INPUT; dir++) {
            endpoint_t* ep = endpoint(port, dir);
            if (ep->mode != ACIA_FILE)
                continue;
            ep->mode = ACIA_UNATTACHED;
            ep->name[0] = '\0';
#if FEAT_SIMH_PSEUDO
            if (port == 1)
                tape_clear(dir);
            else
#endif
                refresh_routes(port, 0);
        }
    }
}

void acia_reset(void)
{
    memset(control_bits, 0, sizeof control_bits);
    acia_sync();
}

uint8_t acia_uart_pairs(void)
{
    uint8_t pairs = 0;
    for (uint8_t port = 0; port < 2; ++port) {
        uint8_t uart = ACIA_UART0 + port;
        if (endpoint(port, ACIA_INPUT)->mode == uart &&
            endpoint(port, ACIA_OUTPUT)->mode == uart)
            pairs |= 1u << port;
    }
    return pairs;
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
        if (FEAT_CPM_FAT && bdos_close_cache() != FR_OK) {
            puts_P(PSTR("error closing CP/M files"));
            return false;
        }
        if (!filename || ffw_open(next, NULL, filename, flags) != FR_OK)
            return false;
        if ((flags & FA_WRITE) && ep->mode == ACIA_FILE && ffw_same_file(next, &ep->file))
            return ffw_close(next) == FR_OK;
        /* ffw_open guards FA_CREATE_ALWAYS before truncation. */
        if (!(flags & FA_CREATE_ALWAYS) &&
            (simh_image_has_file(next) || fat_check_open(next, flags & FA_WRITE) != FR_OK)) {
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
    if (!replace_endpoint(endpoint(port, dir), mode, filename, flags, &next))
        return false;
#if FEAT_SIMH_PSEUDO
    if (port == 1)
        tape_clear(dir);
    else
#endif
        refresh_routes(port, 0);
    if (!acia_attached(port))
        acia_control(port, 0);
    return true;
}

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
        print_endpoint(endpoint(i, ACIA_INPUT));
        fputs_P(PSTR(" write "), stdout);
        print_endpoint(endpoint(i, ACIA_OUTPUT));
        putchar('\n');
    }
}

#if FEAT_SIMH_PSEUDO
void acia_clear_reader_reset(void)
{
    if ((control_bits[1] & 3) == 3)
        control_bits[1] = 0;
}

void acia_refresh_reader(uint8_t reader)
{
    refresh_routes(1, reader);
}

uint8_t acia_tape_mode(uint8_t dir)
{
    return endpoint(1, dir)->mode;
}

bool acia_open_tape(uint8_t dir, const char* filename)
{
    endpoint_t* ep = endpoint(1, dir);
    uint8_t flags = dir == ACIA_OUTPUT ? FA_WRITE | FA_CREATE_ALWAYS : FA_READ;
    // tape_attach has already detached the file and ruled out UARTs.
    return replace_endpoint(ep, ACIA_FILE, filename, flags, &ep->file);
}

bool acia_close_tape(uint8_t dir)
{
    endpoint_t* ep = endpoint(1, dir);
    if (ep->mode != ACIA_FILE)
        return true;
    return replace_endpoint(ep, ACIA_UNATTACHED, NULL, 0, NULL);
}

bool acia_rewind_tape(void)
{
    return ffw_seek(&endpoint(1, ACIA_INPUT)->file, 0) == FR_OK;
}
#endif

NOINLINE uint8_t acia_read(uint8_t port)
{
    if (port >= ACIA_COUNT)
        return 0;
    endpoint_t* ep = endpoint(port, ACIA_INPUT);
#if FEAT_SIMH_PSEUDO
    if (port == 1 && tape_input_blocked())
        return 0;
#endif
    if (ep->mode == ACIA_FILE) {
        UINT count;
        uint8_t data;
        FRESULT fr = ffw_read(&ep->file, &data, 1, &count);
        if (fr == FR_OK && count)
            return data;
#if FEAT_SIMH_PSEUDO
        if (port == 1 && tape_mark_eof())
            return 0x1a;
#endif
        return fr == FR_OK ? 0x1a : 0;
    }
    return ep->mode ? uart_getc(ep->mode - ACIA_UART0) : 0;
}

NOINLINE void acia_write(uint8_t port, uint8_t data)
{
    if (port >= ACIA_COUNT)
        return;
    endpoint_t* ep = endpoint(port, ACIA_OUTPUT);
    if (ep->mode == ACIA_FILE) {
        UINT count;
#if FEAT_SIMH_PSEUDO
        if (port == 1 && tape_write_failed())
            return;
        if (ffw_write(&ep->file, &data, 1, &count) != FR_OK && port == 1)
            tape_mark_write_error();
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
        control_bits[port] = data;
}

NOINLINE uint8_t acia_status(uint8_t port)
{
    enum { MASTER_RESET = 0x03, TX_CONTROL = 0x60, RTS_HIGH = 0x40, RX_IRQ = 0x80 };
    if (port >= ACIA_COUNT)
        return 0;
    uint8_t control = control_bits[port];
    uint8_t in = endpoint(port, ACIA_INPUT)->mode;
    uint8_t out = endpoint(port, ACIA_OUTPUT)->mode;
    bool tape = false;
#if FEAT_SIMH_PSEUDO
    tape = port == 1 && tape_status(&in);
    if (tape)
        control = 0;
#endif
    if ((control & MASTER_RESET) == MASTER_RESET) {
        // A 6850 probe expects zero after reset. SIMH CP/M writes 03h
        // and immediately polls, without a second initialization write.
        control_bits[port] = 0;
        return 0;
    }
    uint8_t status = 0;
    if (out == ACIA_FILE || (out ? uart_txfree(out - ACIA_UART0) : tape))
        status |= 2;
    if ((control & TX_CONTROL) != RTS_HIGH && (in == ACIA_FILE || (in && uart_testrx(in - ACIA_UART0))))
        status |= 1 | (control & RX_IRQ);
    return status;
}

uint8_t acia_route(uint8_t unit)
{
    return endpoint(unit, ACIA_INPUT)->mode | (endpoint(unit, ACIA_OUTPUT)->mode << 4);
}
