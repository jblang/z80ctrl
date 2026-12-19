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
 * @brief Z80 execution loops, guest cleanup, and breakpoint handling.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "disasm.h"
#include "harvard.h"
#include "strutil.h"

#include "bus.h"
#include "compiler.h"
#include "io.h"
#include "memory.h"
#include "acia.h"
#include "sn76489.h"
#include "avr_timer.h"
#if FEAT_TMS9918 && defined(TMS_BASE)
#include "tms9918.h"
#endif
#include "cpmfs.h"
#include "control.h"
#include "dma.h"
#include "fat.h"
#include "avr_uart.h"
#include "z80.h"
#ifdef BENCHMARK
#include "../../include/benchmark.h"
#endif
#ifdef Z80CTRL_HOST
#include "console.h"
#endif

/** @def DEBUG_NAME
 * @brief Emit the NUL-terminated monitor name from a DEBUG_TYPES row.
 */
const char debug_names[] PROGMEM =
#define DEBUG_NAME(id, name) name "\0"
    DEBUG_TYPES(DEBUG_NAME)
#undef DEBUG_NAME
    ;

range breaks[DEBUGCNT] = {
    RANGE_DISABLED, RANGE_DISABLED, RANGE_DISABLED,
    RANGE_DISABLED, RANGE_DISABLED, RANGE_DISABLED
};
range watches[DEBUGCNT] = {
    RANGE_DISABLED, RANGE_DISABLED, RANGE_DISABLED,
    RANGE_DISABLED, RANGE_DISABLED, RANGE_DISABLED
};

const char stop_names[] PROGMEM = "halt\0reset\0int\0nmi";
const uint8_t stop_bits[] PROGMEM = { HALT, RESET, INTERRUPT, NMI };
uint8_t watch_mask;

/** @brief Assertion mask checked by the run and debug loops. */
uint8_t halt_mask = RESET | HALT;

void set_haltmask(uint8_t mask)
{
    halt_mask = mask;
}

uint8_t get_haltmask(void)
{
    return halt_mask;
}

/** @brief M1 fetch expected when the debugger resumes. */
enum {
    FETCH_START, /**< First byte of an instruction. */
    FETCH_INDEX, /**< Following one or more DD or FD prefixes. */
    FETCH_FINAL  /**< Final opcode after CB or ED. */
};

/** @brief Retain prefix state across debugger stops. */
static uint8_t fetch_state;

/** @brief Prepare the guest state and vector while the AVR owns the bus.
 * @param addr Reset destination as for z80_reset().
 */
static void prepare_reset(uint32_t addr)
{
    fetch_state = FETCH_START;
    dma_mailbox_reset();
    ctrl_reset();
    sn76489_mute();
    /* JP nn at the reset vector, with a little-endian target operand. */
    uint8_t reset_vect[] = { 0xC3, (addr & 0xFF), ((addr >> 8) & 0xFF) };
    if (addr > 0x0002) {
        mem_write_banked(0x0000, reset_vect, 3);
    }
#ifdef BANK_PORT
    /* The Z80 can fetch the first opcode while bus_reset() clocks it
     * to /BUSACK. Select the reset vector before releasing the bus. */
    mem_bank_addr(base_addr);
#endif
}

void z80_reset(uint32_t addr)
{
    prepare_reset(addr);
    bus_release();
    bus_reset();
#ifdef BANK_BASE
    mem_bank_addr(base_addr);
#endif
#if FEAT_TMS9918 && defined(TMS_BASE)
    tms_config();
#endif
}

#if FEAT_TIMER_IRQ
/** @brief Cached state of the physical /INT driver. */
static uint8_t irq_asserted = 0;

/** @brief Update the open-drain /INT pin after a timer IRQ state change.
 * @param pending Nonzero to assert /INT, zero to release it.
 */
static NOINLINE void z80_apply_irq(uint8_t pending)
{
    if (pending) {
        CTRLX_CLEAR(INTERRUPT);
        INT_OUTPUT;
    } else {
        INT_INPUT;
    }
    irq_asserted = pending;
}

