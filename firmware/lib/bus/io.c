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
 * @ingroup bus
 * @brief Z80 port maps, I/O dispatch, and DMA bus handoff.
 */

#include <avr/cpufunc.h>
#include <stdio.h>
#include <string.h>
#include <util/delay.h>

#include "floppy.h"
#ifdef MSX_KEY_BASE
#include "msxkey.h"
#endif

#include "compiler.h"
#include "harvard.h"
#include "strutil.h"

#include "io.h"
#if FEAT_TMS9918 && defined(TMS_BASE)
#include "tms9918.h"
#endif
#include "acia.h"
#include "control.h"
#include "dma.h"
#ifdef BENCHMARK
#include "../../include/benchmark.h"
#endif

void (*dma_function)(void) = NULL;
#if FEAT_TIMER_IRQ
void (*irq_sync_function)(void) = NULL;
#endif

/** @brief One register per low address byte. Only whole devices can move. */
static uint8_t ports[256];

/** @brief Byte sampled from an undriven port through the data bus pull-ups. */
#define UNASSIGNED_PORT_VALUE 0xff

/** @def IO_INT
 * @brief Emit the field for an AVR-handled device in the current dispatch table.
 * In include order, the expansions emit names, block widths, read
 * callbacks, an empty external observer entry, and write callbacks.
 */
/** @def IO_EXT
 * @brief Emit the field for a device that drives its own read result.
 * In include order, the expansions emit names, block widths, an empty
 * internal read entry, external read observers, and write callbacks.
 */

/** @brief Packed device names in AVR flash, indexed by device ID. */
static const char device_name[] PROGMEM =
#define IO_INT(id, name, width, read_fn, write_fn) name "\0"
#define IO_EXT(id, name, width, observe_fn, write_fn) name "\0"
#include "io_devices.h"
#undef IO_INT
#undef IO_EXT
    "invalid";

/** @brief Count at the first register, zero on continuation registers. */
static const uint8_t block_width[] PROGMEM = {
#define IO_INT(id, name, width, read_fn, write_fn) width,
#define IO_EXT(id, name, width, observe_fn, write_fn) width,
#include "io_devices.h"
#undef IO_INT
#undef IO_EXT
};

/** @brief Read an internal device and return the byte the AVR should drive.
 * @return Byte supplied to the active Z80 I/O read.
 */
typedef uint8_t (*device_read_fn)(void);
/** @brief Consume the byte sampled on a Z80 I/O write. */
typedef void (*device_write_fn)(uint8_t);
/** @brief Observe the data driven by an external device on a Z80 I/O read. */
typedef void (*device_observe_fn)(uint8_t);

/** @brief Internal read callbacks for IDs below EXT_UNKNOWN, with NULL for no handler. */
static device_read_fn const device_read[] PROGMEM = {
#define IO_INT(id, name, width, read_fn, write_fn) read_fn,
#define IO_EXT(id, name, width, observe_fn, write_fn)
#include "io_devices.h"
#undef IO_INT
#undef IO_EXT
};
_Static_assert(sizeof device_read / sizeof device_read[0] == EXT_UNKNOWN, "device_read count");

/** @brief External read observers indexed by device ID minus EXT_UNKNOWN. */
static device_observe_fn const device_observe[] PROGMEM = {
#define IO_INT(id, name, width, read_fn, write_fn)
#define IO_EXT(id, name, width, observe_fn, write_fn) observe_fn,
#include "io_devices.h"
#undef IO_INT
#undef IO_EXT
    NULL
};
_Static_assert(sizeof device_observe / sizeof device_observe[0] == DEV_INVALID - EXT_UNKNOWN + 1, "device_observe count");

/** @brief Write callbacks for all device IDs, with NULL where writes are ignored. */
static device_write_fn const device_write[] PROGMEM = {
#define IO_INT(id, name, width, read_fn, write_fn) write_fn,
#define IO_EXT(id, name, width, observe_fn, write_fn) write_fn,
#include "io_devices.h"
#undef IO_INT
#undef IO_EXT
    NULL
};
_Static_assert(sizeof device_write / sizeof device_write[0] == DEV_INVALID + 1, "device_write count");

void iorq_list(void)
{
    for (uint16_t i = 0; i < sizeof ports;) {
        uint8_t id = ports[i];
        uint16_t start = i;
        i += pgm_read_byte(&block_width[id]);
        if (id == DEV_UNASSIGNED)
            continue;
        while (i < sizeof ports && ports[i] == id)
            i++;
        if (i > start + 1)
            printf_P(PSTR("%02X-"), start);
        else
            printf_P(PSTR("   "));
        printf_P(PSTR("%02X %S\n"), i - 1, skip_strings(device_name, id));
    }
}

uint8_t iorq_deviceid(char* name)
{
    int8_t id = find_pgm_string(name, device_name, EXT_UNKNOWN);
    return !*name || id < 0 ? DEV_INVALID : (uint8_t)id;
}

uint8_t iorq_at(uint8_t port)
{
    return ports[port];
}

int16_t iorq_find(device_type device)
{
    uint8_t* p = memchr(ports, device, sizeof ports);
    return p ? p - ports : -1;
}

