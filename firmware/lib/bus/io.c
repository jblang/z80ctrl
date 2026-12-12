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

#include <stdio.h>
#include <util/delay.h>

#include "floppy.h"
#ifdef MSX_KEY_BASE
#include "msxkey.h"
#endif

#include "harvard.h"
#include "strutil.h"

#include "io.h"
#if FEAT_TMS9918 && defined(TMS_BASE)
#include "tms9918.h"
#endif
#include "channel.h"
#include "dma.h"

void (*dma_function)(void) = NULL;
void (*irq_sync_function)(void) = NULL;

/** @brief Device ID selected by each low address byte on a guest write. */
static uint8_t write_port[256];
/** @brief Device ID selected by each low address byte on a guest read. */
static uint8_t read_port[256];

/** @brief Byte sampled from an undriven port through the data bus pull-ups. */
#define UNASSIGNED_PORT_VALUE 0xff

/** @def IO_INT
 * @brief Emit the field for an AVR-handled device in the current dispatch table.
 * In include order, the expansions emit names, descriptions, read
 * callbacks, an empty external observer entry, and write callbacks.
 */
/** @def IO_EXT
 * @brief Emit the field for a device that drives its own read result.
 * In include order, the expansions emit names, descriptions, an empty
 * internal read entry, external read observers, and write callbacks.
 */

/** @brief Packed device names in AVR flash, indexed by device ID. */
const char device_name[] PROGMEM =
#define IO_INT(id, name, desc, read_fn, write_fn) name "\0"
#define IO_EXT(id, name, desc, observe_fn, write_fn) name "\0"
#include "io_devices.h"
#undef IO_INT
#undef IO_EXT
    "invalid";

/** @brief Packed display descriptions in AVR flash, indexed by device ID. */
const char device_description[] PROGMEM =
#define IO_INT(id, name, desc, read_fn, write_fn) desc "\0"
#define IO_EXT(id, name, desc, observe_fn, write_fn) desc "\0"
#include "io_devices.h"
#undef IO_INT
#undef IO_EXT
    "Invalid device";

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
#define IO_INT(id, name, desc, read_fn, write_fn) read_fn,
#define IO_EXT(id, name, desc, observe_fn, write_fn)
#include "io_devices.h"
#undef IO_INT
#undef IO_EXT
};
_Static_assert(sizeof device_read / sizeof device_read[0] == EXT_UNKNOWN, "device_read count");

/** @brief External read observers indexed by device ID minus EXT_UNKNOWN. */
static device_observe_fn const device_observe[] PROGMEM = {
#define IO_INT(id, name, desc, read_fn, write_fn)
#define IO_EXT(id, name, desc, observe_fn, write_fn) observe_fn,
#include "io_devices.h"
#undef IO_INT
#undef IO_EXT
    NULL
};
_Static_assert(sizeof device_observe / sizeof device_observe[0] == DEV_INVALID - EXT_UNKNOWN + 1, "device_observe count");

/** @brief Write callbacks for all device IDs, with NULL where writes are ignored. */
static device_write_fn const device_write[] PROGMEM = {
#define IO_INT(id, name, desc, read_fn, write_fn) write_fn,
#define IO_EXT(id, name, desc, observe_fn, write_fn) write_fn,
#include "io_devices.h"
#undef IO_INT
#undef IO_EXT
    NULL
};
_Static_assert(sizeof device_write / sizeof device_write[0] == DEV_INVALID + 1, "device_write count");

/** @brief Print one contiguous range of identical assignments.
 * @param start First port in the range.
 * @param end Last port in the range, inclusive.
 * @param mode Read/write label in AVR flash.
 * @param devid Device whose name and description are printed.
 */
static void print_port_line(uint16_t start, uint16_t end, PGM_P mode, uint8_t devid)
{
    if (start != end)
        printf_P(PSTR("%02X-"), start);
    else
        printf_P(PSTR("   "));
    printf_P(PSTR("%02X %S %-8S %S\n"), end, mode,
        skip_strings(device_name, devid),
        skip_strings(device_description, devid));
}

