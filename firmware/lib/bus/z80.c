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
#include "simh/acia.h"
#include "simh/simh.h"
#include "simh/hdsk.h"
#include "simh/irq.h"
#include "sn76489.h"
#include "avr_timer.h"
#if FEAT_TMS9918
#include "tms9918.h"
#endif
#include "bdos/bdos.h"
#include "control.h"
#include "simh/image.h"
#include "fat/fat.h"
#include "avr_uart.h"
#include "z80.h"
#if FEAT_BENCHMARK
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

/* Reset ------------------------------------------------------------------- */

#if FEAT_TMS9918
/** @brief Re-initialize the TMS9918 video controller after reset. */
static inline void reset_tms(void)
{
    tms_config();
}
#else
/** @brief No-op when the TMS9918 controller is absent or disabled. */
static inline void reset_tms(void)
{
}
#endif

#if FEAT_BANKING
/** @brief Select the reset bank before releasing the bus on 2-window banked RAM boards. */
static inline void select_bank_pre_reset(void)
{
    /* The Z80 can fetch the first opcode while bus_reset() clocks it
     * to /BUSACK. Select the reset vector before releasing the bus. */
    if (mem_type == MEM_512K_RAM)
        mem_bank_addr(base_addr);
}

/** @brief Select the starting bank after reset on 4-window ROM/RAM boards. */
static inline void select_bank_post_reset(void)
{
    if (mem_type == MEM_512K_ROM_RAM)
        mem_bank_addr(base_addr);
}
#else
/** @brief No-op when banking is disabled. */
static inline void select_bank_pre_reset(void)
{
}

/** @brief No-op when banking is disabled. */
static inline void select_bank_post_reset(void)
{
}
#endif

/** @brief Release session resources while the AVR owns the bus. */
void z80_end_session(void)
{
#if FEAT_CPM_FAT
    FRESULT closed = bdos_close_all(true);
    if (closed != FR_OK)
        printf_P(PSTR("CP/M file close failed (%u)\n"), closed);
    bdos_finish();
#endif
    FRESULT fat_closed = fat_close_all();
    if (fat_closed != FR_OK)
        printf_P(PSTR("native file close failed (%u)\n"), fat_closed);
    acia_reset();
    simh_image_sync_all(true);
#if FEAT_SIMH_HDSK
    simh_image_lock(false);
#endif
#if FEAT_SIMH_PSEUDO
    simh_end();
#endif
#if FEAT_SIMH_HDSK
    simh_hdsk_reset();
#endif
    control_reset();
}

/** @brief Prepare guest state and the reset vector while the AVR owns the bus.
 * @param addr Reset destination as for z80_reset().
 * @param banks Native PRG mapping, or -1 for the monitor base mapping.
 */
static void prepare_reset(uint32_t addr, int16_t banks)
{
    fetch_state = FETCH_START;
    sn76489_mute();
    /* JP nn at the reset vector, with a little-endian target operand. */
    uint8_t reset_vect[] = { 0xC3, (addr & 0xFF), ((addr >> 8) & 0xFF) };
    if (banks >= 0) {
        mem_bank_native((uint8_t)banks);
        if (addr > 0x0002)
            mem_write(0, reset_vect, sizeof reset_vect);
    } else {
        if (addr > 0x0002)
            mem_write_banked(0, reset_vect, sizeof reset_vect);
        select_bank_pre_reset();
    }
}

/** @brief Reset the CPU and restore the selected startup bank mapping.
 * @param addr Reset destination as for z80_reset().
 * @param banks Native PRG mapping, or -1 for the monitor base mapping.
 */
static void reset_cpu(uint32_t addr, int16_t banks)
{
    prepare_reset(addr, banks);
    bus_release();
    bus_reset();
    if (banks < 0)
        select_bank_post_reset();
    else if (mem_type == MEM_512K_ROM_RAM)
        mem_bank_native((uint8_t)banks);
    reset_tms();
}

void z80_reset(uint32_t addr)
{
    z80_end_session();
    z80_reset_loaded(addr);
}

void z80_reset_loaded(uint32_t addr)
{
    reset_cpu(addr, -1);
}

void z80_reset_prg(uint16_t addr, uint8_t banks)
{
    reset_cpu(addr, banks);
}

