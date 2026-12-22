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
 * @brief Fixed Z80 I/O dispatch, peripheral survey, and DMA bus handoff.
 */

#include <avr/cpufunc.h>
#include <stdbool.h>
#include <stdio.h>
#include <util/delay.h>

#include "simh/floppy.h"
#include "emulation_config.h"
#if FEAT_MSX_KEY
#include "msxkey.h"
#endif
#if FEAT_SN76489
#include "sn76489.h"
#endif

#include "compiler.h"
#include "harvard.h"

#include "io.h"
#include "memory.h"
#if FEAT_TMS9918
#include "tms9918.h"
#endif
#include "simh/acia.h"
#include "simh/simh.h"
#include "simh/hdsk.h"
#include "simh/irq.h"
#include "control.h"
#include "dma.h"
#if FEAT_BENCHMARK
#include "../../include/benchmark.h"
#endif

_Static_assert(CTRL_BASE <= 0xfd, "CTRL_BASE block wraps 8-bit port space");
#if FEAT_SIMH_FLOPPY
_Static_assert(DISK_BASE <= 0xfd, "DISK_BASE block wraps 8-bit port space");
#endif
_Static_assert(ACIA_BASE <= 0xf8, "ACIA_BASE block wraps 8-bit port space");
#if FEAT_MSX_KEY
_Static_assert(MSX_KEY_BASE <= 0xfe, "MSX_KEY_BASE block wraps 8-bit port space");
#endif
_Static_assert((IOWAIT_RANGE) == IOWAIT_NONE || (IOWAIT_RANGE) == IOWAIT_00_3F ||
                   (IOWAIT_RANGE) == IOWAIT_40_7F || (IOWAIT_RANGE) == IOWAIT_80_BF ||
                   (IOWAIT_RANGE) == IOWAIT_C0_FF || (IOWAIT_RANGE) == IOWAIT_ALL,
               "IOWAIT_RANGE must be one of IOWAIT_NONE, IOWAIT_00_3F, IOWAIT_40_7F, IOWAIT_80_BF, IOWAIT_C0_FF, or IOWAIT_ALL");

_Static_assert((CTRL_BASE >> 6) == ((CTRL_BASE + 2) >> 6),
               "CTRL_BASE block crosses a 64-port J4 boundary");
#if FEAT_SIMH_FLOPPY
_Static_assert((DISK_BASE >> 6) == ((DISK_BASE + 2) >> 6),
               "DISK_BASE block crosses a 64-port J4 boundary");
#endif
_Static_assert((ACIA_BASE >> 6) == ((ACIA_BASE + 2 * ACIA_COUNT - 1) >> 6),
               "ACIA_BASE block crosses a 64-port J4 boundary");
#if FEAT_MSX_KEY
_Static_assert((MSX_KEY_BASE >> 6) == ((MSX_KEY_BASE + 1) >> 6),
               "MSX_KEY_BASE block crosses a 64-port J4 boundary");
#endif

/** @brief Enable startup J4 probing on Rev 5/6 only when compiled with IOWAIT_ALL. */
#define IOWAIT_AUTODETECT ((BOARD_REV == 5 || BOARD_REV == 6) && ((IOWAIT_RANGE) == IOWAIT_ALL))

#if !IOWAIT_AUTODETECT
/** @brief Compile-time active J4 quadrant bitmask. */
#define IOWAIT_ACTIVE_MASK ((uint8_t)(IOWAIT_RANGE))
/** @brief Compile-time test whether a software peripheral starting at port is enabled. */
#define IOWAIT_SW_ENABLED(port) (((IOWAIT_ACTIVE_MASK) & (uint8_t)(1u << ((port) >> 6))) != 0)
#else
/** @brief Detected J4 I/O wait quadrant bitmask (defaults to all ports). */
static uint8_t iowait_mask = IOWAIT_ALL;
/** @brief Expected upper two address bits (addr & 0xC0) when IOWAIT_NARROW is set. */
static uint8_t iowait_match;