bool iorq_assign(uint8_t port, device_type device)
{
    if (device == DEV_UNASSIGNED) {
        device = ports[port];
        if (device >= EXT_UNKNOWN)
            return false;
        while (!pgm_read_byte(&block_width[device])) {
            device--;
            port--;
        }
        if (device >= ACIA0_CTL && device <= ACIA3_CTL && acia_attached((device - ACIA0_CTL) / 2))
            return false;
        memset(&ports[port], DEV_UNASSIGNED, pgm_read_byte(&block_width[device]));
        return true;
    }
    if (device >= EXT_UNKNOWN)
        return false;
    uint8_t width = pgm_read_byte(&block_width[device]);
    if (!width || port + width > sizeof ports)
        return false;
    // Check the entire destination before freeing the old range. Self-overlap is safe.
    for (uint8_t i = 0; i < width; i++) {
        uint8_t id = ports[port + i];
        if (id && (id < device || id >= device + width))
            return false;
    }
    int16_t old = iorq_find(device);
    if (old >= 0)
        memset(&ports[old], DEV_UNASSIGNED, width);
    for (uint8_t i = 0; i < width; i++)
        ports[port + i] = device + i;
    return true;
}

void iorq_init()
{
    if (GET_BUSACK)
        return;

    /* Probe external devices by driving each low address i in turn. */
    clk_run();
    DATA_INPUT;
    DATA_WRITE(UNASSIGNED_PORT_VALUE); // set pullups
    IORQ_LO;
    for (uint16_t i = 0; i <= 0xff; i++) {
        ADDRLO_WRITE(i);
        RD_LO;
        _delay_us(10);
        // if no device responds, pullups will force data bus to 0xff
        // so if the data bus is not 0xff, we know a device is there
        ports[i] = DATA_READ == UNASSIGNED_PORT_VALUE ? DEV_UNASSIGNED : EXT_UNKNOWN;
        RD_HI;
        _delay_us(10);
    }
    IORQ_HI;
    clk_stop();

    // Write-only hardware cannot be found by the read probe.
#ifdef BANK_PORT
    ports[BANK_PORT] = EXT_UNKNOWN;
#elif defined(BANK_BASE)
    memset(&ports[BANK_BASE], EXT_WBW_RAM, 5);
#endif
#ifdef SN76489_PORT
    ports[SN76489_PORT] = EXT_SN76489;
#endif
#if FEAT_TMS9918 && defined(TMS_BASE)
    uint8_t tms_port = tms_detect();
    if (tms_port != 1) {
        ports[tms_port] = EXT_TMS_RAM;
        ports[tms_port + 1] = EXT_TMS_REG;
    }
#endif
    iorq_assign(CTRL_PORT, CTRL_SEL);
#if FEAT_SIMH_FLOPPY
    iorq_assign(DISK_PORT, EMU_88DSK_STATUS);
#endif
#ifdef MSX_KEY_BASE
    iorq_assign(MSX_KEY_BASE, EMU_MSXKEY_COL);
#endif
    acia_init();
}

/** @brief Acquire the bus and execute the scheduled DMA callback. */
static NOINLINE void iorq_run_dma(void)
{
    if (bus_request())
        dma_function();
    else
        printf_P(PSTR("bus request timed out"));
    dma_function = NULL;
#if FEAT_TIMER_IRQ
    if (irq_sync_function)
        irq_sync_function();
#endif
    bus_release();
}

uint8_t iorq_dispatch()
{
#ifdef BENCHMARK
    bench_tick_t start = bench_dispatch_start();
#endif
    uint8_t devid = ports[ADDRLO_READ];
    uint8_t data; /* Preserve the cycle's value through DMA and bus handoff. */
    bool read = !GET_RD;
    if (read) {
        if (devid < EXT_UNKNOWN) {
            /* Internal read callback supplies the byte driven by the AVR. */
            device_read_fn read_func = pgm_read_ptr(&device_read[devid]);
            if (read_func != NULL) {
                /* The input pins can still show pull-ups just after DATA_OUTPUT. */
                data = read_func();
                DATA_WRITE(data);
                DATA_OUTPUT;
            } else {
                DATA_WRITE(UNASSIGNED_PORT_VALUE);
                _NOP();
                data = DATA_READ;
            }
        } else {
            // set pullups in case no external device drives the bus
            DATA_WRITE(UNASSIGNED_PORT_VALUE);
            /* Optional observer receives the external device's bus byte. */
            device_observe_fn observe_func = pgm_read_ptr(&device_observe[devid - EXT_UNKNOWN]);
            data = DATA_READ;
            if (observe_func != NULL)
                observe_func(data);
        }
    } else {
        data = DATA_READ;
        if (!GET_WR) {
            device_write_fn write_func = pgm_read_ptr(&device_write[devid]); /* Write handler or NULL. */
            if (write_func != NULL)
                write_func(data);
        }
    }
    if (!dma_function) {
#if FEAT_TIMER_IRQ
        if (irq_sync_function)
            irq_sync_function();
#endif
        BUSRQ_LO;
        while (GET_BUSACK)
            CLK_TOGGLE;
        DATA_INPUT;
        BUSRQ_HI;
    } else {
        iorq_run_dma();
    }
#ifdef BENCHMARK
    uint32_t elapsed = bench_dispatch_elapsed(start);
    bench_dispatch(devid, read, data, elapsed);
#endif
    return data;
}

uint8_t io_out(uint8_t addr, uint8_t value)
{
    if (GET_BUSACK)
        return 0;
    MREQ_HI;
    RD_HI;
    _delay_us(1);
    ADDRLO_WRITE(addr);
    DATA_WRITE(value);
    DATA_OUTPUT;
    IORQ_LO;
    WR_LO;
    _delay_us(1);
    WR_HI;
    _delay_us(1);
    IORQ_HI;
    DATA_INPUT;
    return 1;
}

uint8_t io_in(uint8_t addr)
{
    if (GET_BUSACK)
        return 0;
    MREQ_HI;
    WR_HI;
    _delay_us(1);
    ADDRLO_WRITE(addr);
    DATA_INPUT;
    IORQ_LO;
    RD_LO;
    _delay_us(1);
    uint8_t value = DATA_READ; /* Byte sampled while the read strobes are asserted. */
    RD_HI;
    IORQ_HI;
    return value;
}