/* Hardware-clock execution ------------------------------------------------ */

#if FEAT_SIMH_PSEUDO
/** @brief Cached state of the physical /INT driver. */
static uint8_t irq_asserted = 0;

/** @brief Update the open-drain /INT pin after a timer IRQ state change.
 * Kept NOINLINE so cold SPI /INT updates do not spill registers in z80_run().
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
static ALWAYS_INLINE void timer_irq_poll(void)
{
    if (!simh_irq_busy)
        return;
    bool periodic = simh_irq_timer_active();
    if (periodic)
        simh_irq_poll(timer_millis());
    uint8_t pending = simh_irq_pending();
    /* Keep servicing until the last acknowledge or stop releases /INT. */
    simh_irq_busy = periodic || pending;
    if (pending != irq_asserted)
        z80_apply_irq(pending);
}

/** @brief Callback entry point assigned to irq_sync_function during z80_run(). */
static void z80_sync_irq(void)
{
    timer_irq_poll();
}

/** @brief Enable timer IRQ synchronization for the duration of z80_run(). */
static inline void timer_irq_start(void)
{
    irq_sync_function = z80_sync_irq;
}

/** @brief Report whether the AVR-driven timer /INT line triggers a halt.
 * @param mask Active halt mask.
 * @return True if INTERRUPT is enabled in mask and currently asserted.
 */
static ALWAYS_INLINE bool timer_irq_breaking(uint8_t mask)
{
    /* The AVR drives timer /INT as an output, outside the expander's input capture. */
    return (mask & INTERRUPT) && irq_asserted;
}

/** @brief Disable timer IRQ synchronization and release /INT when z80_run() exits. */
static inline void timer_irq_stop(void)
{
    irq_sync_function = NULL;
    if (irq_asserted)
        z80_apply_irq(0);
}
#else
/** @brief No-op when timer IRQ support is disabled. */
static inline void timer_irq_start(void)
{
}

/** @brief No-op when timer IRQ support is disabled. */
static ALWAYS_INLINE void timer_irq_poll(void)
{
}

/** @brief Always report no timer IRQ break when timer IRQ support is disabled.
 * @param mask Active halt mask (unused).
 * @return Always false.
 */
static ALWAYS_INLINE bool timer_irq_breaking(uint8_t mask)
{
    (void)mask;
    return false;
}