/** @brief Store a detected J4 mask and configure the single-check fast path.
 * @param mask 4-bit A7:A6 quadrant bitmask.
 */
static void iowait_set_mask(uint8_t mask)
{
    iowait_mask = mask;
    switch (mask) {
    case IOWAIT_00_3F: iowait_match = 0x00; IOWAIT_NARROW_SET(); break;
    case IOWAIT_40_7F: iowait_match = 0x40; IOWAIT_NARROW_SET(); break;
    case IOWAIT_80_BF: iowait_match = 0x80; IOWAIT_NARROW_SET(); break;
    case IOWAIT_C0_FF: iowait_match = 0xc0; IOWAIT_NARROW_SET(); break;
    case IOWAIT_NONE:  iowait_match = 0xff; IOWAIT_NARROW_SET(); break;
    default:           iowait_mask = IOWAIT_ALL; IOWAIT_NARROW_CLEAR(); break;
    }
}

/** @brief Probe the J4 I/O wait jumper on Rev 5/6 with CLK stopped.
 * @return 4-bit A7:A6 quadrant bitmask, or IOWAIT_ALL if probing is unsafe.
 */
static uint8_t iowait_detect(void)
{
    clk_stop();
    IOMR_HI;
    RDWR_HI;
    MWAIT_LO;
    BUSRQ_HI;
    _delay_us(2);
    if (GET_BUSACK || !GET_WAIT) {
        BUSRQ_LO;
        return IOWAIT_ALL;
    }
    uint8_t mask = 0;
    IORQ_LO;
    for (uint8_t bit = 1, addr = 0; bit < 0x10; bit <<= 1, addr += 0x40) {
        ADDRLO_WRITE(addr);
        _delay_us(10);
        if (!GET_WAIT)
            mask |= bit;
    }
    IORQ_HI;
    BUSRQ_LO;
    return mask;
}

/** @brief Runtime active J4 quadrant bitmask. */
#define IOWAIT_ACTIVE_MASK iowait_mask
/** @brief Autodetect builds gate all internal ports once at iorq_dispatch() entry. */
#define IOWAIT_SW_ENABLED(port) 1
#endif

/** @brief Return whether port falls inside a quadrant enabled in the active J4 mask.
 * @param port I/O port address (0-255).
 * @return True when the port's quadrant is waited.
 */
static inline bool iowait_port_enabled(uint8_t port)
{
    return (IOWAIT_ACTIVE_MASK & (uint8_t)(1u << (port >> 6))) != 0;
}

bool iorq_port_enabled(uint8_t port)
{
    return iowait_port_enabled(port);
}

void (*dma_function)(void) = NULL;
#ifndef __AVR__
uint8_t dma_pending;
uint8_t iowait_narrow;
#endif
#if FEAT_SIMH_PSEUDO
void (*irq_sync_function)(void) = NULL;
#endif
uint8_t iorq_last_data;

/** @brief Byte sampled from an undriven port through the data bus pull-ups. */
#define UNASSIGNED_PORT_VALUE 0xff

/** @brief Return the larger of two constant port numbers. */
#define MAX_PORT(a, b) ((a) > (b) ? (a) : (b))

#if FEAT_SIMH_FLOPPY
/** @brief Highest port occupied by core internal software peripherals (excluding MSX keyboard). */
#define INTERNAL_PORT_MAX MAX_PORT(MAX_PORT(CTRL_BASE + 2, ACIA_BASE + 2 * ACIA_COUNT - 1), DISK_BASE + 2)
#else
/** @brief Highest port occupied by core internal software peripherals (excluding MSX keyboard). */
#define INTERNAL_PORT_MAX MAX_PORT(CTRL_BASE + 2, ACIA_BASE + 2 * ACIA_COUNT - 1)
#endif

#if FEAT_TMS9918
/** @brief Detected TMS9918A control/status port, or FFh when no VDP responded. */
static uint8_t tms_reg_port = 0xff;
#endif