/** @brief Fast check for timer IRQ changes; calls z80_apply_irq() only on edges. */
static inline __attribute__((always_inline)) void z80_sync_irq_inline(void)
{
    uint8_t pending = dma_timer_irq_pending(); /* Timer's requested assertion level. */
    if (pending != irq_asserted)
        z80_apply_irq(pending);
}

/** @brief Callback entry point assigned to irq_sync_function during z80_run(). */
static void z80_sync_irq(void)
{
    z80_sync_irq_inline();
}
#endif

/** @brief Report only the watched signals that stopped execution.
 * @param asserted Active signals selected by the break mask.
 */
static void report_signals(uint8_t asserted)
{
    uint8_t report = asserted & watch_mask;
    for (uint8_t i = 0; report && i < sizeof stop_bits; i++) {
        uint8_t bit = pgm_read_byte(&stop_bits[i]);
        if (report & bit) {
            printf_P(PSTR("breaking due to %S signal\n"), skip_strings(stop_names, i));
            report &= ~bit;
        }
    }
}

void z80_run(void)
{
    uint8_t asserted = 0;
    const uint8_t mask = halt_mask;
    fetch_state = FETCH_START;
    // configure IO extender to interrupt on halt condition
    iox0_write(IOX_GPINTEN(CTRLX_PORT), mask);
    iox0_read(IOX_INTCAP(CTRLX_PORT)); // clear interrupts
    watch_flag = 0;
    dma_on_z80_start();
#if FEAT_TIMER_IRQ
    irq_sync_function = z80_sync_irq;
#endif
    bus_release();
    clk_run();
    for (;;) {
        if (!GET_WAIT)
            iorq_dispatch();
#if FEAT_TIMER_IRQ
        z80_sync_irq_inline();
#endif
        if (watch_flag)
            break;
        if (!mask) // halt checking disabled
            continue;
#if FEAT_TIMER_IRQ
        /* The AVR drives timer /INT as an output, outside the expander's input capture. */
        if ((mask & INTERRUPT) && irq_asserted) {
            asserted = INTERRUPT;
            break;
        }
#endif
#if (BOARD_REV == 5 || BOARD_REV == 6)
        // skip slow status check if no interrupt from IO extender
        if (GET_IOXINT)
            continue;
#endif
        /* Invert active-low levels before masking out disabled signals. */
        asserted = ~iox0_read(IOX_INTCAP(CTRLX_PORT)) & mask;
        if (asserted)
            break;
    }
    if (asserted)
        report_signals(asserted);
#if FEAT_TIMER_IRQ
    irq_sync_function = NULL;
    dma_timer_reset();
    z80_sync_irq();
#endif
    acia_reset();
    ctrl_reset();
#if FEAT_CPM_FAT
    FRESULT closed = cpmfs_close_all();
    if (closed != FR_OK)
        printf_P(PSTR("CP/M file close failed (%u)\n"), closed);
#endif
    fat_close_all();
    clk_stop();
    CLK_LO;
    while (!bus_request())
        ;
}

/** @brief Advance the prefix state on an M1 read and report an instruction start.
 * @param op Byte on the data bus during the fetch.
 * @return True for the first fetch, including the first prefix.
 */
static bool instruction_start(uint8_t op)
{
    uint8_t previous = fetch_state;
    /* CB and ED consume one more M1, even if its data looks like a prefix.
     * After DD/FD CB both the displacement and opcode are ordinary reads. */
    if (previous == FETCH_FINAL)
        fetch_state = FETCH_START;
    else if (op == 0xdd || op == 0xfd)
        fetch_state = FETCH_INDEX;
    else if (op == 0xed || (op == 0xcb && previous == FETCH_START))
        fetch_state = FETCH_FINAL;
    else
        fetch_state = FETCH_START;
    return previous == FETCH_START;
}

/** @brief Print a watched bus cycle and drain the console buffer.
 * @param status Sampled bus state to log.
 */
static NOINLINE void log_watch(const bus_stat* status)
{
    bus_log(*status);
    uart_flush();
}