void iorq_list()
{
    /* start marks the first port of the current run, and i walks both maps. */
    uint16_t start = 0;
    for (uint16_t i = 0; i <= 0xff; i++) {
        if (i == 0 || write_port[start] != write_port[i] || read_port[start] != read_port[i])
            start = i;
        if (write_port[i] != DEV_UNASSIGNED || read_port[i] != DEV_UNASSIGNED) {
            if (i == 255 || write_port[i + 1] != write_port[i] || read_port[i + 1] != read_port[i]) {
                if (read_port[i] == write_port[i]) {
                    print_port_line(start, i, PSTR("RW"), read_port[i]);
                } else {
                    if (read_port[i] != DEV_UNASSIGNED)
                        print_port_line(start, i, PSTR("R "), read_port[i]);
                    if (write_port[i] != DEV_UNASSIGNED)
                        print_port_line(start, i, PSTR(" W"), write_port[i]);
                }
            }
        }
    }
}

uint8_t iorq_deviceid(char* name)
{
    int8_t id = find_pgm_string(name, device_name, DEV_INVALID); /* Flash name index or -1. */
    return id < 0 ? DEV_INVALID : (uint8_t)id;
}

uint8_t iorq_assign(uint8_t port, device_mode mode, device_type device)
{
    if (mode & IORQ_READ) {
        // Don't assign of internal device to port owned by external device
        if (read_port[port] >= EXT_UNKNOWN && device < EXT_UNKNOWN)
            return read_port[port];
        read_port[port] = device;
    }
    if (mode & IORQ_WRITE) {
        write_port[port] = device;
    }
    return device;
}

bool iorq_port_protected(uint8_t port)
{
    return read_port[port] >= EXT_UNKNOWN || write_port[port] >= EXT_UNKNOWN ||
           read_port[port] == Z80CTRL_DMA || write_port[port] == Z80CTRL_DMA;
}

bool iorq_port_has_device(uint8_t port, device_type device)
{
    return read_port[port] == device || write_port[port] == device;
}

bool iorq_port_available(uint8_t port, device_type device)
{
    if (iorq_port_protected(port))
        return false;
    return (read_port[port] == DEV_UNASSIGNED || read_port[port] == device) &&
           (write_port[port] == DEV_UNASSIGNED || write_port[port] == device);
}

int16_t iorq_find_device(device_type device)
{
    /* i scans upward so the first match is the lowest port number. */
    for (uint16_t i = 0; i <= 0xff; i++) {
        if (read_port[i] == device || write_port[i] == device)
            return (int16_t)i;
    }
    return -1;
}

void iorq_unassign_device_port(uint8_t port, device_type device)
{
    if (read_port[port] == device)
        read_port[port] = DEV_UNASSIGNED;
    if (write_port[port] == device)
        write_port[port] = DEV_UNASSIGNED;
}

void iorq_unassign_device(device_type device)
{
    /* i covers the entire eight-bit port range without wrapping. */
    for (uint16_t i = 0; i <= 0xff; i++)
        iorq_unassign_device_port((uint8_t)i, device);
}

/** @brief Packed default mappings as alternating port numbers and device IDs.
 * Includes legacy Altair aliases and optional keyboard ports.
 */
const uint8_t default_ports[] PROGMEM = {
    0x00, Z80CTRL_CTL0,
    0x01, Z80CTRL_DAT0,
    0x02, Z80CTRL_CTL1,
    0x03, Z80CTRL_DAT1,
    0x04, Z80CTRL_CTL2,
    0x05, Z80CTRL_DAT2,

    0x07, Z80CTRL_DMA,
#if FEAT_SIMH_FLOPPY
    0x08, EMU_88DSK_STATUS,
    0x09, EMU_88DSK_CONTROL,
    0x0A, EMU_88DSK_DATA,

    0x10, Z80CTRL_CTL0,
    0x11, Z80CTRL_DAT0,
    0x12, Z80CTRL_CTL1,
    0x13, Z80CTRL_DAT1,
#endif

#ifdef MSX_KEY_BASE
    0xA9, EMU_MSXKEY_COL,
    0xAA, EMU_MSXKEY_ROW
#endif
};