/** @brief Mark one bit in a 256-port bitmap.
 * @param map 32-byte bitmap indexed by low address byte.
 * @param port Port address (0–255).
 */
static inline void portmap_set(uint8_t map[32], uint8_t port)
{
    map[port >> 3] |= (uint8_t)(1u << (port & 7));
}

/** @brief Clear one bit in a 256-port bitmap.
 * @param map 32-byte bitmap indexed by low address byte.
 * @param port Port address (0–255).
 */
static inline void portmap_clear(uint8_t map[32], uint8_t port)
{
    map[port >> 3] &= (uint8_t)~(1u << (port & 7));
}

/** @brief Test one bit in a 256-port bitmap.
 * @param map 32-byte bitmap indexed by low address byte.
 * @param port Port address (0–255).
 * @return True when the bit is set.
 */
static NOINLINE bool portmap_test(const uint8_t map[32], uint8_t port)
{
    return (map[port >> 3] & (uint8_t)(1u << (port & 7))) != 0;
}

/** @brief Print a single port or inclusive range with an optional flash suffix.
 * @param start First port address.
 * @param end Last port address (equal to start for a single port).
 * @param name Label string in AVR program memory.
 * @param suffix Optional flash suffix, or NULL for none.
 */
static NOINLINE void print_entry(uint8_t start, uint8_t end, PGM_P name, PGM_P suffix)
{
    if (!suffix)
        suffix = PSTR("");
    if (end > start)
        printf_P(PSTR("  %02X-%02X %S%S\n"), start, end, name, suffix);
    else
        printf_P(PSTR("  %02X    %S%S\n"), start, name, suffix);
}

/** @brief Print a software peripheral range, marking it disabled when J4 excludes it.
 * @param start First port address.
 * @param end Last port address.
 * @param name Label string in AVR program memory.
 */
static void print_sw_entry(uint8_t start, uint8_t end, PGM_P name)
{
    print_entry(start, end, name, iowait_port_enabled(start) ? NULL : PSTR(" (disabled)"));
}

/** @brief Standard J4 jumper labels stored in flash to avoid SRAM switch tables. */
typedef struct {
    uint8_t mask;  /**< 4-bit A7:A6 quadrant bitmask. */
    char label[6]; /**< Display label for the jumper position. */
} iowait_label_t;

/** @brief Lookup table mapping standard J4 jumper masks to flash labels. */
static const iowait_label_t iowait_labels[] PROGMEM = {
    { IOWAIT_NONE,  "none" },
    { IOWAIT_00_3F, "00-3F" },
    { IOWAIT_40_7F, "40-7F" },
    { IOWAIT_80_BF, "80-BF" },
    { IOWAIT_C0_FF, "C0-FF" },
    { IOWAIT_ALL,   "00-FF" },
};

/** @brief Return the display label for a standard J4 jumper bitmask.
 * @param mask 4-bit A7:A6 quadrant bitmask.
 * @return Flash string label (defaults to "00-FF" for unrecognized masks).
 */
static PGM_P iowait_name(uint8_t mask)
{
    for (uint8_t i = 0; i < sizeof iowait_labels / sizeof iowait_labels[0]; i++) {
        if (pgm_read_byte(&iowait_labels[i].mask) == mask)
            return iowait_labels[i].label;
    }
    return iowait_labels[5].label;
}

#ifdef IOX_SPI_MASKS
/** @brief Stringify a macro expansion, including comma-separated lists. */
#define SURVEY_STR_(...) #__VA_ARGS__
/** @brief Expand and stringify a compile-time option macro. */
#define SURVEY_STR(...) SURVEY_STR_(__VA_ARGS__)
#endif