/** @brief Print the breakpoint event name and stop address for a watched hit.
 * @param type Debugger event ID.
 * @param addr Address reported in the break message.
 */
static NOINLINE void report_break(uint8_t type, uint16_t addr)
{
    printf_P(PSTR("%S break at %04x\n"), skip_strings(debug_names, type), addr);
}

/** @brief Process watch and breakpoint matches for an I/O or memory cycle.
 * @param type Debugger event ID.
 * @param addr Address for range matching, with I/O limited to the low byte.
 * @param status Full sampled state used for reporting.
 * @param[in,out] cycles Zero-based remaining breakpoint hits before stopping.
 * @return True when this breakpoint match consumes the final hit.
 */
static inline __attribute__((always_inline)) bool debug_hit(uint8_t type, uint16_t addr, const bus_stat* status, uint32_t* cycles)
{
    bool watched = range_contains(&watches[type], addr);
    if (watched)
        log_watch(status);
    if (range_contains(&breaks[type], addr) && (*cycles)-- == 0) {
        if (watched)
            report_break(type, status->addr);
        return true;
    }
    return false;
}

#if (BOARD_REV == 5 || BOARD_REV == 6)
/** @brief Sentinel count meaning at least one range covers 255 or more low bytes. */
#define LO_FILTER_ALL 0xff

/** @brief Low-address byte filter for narrow breakpoint and watch ranges. */
typedef struct {
    uint8_t base[4]; /**< Low byte of each enabled range start. */
    uint8_t span[4]; /**< Inclusive span (end - start) when below 255. */
    uint8_t count;   /**< Stored range count, or LO_FILTER_ALL when unfiltered. */
} lo_filter_t;

/** @brief Add an enabled range to a low-address filter, promoting wide ranges to unfiltered.
 * @param[in,out] filter Filter updated with the range.
 * @param r Breakpoint or watch range to inspect.
 * @return True if r is enabled.
 */
static bool lo_filter_add(lo_filter_t* filter, const range* r)
{
    if (!range_enabled(r))
        return false;
    uint16_t width = (uint16_t)(r->end - r->start);
    if (width >= 255u) {
        filter->count = LO_FILTER_ALL;
        return true;
    }
    if (filter->count != LO_FILTER_ALL) {
        uint8_t idx = filter->count++;
        filter->base[idx] = (uint8_t)r->start;
        filter->span[idx] = (uint8_t)width;
    }
    return true;
}

/** @brief Test whether a low address byte falls within any narrow filter interval.
 * @param filter Filter containing between 0 and 4 narrow intervals.
 * @param lo Low byte of the bus address.
 * @return True if lo matches any stored interval (including page wraps).
 */
static inline bool lo_filter_match(const lo_filter_t* filter, uint8_t lo)
{
    for (uint8_t i = 0; i < filter->count; i++) {
        if ((uint8_t)(lo - filter->base[i]) <= filter->span[i])
            return true;
    }
    return false;
}

/** @brief Test whether an opcode byte can advance the debugger's prefix state.
 * @param op Byte sampled from the data bus during a read cycle.
 * @return True for CBh, DDh, EDh or FDh.
 */
static inline bool is_prefix_byte(uint8_t op)
{
    return op >= 0xcb && ((op & 0xdf) == 0xdd || op == 0xed || op == 0xcb);
}
#endif

#if defined(__AVR__)
/**
 * @brief Minimum software-clock high pulse width t_w(phiH), in nanoseconds.
 *
 * Covers CMOS Z80C (40 ns), 4 MHz NMOS Z80A (110 ns), and 2.5 MHz NMOS Z80
 * (180 ns) clock-high minimums with margin.
 */
#define DEBUG_CLK_HIGH_NS 200UL