/** @brief Byte count of the packed default table, two bytes per entry. */
#define NUM_DEFAULTS (sizeof(default_ports) / sizeof(uint8_t))

void iorq_restore_defaults(void)
{
    /* i indexes the first byte of each pair. port and device are the
     * decoded address and ID. Legacy 88-2SIO status aliases stay read-only. */
    for (uint16_t i = 0; i < NUM_DEFAULTS; i += 2) {
        uint8_t port = pgm_read_byte(&default_ports[i]);
        uint8_t device = pgm_read_byte(&default_ports[i + 1]);
        if (read_port[port] == DEV_UNASSIGNED && write_port[port] == DEV_UNASSIGNED) {
            read_port[port] = device;
            if (!FEAT_SIMH_FLOPPY || (port != 0x10 && port != 0x12))
                write_port[port] = device;
        }
    }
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
        if (DATA_READ != UNASSIGNED_PORT_VALUE) {
            read_port[i] = EXT_UNKNOWN;
            write_port[i] = EXT_UNKNOWN;
        } else {
            read_port[i] = DEV_UNASSIGNED;
            write_port[i] = DEV_UNASSIGNED;
        }
        RD_HI;
        _delay_us(10);
    }
    IORQ_HI;
    clk_stop();

    channel_init();
    iorq_restore_defaults();

#if FEAT_TMS9918 && defined(TMS_BASE)
    uint8_t tms_port = tms_detect(); /* Video RAM port, or the sentinel 1 for no device. */
    if (tms_port != 1) {
        read_port[tms_port] = EXT_TMS_RAM;
        write_port[tms_port] = EXT_TMS_RAM;
        read_port[tms_port + 1] = EXT_TMS_REG;
        write_port[tms_port + 1] = EXT_TMS_REG;
    }
#endif
}

uint8_t iorq_dispatch()
{
    if (!GET_RD) {
        // set pullups in case no device is present
        DATA_WRITE(UNASSIGNED_PORT_VALUE);
        uint8_t devid = read_port[ADDRLO_READ]; /* Device selected by the active read. */
        if (devid < EXT_UNKNOWN) {
            /* Internal read callback supplies the byte driven by the AVR. */
            device_read_fn read_func = pgm_read_ptr(&device_read[devid]);
            if (read_func != NULL) {
                DATA_WRITE(read_func());
                DATA_OUTPUT;
            }
        } else {
            /* Optional observer receives the external device's bus byte. */
            device_observe_fn observe_func = pgm_read_ptr(&device_observe[devid - EXT_UNKNOWN]);
            if (observe_func != NULL)
                observe_func(DATA_READ);
        }
    } else if (!GET_WR) {
        uint8_t devid = write_port[ADDRLO_READ]; /* Device selected by the active write. */
        device_write_fn write_func = pgm_read_ptr(&device_write[devid]); /* Write handler or NULL. */
        if (write_func != NULL) {
            write_func(DATA_READ);
        }
    }
    uint8_t data = DATA_READ; /* Preserve the cycle's value through DMA and bus handoff. */
    if (dma_function) {
        if (bus_request())
            dma_function();
        else
            printf_P(PSTR("bus request timed out"));
        dma_function = NULL;
        if (irq_sync_function)
            irq_sync_function();
        bus_release();
    } else {
        if (irq_sync_function)
            irq_sync_function();
        BUSRQ_LO;
        while (GET_BUSACK)
            CLK_TOGGLE;
        DATA_INPUT;
        BUSRQ_HI;
    }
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