void iorq_survey(void)
{
    printf_P(PSTR("Board: z80ctrl REV%u"
#ifdef F_CPU
                  " (%lu MHz)"
#endif
#ifdef GITVERSION
                  " " GITVERSION
#endif
                  "\n"),
             (unsigned)BOARD_REV
#ifdef F_CPU
             , (unsigned long)(F_CPU / 1000000UL)
#endif
             );
#ifdef IOX_SPI_MASKS
    printf_P(PSTR("IOX SPI masks: %S\n"), PSTR(SURVEY_STR(IOX_SPI_MASKS)));
#endif
    PGM_P mem_name = PSTR("none");
    if (mem_type == MEM_512K_RAM)
        mem_name = PSTR("512K RAM (banked)");
    else if (mem_type == MEM_512K_ROM_RAM)
        mem_name = PSTR("512K ROM/RAM (banked)");
    else if (mem_type == MEM_64K)
        mem_name = PSTR("64K RAM (unbanked)");
    printf_P(PSTR("Memory: %S\n"), mem_name);
    printf_P(PSTR("I/O wait: %S\n"), iowait_name(IOWAIT_ACTIVE_MASK));

    puts_P(PSTR("Software peripherals:"));
    for (uint16_t p = 0; p < 256;) {
        if (p == CTRL_BASE) {
            print_sw_entry(CTRL_BASE, CTRL_BASE + 2, PSTR("z80ctrl"));
            p += 3;
#if FEAT_SIMH_FLOPPY
        } else if (p == DISK_BASE) {
            print_sw_entry(DISK_BASE, DISK_BASE + 2, PSTR("floppy"));
            p += 3;
#endif
#if FEAT_SIMH_PSEUDO
        } else if (p == SIMH_PORT) {
            print_sw_entry(SIMH_PORT, SIMH_PORT, PSTR("simh"));
            p++;
#endif
#if FEAT_SIMH_HDSK
        } else if (p == SIMH_HDSK_PORT) {
            print_sw_entry(SIMH_HDSK_PORT, SIMH_HDSK_PORT, PSTR("hdsk"));
            p++;
#endif
        } else if (p >= ACIA_BASE && p < ACIA_BASE + 2 * ACIA_COUNT && ((p - ACIA_BASE) & 1) == 0) {
            uint8_t unit = (uint8_t)((p - ACIA_BASE) >> 1);
            PGM_P state = !iowait_port_enabled(ACIA_BASE) ? PSTR(" (disabled)")
                        : acia_attached(unit)             ? PSTR("")
                                                          : PSTR(" (unattached)");
            printf_P(PSTR("  %02X-%02X acia%u%S\n"), (unsigned)p, (unsigned)(p + 1),
                     (unsigned)unit, state);
            p += 2;
#if FEAT_MSX_KEY
        } else if (p == MSX_KEY_BASE) {
            print_sw_entry(MSX_KEY_BASE, MSX_KEY_BASE + 1, PSTR("msxkey"));
            p += 2;
#endif
        } else {
            p++;
        }
    }

    uint8_t detected[32] = { 0 };
    if (!GET_BUSACK) {
        clk_run();
        DATA_INPUT;
        DATA_WRITE(UNASSIGNED_PORT_VALUE); // set pullups
        IORQ_LO;
        for (uint16_t i = 0; i <= 0xff; i++) {
            ADDRLO_WRITE((uint8_t)i);
            RD_LO;
            _delay_us(10);
            if (DATA_READ != UNASSIGNED_PORT_VALUE)
                portmap_set(detected, (uint8_t)i);
            RD_HI;
            _delay_us(10);
        }
        IORQ_HI;
        DATA_WRITE(0);
        clk_stop();
    }

    // Hide ports reported as known hardware so they are not duplicated as extern.
#if FEAT_BANKING
    if (mem_type == MEM_512K_RAM) {
        portmap_clear(detected, MEM_BANK_BASE);
    } else if (mem_type == MEM_512K_ROM_RAM) {
        for (uint8_t i = 0; i < 5; i++)
            portmap_clear(detected, MEM_BANK_BASE + i);
    }
#endif
#if FEAT_TMS9918
    if (tms_reg_port != 0xff) {
        portmap_clear(detected, (uint8_t)(tms_reg_port - 1));
        portmap_clear(detected, tms_reg_port);
    }
#endif
#if FEAT_SN76489
    portmap_clear(detected, SN76489_PORT);
#endif

    puts_P(PSTR("Hardware peripherals:"));
    bool any = false;
    for (uint16_t p = 0; p < 256;) {
#if FEAT_BANKING
        if (mem_type == MEM_512K_RAM && p == MEM_BANK_BASE) {
            print_entry(MEM_BANK_BASE, MEM_BANK_BASE, PSTR("512k ram"), NULL);
            any = true;
            p++;
            continue;
        }
        if (mem_type == MEM_512K_ROM_RAM && p == MEM_BANK_BASE) {
            print_entry(MEM_BANK_BASE, MEM_BANK_BASE + 4, PSTR("512k rom/ram"), NULL);
            any = true;
            p += 5;
            continue;
        }
#endif
#if FEAT_TMS9918
        if (tms_reg_port != 0xff && p == (uint16_t)(tms_reg_port - 1)) {
            print_entry((uint8_t)(tms_reg_port - 1), tms_reg_port, PSTR("tms9918"), NULL);
            any = true;
            p += 2;
            continue;
        }
#endif
#if FEAT_SN76489
        if (p == SN76489_PORT) {
            print_entry(SN76489_PORT, SN76489_PORT, PSTR("sn76489"), NULL);
            any = true;
            p++;
            continue;
        }
#endif
        if (portmap_test(detected, (uint8_t)p)) {
            uint16_t start = p;
            do {
                p++;
            } while (p < 256 && portmap_test(detected, (uint8_t)p));
            print_entry((uint8_t)start, (uint8_t)(p - 1), PSTR("extern"), NULL);
            any = true;
        } else {
            p++;
        }
    }
    if (!any)
        puts_P(PSTR("  none"));
}