/**
 * @brief Minimum settling delay after CLK_LO before sampling /RD or /WR, in ns.
 *
 * Must cover the worst-case sum of:
 * - Z80 t_DL(RD)/t_DL(WR) after CLK falling (up to 130 ns on 2.5 MHz NMOS
 *   Z80, 95 ns on 4 MHz NMOS Z80A, ~65 ns on CMOS Z80C),
 * - AVR 2-stage PINx synchronizer latency (up to 1.5 AVR clocks: 75 ns at
 *   20 MHz, 63 ns at 24 MHz), and
 * - Output driver and board trace/capacitance delay (~15-25 ns).
 *
 * Scaling from F_CPU keeps the same physical margin across ATmega1284P
 * (20 MHz: 5 cycles = 250 ns) and AVR128DB64 (24 MHz: 6 cycles = 250 ns).
 * Pre-Trial-5 code had no explicit delay and only worked on Rev 6 because
 * GCC happened to emit a 2-cycle branch (100 ns at 20 MHz) before sbis.
 */
#define DEBUG_BUS_SETTLE_NS 250UL

/** @brief Convert a nanosecond minimum to whole AVR clock cycles, rounded up.
 * @param ns Minimum duration in nanoseconds.
 */
#define DEBUG_NS_TO_CYCLES(ns) (((uint64_t)(F_CPU) * (ns) + 999999999ULL) / 1000000000ULL)

/**
 * @brief Extra delay cycles between CLK_HI and CLK_LO after mask_rw (1 cyc) and
 * the CLK_LO store (2 cyc for cbi on classic AVR and sts OUTCLR on AVRDB).
 */
#define DEBUG_CLK_HIGH_PAD \
    (DEBUG_NS_TO_CYCLES(DEBUG_CLK_HIGH_NS) > 3ULL ? (DEBUG_NS_TO_CYCLES(DEBUG_CLK_HIGH_NS) - 3ULL) : 0ULL)

/** @brief Delay cycles required between CLK_LO and sampling CTRL2_READ. */
#define DEBUG_SETTLE_CYCLES DEBUG_NS_TO_CYCLES(DEBUG_BUS_SETTLE_NS)
#endif

/** @brief Clock the released bus until a stop, then reclaim it.
 * @param cycles Breakpoint hit count as for z80_debug().
 */