/** @brief No-op when timer IRQ support is disabled. */
static inline void timer_irq_stop(void)
{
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

/** @brief Finish a waited I/O cycle and return the bus to the monitor.
 * Called with the clock stopped. A completed dispatch may still have
 * /BUSACK asserted, in which case there is no outstanding guest cycle.
 * @param asserted Signals that caused the stop, or zero for a key stop.
 */
static void stop_guest(uint8_t asserted)
{
#if FEAT_SIMH_PSEUDO
    /* Draining a pending speed request must not restart the stopped PWM. */
    simh_run_drain();
#endif
    if (GET_BUSACK && !GET_WAIT && !(asserted & RESET))
        iorq_dispatch();
#if FEAT_SIMH_PSEUDO
    simh_run_stop();
#endif
    timer_irq_stop();
    if (asserted)
        report_signals(asserted);
    while (!bus_request())
        ;
    if (asserted & (HALT | RESET))
        z80_end_session();
    else
        simh_image_sync_all(false);
}

void z80_run(void)
{
    uint8_t asserted = 0;
    /* Cache halt_mask in a register instead of reloading SRAM each iteration. */
    const uint8_t mask = halt_mask;
    fetch_state = FETCH_START;
    /* bus_init() configures IOX_INTCON and IOX_DEFVAL to 0xff once on Rev 5/6;
     * only the enabled interrupt mask changes between runs. */
    iox0_write(IOX_GPINTEN(CTRLX_PORT), mask);
    iox0_read(IOX_INTCAP(CTRLX_PORT)); /* Clear pending expander interrupts. */
    WATCH_FLAG_CLEAR();
#if FEAT_SIMH_PSEUDO
    simh_run_start();
#endif
    timer_irq_start();
    bus_release();
    clk_run();
    if (!mask) {
        /* Halt checking disabled: avoid testing mask inside the poll loop. */
        for (;;) {
            if (!GET_WAIT)
                iorq_dispatch();
            timer_irq_poll();
            if (WATCH_FLAG_GET())
                break;
        }
    } else {
        for (;;) {
            if (!GET_WAIT)
                iorq_dispatch();
            timer_irq_poll();
            if (WATCH_FLAG_GET())
                break;
            if (timer_irq_breaking(mask)) {
                asserted = INTERRUPT;
                break;
            }
            /* Skip the slow SPI status read when no expander interrupt is pending. */
#if (BOARD_REV == 3 || BOARD_REV == 4)
	    /* Rev 3/4: poll live control signals. */
	    asserted = ~CTRLX_READ & mask;
#else
            if (GET_IOXINT)
                continue;
            /* Invert active-low levels before masking out disabled signals. */
            asserted = ~iox0_read(IOX_INTCAP(CTRLX_PORT)) & mask;
#endif
            if (asserted)
                break;
        }
    }
    clk_stop();
    CLK_LO;
    stop_guest(asserted);
}

/* Software-clock debugger ------------------------------------------------- */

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
 * Kept NOINLINE so cold watch formatting does not enlarge debug_loop()'s
 * stack frame or spill hot-loop registers.
 * @param status Sampled bus state to log.
 */
static NOINLINE void log_watch(const bus_stat* status)
{
    bus_log(*status);
    uart_flush();
}

/** @brief Print the breakpoint event name and stop address for a watched hit.
 * Kept NOINLINE for the same stack-frame and register-pressure reason as
 * log_watch().
 * @param type Debugger event ID.
 * @param addr Address reported in the break message.
 */
static NOINLINE void report_break(uint8_t type, uint16_t addr)
{
    printf_P(PSTR("%S break at %04x\n"), skip_strings(debug_names, type), addr);
}

/** @brief Process watch and breakpoint matches for an I/O or memory cycle.
 * Forced ALWAYS_INLINE because under -Os plain inline stays out of line and
 * forces a runtime multiply to index breaks[type]/watches[type] on every hit.
 * @param type Debugger event ID.
 * @param addr Address for range matching, with I/O limited to the low byte.
 * @param status Full sampled state used for reporting.
 * @param[in,out] cycles Zero-based remaining breakpoint hits before stopping.
 * @return True when this breakpoint match consumes the final hit.
 */
static ALWAYS_INLINE bool debug_hit(uint8_t type, uint16_t addr, const bus_stat* status, uint32_t* cycles)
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

#if FEAT_DISASM
/** @brief Disassemble a watched opcode fetch after requesting the bus.
 * @param status Sampled bus state for the watched M1 fetch.
 */
static inline void print_opfetch(const bus_stat* status)
{
    if (bus_request())
        disasm_mem(status->addr, status->addr);
    else
        printf_P(PSTR("bus request timed out"));
}

/** @brief Return the bus to the Z80 after disassembling a watched opcode fetch.
 * Clearing iox_synced forces the next edge to re-read bus_status() because
 * the bus handoff can alter expander and strobe state.
 * @param[out] iox_synced Expander sync flag cleared by the bus handoff.
 */
static ALWAYS_INLINE void release_after_opfetch_watch(bool* iox_synced)
{
    bus_release();
    *iox_synced = false;
}
#else
/** @brief Print a watched opcode fetch address and byte when disassembly is disabled.
 * @param status Sampled bus state for the watched M1 fetch.
 */
static inline void print_opfetch(const bus_stat* status)
{
    printf_P(PSTR("%04x: %02x\n"), status->addr, status->data);
}

/** @brief No-op when watched opcode fetches do not take the bus.
 * @param iox_synced Unused expander sync flag.
 */
static ALWAYS_INLINE void release_after_opfetch_watch(bool* iox_synced)
{
    (void)iox_synced;
}
#endif

#if FEAT_BENCHMARK
/** @brief Log and time a watched opcode fetch, then drain the console buffer.
 * @param status Sampled bus state for the watched M1 fetch.
 */
static inline void watch_opfetch(const bus_stat* status)
{
    bench_tick_t start = bench_start();
    print_opfetch(status);
    bench_watch(bench_elapsed(start));
    uart_flush();
}

/** @brief Record the address of a breakpoint stop for diagnostic benchmarks.
 * @param addr Stop address to record.
 */
static inline void record_break_addr(uint16_t addr)
{
    bench_stop_addr = addr;
}
#else
/** @brief Log a watched opcode fetch and drain the console buffer.
 * @param status Sampled bus state for the watched M1 fetch.
 */
static inline void watch_opfetch(const bus_stat* status)
{
    print_opfetch(status);
    uart_flush();
}

/** @brief No-op when diagnostic benchmarks are disabled.
 * @param addr Stop address (unused).
 */
static inline void record_break_addr(uint16_t addr)
{
    (void)addr;
}
#endif

#ifdef Z80CTRL_HOST
/** @brief Keep polling the guest keyboard across bus handoffs during debugging. */
static inline void debug_console_start(void)
{
    /* Disassembly can take and release the bus many times during one
     * debug command. Keep polling the guest keyboard until the loop ends. */
    console_guest = console_active;
}

/** @brief Restore host console polling after debug_loop() exits. */
static inline void debug_console_stop(void)
{
    console_stop();
}
#else
/** @brief No-op on AVR builds without the host console layer. */
static inline void debug_console_start(void)
{
}

/** @brief No-op on AVR builds without the host console layer. */
static inline void debug_console_stop(void)
{
}
#endif

/** @brief Active memory event flags returned by debug_filter_init().
 * Kept separate from debug_filter_t so AVR-GCC 7.3 does not spill them to the
 * stack when &filter.rd and &filter.wr are passed to lo_filter_add().
 */
typedef struct {
    bool op;    /**< True when any OPFETCH break or watch is enabled. */
    bool memrd; /**< True when any MEMRD break or watch is enabled. */
    bool memwr; /**< True when any MEMWR break or watch is enabled. */
} debug_active_t;

#if (BOARD_REV == 5 || BOARD_REV == 6)
/** @brief Sentinel count meaning at least one range covers 255 or more low bytes. */
#define LO_FILTER_ALL 0xff

/** @brief Low-address byte filter for narrow breakpoint and watch ranges. */
typedef struct {
    uint8_t base[4]; /**< Low byte of each enabled range start. */
    uint8_t span[4]; /**< Inclusive span (end - start) when below 255. */
    uint8_t count;   /**< Stored range count, or LO_FILTER_ALL when unfiltered. */
} lo_filter_t;

/** @brief Low-address fast-miss filters kept separate from scalar flags.
 * Passing &filter.rd / &filter.wr to out-of-line lo_filter_add() makes
 * AVR-GCC 7.3 mark this entire struct addressable; keep active flags in
 * debug_active_t and iox_synced as a local scalar in debug_loop().
 */
typedef struct {
    lo_filter_t rd; /**< Combined OPFETCH and MEMRD low-address filter. */
    lo_filter_t wr; /**< MEMWR low-address filter. */
} debug_filter_t;

/** @brief Add an enabled range to a low-address filter, promoting wide ranges to unfiltered.
 * Kept out of line (called 6x on entry) and returning whether r is enabled so
 * callers accumulate active flags with |= instead of duplicating range_enabled().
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

/** @brief Test whether the live low address byte cannot match a filter.
 * @param filter Read or write low-address filter.
 * @return True if filter is empty or narrow and misses ADDRLO_READ.
 */
static ALWAYS_INLINE bool lo_filter_rejects(const lo_filter_t* filter)
{
    if (filter->count == 0)
        return true;
    if (filter->count == LO_FILTER_ALL)
        return false;
    return !lo_filter_match(filter, ADDRLO_READ);
}

/** @brief Test whether an opcode byte can advance the debugger's prefix state.
 * Because /M1 lives behind SPI on Rev 5/6, debug_filter_miss() checks every
 * read cycle; a data byte matching a prefix causes a benign fallthrough.
 * @param op Byte sampled from the data bus during a read cycle.
 * @return True for CBh, DDh, EDh or FDh.
 */
static inline bool is_prefix_byte(uint8_t op)
{
    return op >= 0xcb && ((op & 0xdf) == 0xdd || op == 0xed || op == 0xcb);
}

/** @brief Build low-address filters and arm expander interrupts for debug_loop().
 * Rebuilt per call (not cached statically) because breaks[] and watches[] are
 * public extern arrays modified directly by CLI commands, benchmarks and mocks.
 * Only .count is zeroed; unused base/span slots are never read.
 * @param[out] filter Filter state initialized for the current breaks and watches.
 * @return Active OPFETCH, MEMRD and MEMWR category flags.
 */
static ALWAYS_INLINE debug_active_t debug_filter_init(debug_filter_t* filter)
{
    debug_active_t active;
    filter->rd.count = 0;
    active.op = lo_filter_add(&filter->rd, &breaks[OPFETCH]);
    active.op |= lo_filter_add(&filter->rd, &watches[OPFETCH]);
    active.memrd = lo_filter_add(&filter->rd, &breaks[MEMRD]);
    active.memrd |= lo_filter_add(&filter->rd, &watches[MEMRD]);
    filter->wr.count = 0;
    lo_filter_add(&filter->wr, &breaks[MEMWR]);
    lo_filter_add(&filter->wr, &watches[MEMWR]);
    active.memwr = filter->wr.count != 0;
    /* bus_init() sets IOX_INTCON and IOX_DEFVAL to 0xff once; add IORQ here so
     * any I/O cycle asserts IOXINT and bypasses the fast-miss filter. */
    iox0_write(IOX_GPINTEN(CTRLX_PORT), halt_mask | IORQ);
    return active;
}

/** @brief Fast-reject a falling /RD or /WR edge when no halt, I/O or range can match.
 * Use explicit early returns instead of returning a combined boolean expression:
 * AVR-GCC 7.3 materializes a merged return with an extra register and eor/andi.
 * Test lo_filter_rejects() before fetch_state/DATA_READ to skip those reads on
 * wide-range (LO_FILTER_ALL) cycles.
 * @param filter Active low-address filters.
 * @param iox_synced True when expander interrupt capture matches the bus.
 * @param fell Bitmask of falling strobes (RD and/or WR).
 * @return True when bus_status() can be skipped safely.
 */
static ALWAYS_INLINE bool debug_filter_miss(const debug_filter_t* filter, bool iox_synced, uint8_t fell)
{
    if (!iox_synced || (CTRL1_READ & (WAIT | IOXINT)) != (WAIT | IOXINT))
        return false;
    if (!(fell & RD)) {
        if (lo_filter_rejects(&filter->wr))
            return true;
        return false;
    }
    if (lo_filter_rejects(&filter->rd) &&
        fetch_state == FETCH_START && !is_prefix_byte(DATA_READ))
        return true;
    return false;
}
#else
/** @brief Empty filter placeholder on boards without IOXINT pre-filtering. */
typedef struct {
    uint8_t unused; /**< Keeps the struct non-empty in standard C. */
} debug_filter_t;

/** @brief Record which memory breakpoint/watch categories are enabled.
 * @param[out] filter Unused filter placeholder.
 * @return Active OPFETCH, MEMRD and MEMWR category flags.
 */
static ALWAYS_INLINE debug_active_t debug_filter_init(debug_filter_t* filter)
{
    (void)filter;
    debug_active_t active = {
        ENABLED(breaks, OPFETCH) || ENABLED(watches, OPFETCH),
        ENABLED(breaks, MEMRD) || ENABLED(watches, MEMRD),
        ENABLED(breaks, MEMWR) || ENABLED(watches, MEMWR)
    };
    return active;
}

/** @brief Always inspect bus_status() on boards without IOXINT pre-filtering.
 * @param filter Unused filter placeholder.
 * @param iox_synced Unused sync state.
 * @param fell Unused falling strobe mask.
 * @return Always false.
 */
static ALWAYS_INLINE bool debug_filter_miss(const debug_filter_t* filter, bool iox_synced, uint8_t fell)
{
    (void)filter;
    (void)iox_synced;
    (void)fell;
    return false;
}
#endif

#if defined(__AVR__)
#if FEAT_DEBUG_SLOW_CPU
/**
 * @brief Minimum software-clock high pulse width t_w(phiH), in nanoseconds.
 *
 * Covers slower NMOS Z80 parts down to 2.5 MHz (180 ns minimum) and 4 MHz
 * NMOS Z80A (110 ns minimum) with margin.
 */
#define DEBUG_CLK_HIGH_NS 200UL

/**
 * @brief Minimum settling delay after CLK_LO before sampling /RD or /WR, in ns.
 *
 * Covers the worst-case sum of:
 * - Z80 t_DL(RD)/t_DL(WR) after CLK falling (up to 130 ns on 2.5 MHz NMOS
 *   Z80, 95 ns on 4 MHz NMOS Z80A),
 * - AVR 2-stage PINx synchronizer latency (up to 1.5 AVR clocks: 75 ns at
 *   20 MHz, 63 ns at 24 MHz), and
 * - Output driver and board trace/capacitance delay (~15-25 ns).
 */
#define DEBUG_BUS_SETTLE_NS 250UL
#else
/**
 * @brief Minimum software-clock high pulse width t_w(phiH), in nanoseconds.
 *
 * Default targets a 10 MHz CMOS Z80 (Z84C0010, 40 ns minimum; also covers
 * 6-20 MHz CMOS parts). The CLK_LO store (2 cycles) already provides 100 ns
 * at 20 MHz and 83 ns at 24 MHz with zero extra padding.
 */
#define DEBUG_CLK_HIGH_NS 60UL

/**
 * @brief Minimum settling delay after CLK_LO before sampling /RD or /WR, in ns.
 *
 * Default covers the worst-case sum on a 10 MHz CMOS Z80 (Z84C0010):
 * - Z80 t_DL(RD)/t_DL(WR) after CLK falling (~55 ns),
 * - AVR 2-stage PINx synchronizer latency (up to 1.5 AVR clocks: 75 ns at
 *   20 MHz, 63 ns at 24 MHz), and
 * - Output driver and board trace/capacitance delay (~15 ns).
 *
 * Gives 3 cycles (150 ns) at 20 MHz and 4 cycles (167 ns) at 24 MHz. Build
 * with FEAT_DEBUG_SLOW_CPU=1 for slower NMOS Z80 CPUs.
 */
#define DEBUG_BUS_SETTLE_NS 150UL
#endif

/** @brief Convert a nanosecond minimum to whole AVR clock cycles, rounded up.
 * @param ns Minimum duration in nanoseconds.
 */
#define DEBUG_NS_TO_CYCLES(ns) (((uint64_t)(F_CPU) * (ns) + 999999999ULL) / 1000000000ULL)

/**
 * @brief Extra delay cycles between CLK_HI and CLK_LO after the CLK_LO store
 * (2 cyc for cbi on classic AVR and sts OUTCLR on AVRDB).
 */
#define DEBUG_CLK_HIGH_PAD \
    (DEBUG_NS_TO_CYCLES(DEBUG_CLK_HIGH_NS) > 2ULL ? (DEBUG_NS_TO_CYCLES(DEBUG_CLK_HIGH_NS) - 2ULL) : 0ULL)

/**
 * @brief Extra delay cycles after CLK_LO and mask_rw (1 cyc) before sampling CTRL2_READ.
 */
#define DEBUG_BUS_SETTLE_PAD \
    (DEBUG_NS_TO_CYCLES(DEBUG_BUS_SETTLE_NS) > 1ULL ? (DEBUG_NS_TO_CYCLES(DEBUG_BUS_SETTLE_NS) - 1ULL) : 0ULL)

/** @brief Pulse CLK high then low with F_CPU-scaled margins and return falling /RD or /WR bits.
 * @return Bitmask of RD and/or WR strobes that fell across the clock cycle.
 */
static ALWAYS_INLINE uint8_t debug_clock_edge(void)
{
    uint8_t prev = CTRL2_READ;
    CLK_HI;
    __builtin_avr_delay_cycles((unsigned long)DEBUG_CLK_HIGH_PAD);
    CLK_LO;
    /* Keep mask_rw pinned between CLK_LO and CTRL2_READ so it absorbs 1 cycle
     * of DEBUG_BUS_SETTLE_NS without extending CLK_HI on fast CMOS CPUs. */
    __asm__ volatile("" : "+r"(prev) :: "memory");
    uint8_t mask_rw = prev & (RD | WR);
    __asm__ volatile("" : "+r"(mask_rw) :: "memory");
    __builtin_avr_delay_cycles((unsigned long)DEBUG_BUS_SETTLE_PAD);
    return mask_rw & ~CTRL2_READ;
}
#else
/** @brief Pulse CLK high then low and return falling /RD or /WR bits on non-AVR hosts.
 * @return Bitmask of RD and/or WR strobes that fell across the clock cycle.
 */
static ALWAYS_INLINE uint8_t debug_clock_edge(void)
{
    uint8_t prev = CTRL2_READ;
    CLK_HI;
    uint8_t mask_rw = prev & (RD | WR);
    CLK_LO;
    return mask_rw & ~CTRL2_READ;
}
#endif

/** @brief Handle a watched or breaking instruction start during an M1 read.
 * @param status Sampled bus state for the M1 fetch.
 * @param[in,out] cycles Zero-based remaining breakpoint hits before stopping.
 * @param[out] iox_synced Cleared when disassembly temporarily takes the bus.
 * @return True when an OPFETCH breakpoint stops execution.
 */
static ALWAYS_INLINE bool handle_opfetch(const bus_stat* status, uint32_t* cycles, bool* iox_synced)
{
    /* A watched opcode needs the bus for instruction disassembly. */
    bool watch_op = range_contains(&watches[OPFETCH], status->addr);
    if (watch_op)
        watch_opfetch(status);
    if (range_contains(&breaks[OPFETCH], status->addr) && (*cycles)-- == 0) {
        record_break_addr(status->addr);
        if (watch_op)
            report_break(OPFETCH, status->addr);
        return true;
    }
    if (watch_op)
        release_after_opfetch_watch(iox_synced);
    return false;
}

/** @brief Clock the released bus until a stop, then reclaim it.
 * @param cycles Breakpoint hit count as for z80_debug().
 */
static void debug_loop(uint32_t cycles)
{
    debug_filter_t filter;
    debug_active_t active = debug_filter_init(&filter);
    /* Start unsynced so the first edge always samples bus_status(). */
    bool iox_synced = false;
    uint8_t asserted = 0;
    WATCH_FLAG_CLEAR();
    debug_console_start();

    /* Both 0 and 1 stop on the first match (see z80.h); storing a zero-based
     * count lets the hot breakpoint check test cycles-- == 0. */
    if (cycles > 0)
        cycles--;

    for (;;) {
        uint8_t fell = debug_clock_edge();
        if (!fell)
            continue;
        /* Check watch_flag before the fast-miss filter so a break key can stop
         * tight loops that never fall through to bus_status(). */
        if (WATCH_FLAG_GET())
            break;
        if (debug_filter_miss(&filter, iox_synced, fell))
            continue;
        bus_stat status = bus_status(); /* Snapshot before servicing the cycle. */
        iox_synced = true;
        /* Re-check after the slow SPI snapshot to catch keys arriving mid-read. */
        if (WATCH_FLAG_GET())
            break;
        asserted = ~status.xflags & halt_mask;
        if (asserted)
            break;
        if (!IORQ_STATUS) {
            iorq_dispatch();
            status.data = iorq_last_data;
            iox_synced = false;
            uint8_t type = !RD_STATUS ? IORD : IOWR; /* Select the port range table entry. */
            if (debug_hit(type, status.addr & 0xff, &status, &cycles))
                break;
        } else if (!RD_STATUS) {
            if (!M1_STATUS && instruction_start(status.data) && active.op &&
                handle_opfetch(&status, &cycles, &iox_synced))
                break;
            if (active.memrd && debug_hit(MEMRD, status.addr, &status, &cycles))
                break;
        } else if (active.memwr && debug_hit(MEMWR, status.addr, &status, &cycles)) {
            break;
        }
    }
    stop_guest(asserted);
    debug_console_stop();
}

void z80_debug(uint32_t cycles)
{
    bus_release();
    debug_loop(cycles);
}

void z80_debug_from(uint32_t addr)
{
#if FEAT_BANKING
    if (mem_type == MEM_512K_ROM_RAM) {
        /* The four-window mapper requires bus ownership after reset. */
        z80_reset(addr);
        z80_debug(1);
        return;
    }
#endif
    z80_end_session();
    prepare_reset(addr, -1);
    reset_tms();
    bus_release();
    /* Requesting the bus here would clock past the first M1. */
    bus_reset_pulse();
    debug_loop(1);
}