void iorq_init(void)
{
    DMA_PENDING_CLEAR();
    if (GET_BUSACK) {
#if IOWAIT_AUTODETECT
        iowait_set_mask(IOWAIT_ALL);
#endif
        return;
    }

#if IOWAIT_AUTODETECT
    iowait_set_mask(iowait_detect());
#endif
#if FEAT_TMS9918
    uint8_t tms_port = tms_detect();
    tms_reg_port = tms_port != 1 ? (uint8_t)(tms_port + 1) : 0xff;
#endif
    acia_init();
}

/** @brief Synchronize the guest timer interrupt line when timer IRQs are enabled. */
static inline void sync_timer_irq(void)
{
#if FEAT_SIMH_PSEUDO
    if (!simh_irq_busy)
        return;
    if (irq_sync_function)
        irq_sync_function();
#endif
}

/** @brief Acquire the bus and execute the scheduled DMA callback. */
static NOINLINE void iorq_run_dma(void)
{
    if (bus_request())
        dma_function();
    else
        printf_P(PSTR("bus request timed out"));
    dma_function = NULL;
    DMA_PENDING_CLEAR();
    sync_timer_irq();
    bus_release();
}

/** @brief Match a software peripheral condition when its quadrant is enabled. */
#define SW_PORT(base, cond) (IOWAIT_SW_ENABLED(base) && (cond))
/** @brief Match an enabled emulated ACIA register address. */
#define SW_ACIA_MATCH(addr) \
    (IOWAIT_SW_ENABLED(ACIA_BASE) && (uint8_t)((addr) - ACIA_BASE) < 2 * ACIA_COUNT)

#if FEAT_SIMH_FLOPPY
/** @brief Match an enabled Altair 88-DISK controller port. */
#define SW_FLOPPY_MATCH(addr) \
    (IOWAIT_SW_ENABLED(DISK_BASE) && (uint8_t)((addr) - DISK_BASE) < 3)