static void debug_loop(uint32_t cycles)
{
#if (BOARD_REV == 5 || BOARD_REV == 6)
    lo_filter_t rd_filter;
    rd_filter.count = 0;
    bool op_active = lo_filter_add(&rd_filter, &breaks[OPFETCH]);
    op_active |= lo_filter_add(&rd_filter, &watches[OPFETCH]);
    bool memrd_active = lo_filter_add(&rd_filter, &breaks[MEMRD]);
    memrd_active |= lo_filter_add(&rd_filter, &watches[MEMRD]);
    lo_filter_t wr_filter;
    wr_filter.count = 0;
    lo_filter_add(&wr_filter, &breaks[MEMWR]);
    lo_filter_add(&wr_filter, &watches[MEMWR]);
    bool memwr_active = wr_filter.count != 0;
    const uint8_t hmask = halt_mask;
    iox0_write(IOX_GPINTEN(CTRLX_PORT), hmask | IORQ);
    bool iox_synced = false;
#else
    bool op_active = ENABLED(breaks, OPFETCH) || ENABLED(watches, OPFETCH);
    bool memrd_active = ENABLED(breaks, MEMRD) || ENABLED(watches, MEMRD);
    bool memwr_active = ENABLED(breaks, MEMWR) || ENABLED(watches, MEMWR);
#endif
    watch_flag = 0;
#ifdef Z80CTRL_HOST
    /* Disassembly can take and release the bus many times during one
     * debug command. Keep polling the guest keyboard until the loop ends. */
    console_guest = console_active;
#endif

    if (cycles > 0)
        cycles--; // 0 based counter makes comparison cheaper

    for (;;) {
        uint8_t prev = CTRL2_READ;
        CLK_HI;
#if defined(__AVR__)
        /* Compute mask_rw during the CLK_HI pulse so it counts toward t_w(phiH),
         * then wait DEBUG_BUS_SETTLE_NS after CLK_LO before sampling CTRL2_READ. */
        __asm__ volatile("" : "+r"(prev) :: "memory");
        uint8_t mask_rw = prev & (RD | WR);
        __asm__ volatile("" : "+r"(mask_rw) :: "memory");
        __builtin_avr_delay_cycles((unsigned long)DEBUG_CLK_HIGH_PAD);
        CLK_LO;
        __builtin_avr_delay_cycles((unsigned long)DEBUG_SETTLE_CYCLES);
#else
        uint8_t mask_rw = prev & (RD | WR);
        CLK_LO;
#endif
        uint8_t fell = mask_rw & ~CTRL2_READ;
        if (fell) { // falling edge
            if (watch_flag)
                break;
#if (BOARD_REV == 5 || BOARD_REV == 6)
            if (iox_synced && (CTRL1_READ & (WAIT | IOXINT)) == (WAIT | IOXINT)) {
                if (!(fell & RD)) {
                    if (wr_filter.count == 0 ||
                        (wr_filter.count != LO_FILTER_ALL && !lo_filter_match(&wr_filter, ADDRLO_READ)))
                        continue;
                } else {
                    if ((rd_filter.count == 0 ||
                         (rd_filter.count != LO_FILTER_ALL && !lo_filter_match(&rd_filter, ADDRLO_READ))) &&
                        fetch_state == FETCH_START && !is_prefix_byte(DATA_READ))
                        continue;
                }
            }
#endif
            bus_stat status = bus_status(); /* Snapshot before servicing the cycle. */
#if (BOARD_REV == 5 || BOARD_REV == 6)
            iox_synced = true;
#endif
            if (watch_flag)
                break;
            uint8_t asserted = ~status.xflags & halt_mask;
            if (asserted) {
                report_signals(asserted);
                break;
            }
            if (!IORQ_STATUS) {
                status.data = iorq_dispatch();
#if (BOARD_REV == 5 || BOARD_REV == 6)
                iox_synced = false;
#endif
                uint8_t type = !RD_STATUS ? IORD : IOWR; /* Select the port range table entry. */
                if (debug_hit(type, status.addr & 0xff, &status, &cycles))
                    break;
            } else if (!RD_STATUS) {
                if (!M1_STATUS && instruction_start(status.data) && op_active) {
                    /* A watched opcode needs the bus for instruction disassembly. */
                    bool watch_op = range_contains(&watches[OPFETCH], status.addr);
                    if (watch_op) {
#ifdef BENCHMARK
                        bench_tick_t start = bench_start();
#endif
#if FEAT_DISASM
                        if (bus_request())
                            disasm_mem(status.addr, status.addr);
                        else
                            printf_P(PSTR("bus request timed out"));
#else
                        printf_P(PSTR("%04x: %02x\n"), status.addr, status.data);
#endif
#ifdef BENCHMARK
                        bench_watch(bench_elapsed(start));
#endif
                        uart_flush();
                    }
                    if (range_contains(&breaks[OPFETCH], status.addr) && cycles-- == 0) {
#ifdef BENCHMARK
                        bench_stop_addr = status.addr;
#endif
                        if (watch_op)
                            report_break(OPFETCH, status.addr);
                        break;
                    }
                    if (FEAT_DISASM && watch_op) {
                        bus_release();
#if (BOARD_REV == 5 || BOARD_REV == 6)
                        iox_synced = false;
#endif
                    }
                }
                if (memrd_active && debug_hit(MEMRD, status.addr, &status, &cycles))
                    break;
            } else {
                if (memwr_active && debug_hit(MEMWR, status.addr, &status, &cycles))
                    break;
            }
        }
    }
    while (!bus_request())
        ;
#ifdef Z80CTRL_HOST
    console_stop();
#endif
}

void z80_debug(uint32_t cycles)
{
    bus_release();
    debug_loop(cycles);
}

void z80_debug_from(uint32_t addr)
{
#ifdef BANK_BASE
    /* The four-window mapper requires bus ownership after reset. */
    z80_reset(addr);
    z80_debug(1);
#else
    prepare_reset(addr);
#if FEAT_TMS9918 && defined(TMS_BASE)
    tms_config();
#endif
    bus_release();
    /* Requesting the bus here would clock past the first M1. */
    bus_reset_pulse();
    debug_loop(1);
#endif
}