/** @brief Read an Altair 88-DISK controller port out of line so iorq_dispatch() avoids register spills.
 * @param addr Port address in DISK_BASE..DISK_BASE+2.
 * @return Byte supplied to the active Z80 I/O read.
 */
static NOINLINE uint8_t iorq_read_floppy(uint8_t addr)
{
    if (addr == DISK_BASE)
        return simh_floppy_status();
    if (addr == DISK_BASE + 1)
        return simh_floppy_sector();
    return simh_floppy_read();
}
/** @brief Write an Altair 88-DISK controller port out of line so iorq_dispatch() avoids register spills.
 * @param addr Port address in DISK_BASE..DISK_BASE+2.
 * @param data Byte sampled from the Z80 data bus.
 */
static NOINLINE void iorq_write_floppy(uint8_t addr, uint8_t data)
{
    if (addr == DISK_BASE)
        simh_floppy_select(data);
    else if (addr == DISK_BASE + 1)
        simh_floppy_control(data);
    else
        simh_floppy_write(data);
}
#else
/** @brief Altair 88-DISK controller disabled at build time. */
#define SW_FLOPPY_MATCH(addr) 0
/** @brief Stub for disabled Altair 88-DISK reads.
 * @param addr Ignored port address.
 * @return Unassigned bus value.
 */
static inline uint8_t iorq_read_floppy(uint8_t addr) { (void)addr; return UNASSIGNED_PORT_VALUE; }
/** @brief Stub for disabled Altair 88-DISK writes.
 * @param addr Ignored port address.
 * @param data Ignored data byte.
 */
static inline void iorq_write_floppy(uint8_t addr, uint8_t data) { (void)addr; (void)data; }
#endif

#if FEAT_MSX_KEY
/** @brief Match an enabled MSX keyboard matrix read port. */
#define SW_MSX_READ(addr) (IOWAIT_SW_ENABLED(MSX_KEY_BASE) && (addr) == MSX_KEY_BASE)
/** @brief Match an enabled MSX keyboard row-select port above INTERNAL_PORT_MAX. */
#define SW_MSX_WRITE_HI(addr) \
    ((MSX_KEY_BASE + 1 > INTERNAL_PORT_MAX) && IOWAIT_SW_ENABLED(MSX_KEY_BASE) && (addr) == MSX_KEY_BASE + 1)
/** @brief Match an enabled MSX keyboard row-select port at or below INTERNAL_PORT_MAX. */
#define SW_MSX_WRITE_LO(addr) \
    ((MSX_KEY_BASE + 1 <= INTERNAL_PORT_MAX) && IOWAIT_SW_ENABLED(MSX_KEY_BASE) && (addr) == MSX_KEY_BASE + 1)
#else
/** @brief MSX keyboard disabled at build time. */
#define SW_MSX_READ(addr) 0
/** @brief MSX keyboard disabled at build time. */
#define SW_MSX_WRITE_HI(addr) 0
/** @brief MSX keyboard disabled at build time. */
#define SW_MSX_WRITE_LO(addr) 0
/** @brief Stub for disabled MSX keyboard reads.
 * @return Unassigned bus value.
 */
static inline uint8_t msxkey_scanrow(void) { return UNASSIGNED_PORT_VALUE; }
/** @brief Stub for disabled MSX keyboard writes.
 * @param row Ignored row value.
 */
static inline void msxkey_setrow(uint8_t row) { (void)row; }
#endif

#if IOWAIT_AUTODETECT
/** @brief Jump to a cold J4 range check when runtime narrowing is active. */
#define IOWAIT_NARROW_BRANCH(label) \
    do { if (IOWAIT_NARROW_GET()) goto label; } while (0)
/** @brief Target label for returning from a cold J4 range check. */
#define IOWAIT_DISPATCH_LABEL(name) name:
/** @brief Cold J4 range checks placed after return so IOWAIT_ALL falls through in 2 cycles. */
#define IOWAIT_COLD_CHECKS(addr) \
    narrow_read: \
        if (((addr) & 0xc0) != iowait_match) \
            goto external_read; \
        goto dispatch_read; \
    narrow_write: \
        if (((addr) & 0xc0) != iowait_match) \
            goto external_write; \
        goto dispatch_write;
#else
/** @brief Compile-time builds filter out-of-range ports statically. */
#define IOWAIT_NARROW_BRANCH(label) ((void)0)
/** @brief Unused label stub for compile-time J4 builds. */
#define IOWAIT_DISPATCH_LABEL(name)
/** @brief Unused cold-check stub for compile-time J4 builds. */
#define IOWAIT_COLD_CHECKS(addr)
#endif

/** @brief Passively record a TMS9918A status read when video support is enabled.
 * @param addr Port address of the active read cycle.
 * @param data Byte sampled from the data bus.
 */
static inline void observe_tms_read(uint8_t addr, uint8_t data)
{
#if FEAT_TMS9918
    if (addr == tms_reg_port)
        tms_save_status(data);
#else
    (void)addr;
    (void)data;
#endif
}

/** @brief Passively record a TMS9918A register write when video support is enabled.
 * @param addr Port address of the active write cycle.
 * @param data Byte sampled from the data bus.
 */
static inline void observe_tms_write(uint8_t addr, uint8_t data)
{
#if FEAT_TMS9918
    if (addr == tms_reg_port)
        tms_save_reg(data);
#else
    (void)addr;
    (void)data;
#endif
}

#if FEAT_BENCHMARK
/** @brief Capture the entry timestamp for dispatch benchmarking. */
#define BENCH_DISPATCH_BEGIN() bench_tick_t start = bench_dispatch_start()
/** @brief Record the elapsed dispatch time and cycle details. */
#define BENCH_DISPATCH_END(addr, read, data) \
    bench_dispatch((addr), (read), (data), bench_dispatch_elapsed(start))
#else
/** @brief No-op when dispatch benchmarking is disabled. */
#define BENCH_DISPATCH_BEGIN() ((void)0)
/** @brief No-op when dispatch benchmarking is disabled. */
#define BENCH_DISPATCH_END(addr, read, data) ((void)0)
#endif

#if FEAT_SIMH_PSEUDO
/** @brief Drive the SIMH vector during an interrupt acknowledge cycle. */
static NOINLINE void iorq_simh_ack(void)
{
    uint8_t vector;
    if (simh_irq_ack(&vector)) {
        DATA_WRITE(vector);
        DATA_OUTPUT;
        iorq_last_data = vector;
    }
}
#endif

void iorq_dispatch(void)
{
    BENCH_DISPATCH_BEGIN();
    uint8_t addr = ADDRLO_READ;
    bool read = !GET_RD;

    if (read) {
        uint8_t data;
        IOWAIT_NARROW_BRANCH(narrow_read);
        IOWAIT_DISPATCH_LABEL(dispatch_read)

        if (SW_PORT(CTRL_BASE, addr == CTRL_BASE)) {
            data = control_sel_read();
        } else if (SW_PORT(CTRL_BASE, addr == CTRL_BASE + 2)) {
            data = dma_probe();
        } else if (SW_FLOPPY_MATCH(addr)) {
            data = iorq_read_floppy(addr);
        } else if (SW_ACIA_MATCH(addr)) {
            uint8_t off = (uint8_t)(addr - ACIA_BASE);
            uint8_t unit = off >> 1;
            if (!acia_attached(unit))
                goto external_read;
            data = (off & 1) ? acia_read(unit) : acia_status(unit);
        } else if (SW_PORT(CTRL_BASE, addr == CTRL_BASE + 1)) {
            data = control_dat_read();
#if FEAT_SIMH_HDSK
        } else if (SW_PORT(SIMH_HDSK_PORT, addr == SIMH_HDSK_PORT)) {
            data = simh_hdsk_read();
#endif
#if FEAT_SIMH_PSEUDO
        } else if (SW_PORT(SIMH_PORT, addr == SIMH_PORT)) {
            data = simh_read();
#endif
        } else if (SW_MSX_READ(addr)) {
            data = msxkey_scanrow();
        } else {
        external_read:
            // set pullups in case no external device drives the bus
            DATA_WRITE(UNASSIGNED_PORT_VALUE);
            _NOP();
            data = DATA_READ;
            iorq_last_data = data;
            observe_tms_read(addr, data);
            goto finish_bus;
        }
        /* The input pins can still show pull-ups just after DATA_OUTPUT. */
        DATA_WRITE(data);
        DATA_OUTPUT;
        iorq_last_data = data;
    } else {
        uint8_t data = DATA_READ;
        iorq_last_data = data;
        if (!GET_WR) {
            IOWAIT_NARROW_BRANCH(narrow_write);
            IOWAIT_DISPATCH_LABEL(dispatch_write)

#if FEAT_SIMH_PSEUDO && SIMH_PORT <= INTERNAL_PORT_MAX
            if (SW_PORT(SIMH_PORT, addr == SIMH_PORT)) {
                simh_write(data);
            } else
#endif
#if FEAT_SIMH_HDSK && SIMH_HDSK_PORT <= INTERNAL_PORT_MAX
            if (SW_PORT(SIMH_HDSK_PORT, addr == SIMH_HDSK_PORT)) {
                simh_hdsk_write(data);
            } else
#endif
            if (addr > INTERNAL_PORT_MAX) {
#if FEAT_SIMH_HDSK && SIMH_HDSK_PORT > INTERNAL_PORT_MAX
                if (SW_PORT(SIMH_HDSK_PORT, addr == SIMH_HDSK_PORT))
                    simh_hdsk_write(data);
                else
#endif
#if FEAT_SIMH_PSEUDO && SIMH_PORT > INTERNAL_PORT_MAX
                if (SW_PORT(SIMH_PORT, addr == SIMH_PORT))
                    simh_write(data);
                else
#endif
                if (SW_MSX_WRITE_HI(addr))
                    msxkey_setrow(data);
                else
                    goto external_write;
            } else if (SW_PORT(CTRL_BASE, addr == CTRL_BASE)) {
                control_sel_write(data);
            } else if (SW_PORT(CTRL_BASE, addr == CTRL_BASE + 2)) {
                dma_command(data);
            } else if (SW_FLOPPY_MATCH(addr)) {
                iorq_write_floppy(addr, data);
            } else if (SW_ACIA_MATCH(addr)) {
                uint8_t off = (uint8_t)(addr - ACIA_BASE);
                uint8_t unit = off >> 1;
                if (!acia_attached(unit))
                    goto external_write;
                if (off & 1)
                    acia_write(unit, data);
                else
                    acia_control(unit, data);
            } else if (SW_PORT(CTRL_BASE, addr == CTRL_BASE + 1)) {
                control_dat_write(data);
            } else if (SW_MSX_WRITE_LO(addr)) {
                msxkey_setrow(data);
            } else {
            external_write:
                observe_tms_write(addr, data);
            }
        }
#if FEAT_SIMH_PSEUDO
        else if (simh_irq_pending() && !(CTRLX_READ & (M1 | IORQ))) {
            /* Interrupt acknowledge has /M1 and /IORQ low, with neither
             * data strobe asserted. Drive the vector through the WAIT cycle. */
            iorq_simh_ack();
        }
#endif
    }

finish_bus:
    if (!DMA_PENDING_GET()) {
        sync_timer_irq();
        BUSRQ_LO;
        while (GET_BUSACK)
            CLK_TOGGLE;
        DATA_INPUT;
        BUSRQ_HI;
    } else {
        iorq_run_dma();
    }
    BENCH_DISPATCH_END(addr, read, iorq_last_data);
    return;

    IOWAIT_COLD_CHECKS(addr)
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
