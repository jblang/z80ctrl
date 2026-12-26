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
 * @ingroup monitor
 * @brief Checked timings for direct bus access and guest requests.
 */

#include "../lib/emulation/emulation_config.h"

#if FEAT_BENCHMARK

#include <stdio.h>
#include <string.h>

#include "benchmark.h"
#include "control.h"
#include "dma.h"
#include "bdos/calls.h"
#include "bus.h"
#include "memory.h"
#include "io.h"
#include "simh/hdsk.h"
#if FEAT_SN76489
#include "sn76489.h"
#endif
#include "z80.h"
#include "harvard.h"

#ifndef Z80CTRL_HOST
#include <avr/interrupt.h>
#include <util/atomic.h>
#include "avr_uart.h"
#endif

enum {
    SAMPLES = 256,   /**< Direct operations per test. */
    REQUESTS = 4096, /**< Expected guest operations per register and direction. */
    RECORDS = 130,   /**< Successful records per direction in a PIP copy. */
    STEPS = 16,      /**< Debugger samples for each mode. */
    HITS = 8,        /**< Opcode fetches per counted step. */
    RECORD = 128,    /**< Bytes in a CP/M record. */
    BLOCK = 512      /**< Bytes in a RomWBW disk block. */
};

static timing_t selector_out; /**< Selector write dispatch. */
static timing_t selector_in;  /**< Selector read dispatch. */
static bool guest_batch; /**< A CANCEL brackets each timed guest batch. */
static uint8_t free_reply; /**< Remaining bytes in a timed GETFREE reply. */
static uint32_t free_elapsed; /**< Dispatch time for the complete GETFREE stream. */
static timing_t fgetfree;     /**< FGETFREE dispatch including DMA. */
static timing_t dma_read;      /**< DATA.BIN record reads, excluding EOF. */
static timing_t dma_write;     /**< NET0.BIN or NET3.BIN record writes. */
static timing_t rpt_dma_read;  /**< Repeat DATA.BIN record reads, excluding EOF. */
static timing_t rpt_dma_write; /**< RPT0.BIN or RPT3.BIN record writes. */
static timing_t watched;      /**< Watched instruction listings. */
static timing_t* pending;     /**< Record completed during the current dispatch. */
static enum {
    IDLE,       /**< Ignoring guest and debugger activity. */
    GUEST,      /**< Count selector and FGETFREE requests. */
    COPY,       /**< CP/NET records and local blocks during PIP. */
    BDOS_TEST,  /**< Standalone BDOS dispatches. */
    FLOPPY,     /**< Altair floppy port cycles. */
    DEBUGGING   /**< Capture watched instructions. */
} mode; /**< Active diagnostic workload. */

/** @brief A marker read and carriage returns delimit both PIP pairs on one mount. */
static enum {
    MARKER,   /**< Wait for TYPE K:MARK.TXT. */
    ARMED,    /**< Wait for the first PIP command. */
    TO_A,     /**< Copy K to A (NET pair). */
    TO_K,     /**< Copy A to K (NET pair). */
    ERA1,     /**< Remove A:LOCAL.BIN after the first pair. */
    DIR1,     /**< Confirm A:LOCAL.BIN is absent. */
    RPT_TO_A, /**< Repeat copy K to A (RPT pair). */
    RPT_TO_K, /**< Repeat copy A to K (RPT pair). */
    DONE      /**< Stop after the repeat pair. */
} copy_phase; /**< Current PIP command or its boundary. */

/** @brief Dispatch totals and nested disk times for one PIP command. */
typedef struct {
    timing_t read;       /**< Block reads including bus handoff. */
    timing_t write;      /**< Block writes including sync. */
    timing_t disk[3];    /**< Backward seek, forward seek and sync. */
} block_times_t;

/** @brief Only one file workload can be armed at a time. */
static union {
    block_times_t copy[4]; /**< Two pairs: ka, ak, rpt-ka, rpt-ak. */
    struct {
        timing_t open;   /**< Open an existing file. */
        timing_t close;  /**< Close a file. */
        timing_t search; /**< Find the first or next matching entry. */
        timing_t read;   /**< Sequential reads including EOF. */
        timing_t write;  /**< Sequential writes. */
    } bdos; /**< Standalone guest. */
    struct {
        timing_t read;    /**< Floppy data port reads. */
        timing_t write;   /**< Floppy data port writes. */
        timing_t control; /**< Controller status and control accesses. */
    } floppy; /**< Altair controller. */
} files; /**< Timings for the active file workload. */

uint16_t bench_stop_addr;

#ifndef Z80CTRL_HOST
volatile uint8_t bench_wraps;

/** @brief Extend Timer1 during file workloads. */
ISR(TIMER1_OVF_vect)
{
    if (bench_wraps != UINT8_MAX)
        bench_wraps++;
}
#endif

bool bench_add(timing_t* timing, uint32_t elapsed)
{
    if (elapsed == UINT32_MAX || timing->count == UINT32_MAX || UINT32_MAX - timing->total < elapsed)
        return false;
    timing->total += elapsed;
    timing->count++;
    return true;
}

void bench_report(PGM_P name, timing_t timing)
{
    printf_P(PSTR("BENCH " BENCH_UNIT " %S %lu %lu\n"), name, (unsigned long)timing.count, (unsigned long)timing.total);
#ifndef Z80CTRL_HOST
    uart_flush();
#endif
}

/** @brief Accumulate a long interval, restoring CPU cycles from prescaled ticks.
 * @param timing Destination group.
 * @param elapsed Raw ticks since the start of the operation.
 */
static void file_sample(timing_t* timing, uint32_t elapsed)
{
#ifndef Z80CTRL_HOST
    elapsed = elapsed <= UINT32_MAX / 64 ? elapsed * 64 : UINT32_MAX;
#endif
    if (!bench_add(timing, elapsed))
        mode = IDLE;
}

bench_position_t bench_position(void)
{
#ifdef Z80CTRL_HOST
    return bench_start();
#else
    return bench_dispatch_elapsed(0);
#endif
}

/** @brief Map the current PIP copy phase to its slot in files.copy.
 * @return Index 0 through 3 during an active copy phase, or -1 between phases.
 */
static int8_t copy_index(void)
{
    if (copy_phase == TO_A || copy_phase == TO_K)
        return (int8_t)(copy_phase - TO_A);
    if (copy_phase == RPT_TO_A || copy_phase == RPT_TO_K)
        return (int8_t)(2 + (copy_phase - RPT_TO_A));
    return -1;
}

void bench_disk(bench_disk_op_t op, bench_position_t start)
{
    if (mode != COPY)
        return;
    int8_t idx = copy_index();
    if (idx < 0)
        return;
#ifdef Z80CTRL_HOST
    uint32_t elapsed = bench_elapsed(start);
#else
    uint32_t end = bench_position();
    uint32_t elapsed = end == UINT32_MAX || end < start ? UINT32_MAX : end - start;
#endif
    file_sample(&files.copy[idx].disk[op], elapsed);
}

void bench_bdos(uint8_t function)
{
    if (mode != BDOS_TEST)
        return;
    switch (function) {
    case F_OPEN: pending = &files.bdos.open; break;
    case F_CLOSE: pending = &files.bdos.close; break;
    case F_SFIRST:
    case F_SNEXT: pending = &files.bdos.search; break;
    case F_READ: pending = &files.bdos.read; break;
    case F_WRITE: pending = &files.bdos.write; break;
    }
}

void bench_record(bool write, const uint8_t* name)
{
    if (mode != COPY)
        return;
    /* Ignore CP/M attribute bits and exclude the marker read before PIP. */
    uint8_t file[11];
    for (uint8_t i = 0; i < sizeof file; i++)
        file[i] = name[i] & 0x7f;
    if (copy_phase == MARKER && !write && !memcmp_P(file, PSTR("MARK    TXT"), sizeof file))
        copy_phase = ARMED;
    if (copy_phase == TO_A && !write && !memcmp_P(file, PSTR("DATA    BIN"), sizeof file))
        pending = &dma_read;
    /* PIP writes a temporary extension and renames the file after close. */
    if (copy_phase == TO_K && write && (!memcmp_P(file, PSTR("NET0    "), 8)
                  || !memcmp_P(file, PSTR("NET3    "), 8)))
        pending = &dma_write;
    if (copy_phase == RPT_TO_A && !write && !memcmp_P(file, PSTR("DATA    BIN"), sizeof file))
        pending = &rpt_dma_read;
    if (copy_phase == RPT_TO_K && write && (!memcmp_P(file, PSTR("RPT0    "), 8)
                  || !memcmp_P(file, PSTR("RPT3    "), 8)))
        pending = &rpt_dma_write;
}

void bench_dispatch(uint8_t port, bool read, uint8_t data, uint32_t elapsed)
{
    if (mode == COPY) {
        if (copy_phase >= ARMED && copy_phase < DONE && port == ACIA_DAT_PORT(0) && read && data == '\r')
            copy_phase++;
        /* The HDSK command is followed by six parameter writes and a
         * status read. Account for the complete request. */
        static uint8_t hdsk_cmd, remaining;
        static uint32_t hdsk_elapsed;
#if FEAT_SIMH_HDSK
        if (port == SIMH_HDSK_PORT) {
            if (!read && !remaining && !hdsk_cmd) {
                if (data == 2 || data == 3) {
                    hdsk_cmd = data;
                    remaining = 6;
                    hdsk_elapsed = elapsed;
                }
            } else if (!read && remaining) {
                remaining--;
                hdsk_elapsed += elapsed;
            } else if (read && hdsk_cmd && !remaining) {
                int8_t idx = copy_index();
                if (idx >= 0) {
                    block_times_t* block = &files.copy[idx];
                    file_sample(hdsk_cmd == 2 ? &block->read : &block->write,
                                hdsk_elapsed + elapsed);
                }
                hdsk_cmd = 0;
            } else {
                hdsk_cmd = remaining = 0;
            }
        }
#endif
#if FEAT_BLOCK_DISK
        static uint8_t blk_cmd, blk_left;
        static uint32_t blk_elapsed;
        if (port == CTRL_BASE && !read) {
            if ((data & 0xf0) == CTRL_CMD_BLK_READ && (data & 7) < 7) {
                blk_cmd = data >= CTRL_CMD_BLK_WRITE ? 3 : 2;
                blk_left = 6;
                blk_elapsed = elapsed;
            } else {
                blk_cmd = blk_left = 0;
            }
        } else if (port == CTRL_BASE + 1 && blk_cmd) {
            if (!read && blk_left) {
                blk_left--;
                blk_elapsed += elapsed;
            } else if (read && !blk_left) {
                int8_t idx = copy_index();
                if (idx >= 0) {
                    block_times_t* block = &files.copy[idx];
                    file_sample(blk_cmd == 2 ? &block->read : &block->write,
                                blk_elapsed + elapsed);
                }
                blk_cmd = 0;
            } else {
                blk_cmd = blk_left = 0;
            }
        }
#endif
    }
    if (pending) {
        file_sample(pending, elapsed);
        pending = NULL;
    }
#if FEAT_SIMH_FLOPPY
    if (mode == FLOPPY) {
        if (port == DISK_BASE + 2)
            file_sample(read ? &files.floppy.read : &files.floppy.write, elapsed);
        else if (port == DISK_BASE || port == DISK_BASE + 1)
            file_sample(&files.floppy.control, elapsed);
    }
#endif
    if (mode != GUEST)
        return;
    if (port == CTRL_BASE && !read && !data) {
        guest_batch = !guest_batch;
        free_reply = 0;
        return;
    }
    if (!guest_batch)
        return;

    timing_t* timing;
    if (port == CTRL_BASE && !read && data == 0x3a) {
        free_reply = 7;
        free_elapsed = elapsed;
        return;
    } else if (port == CTRL_BASE + 1 && read && free_reply) {
        free_elapsed += elapsed;
        if (--free_reply)
            return;
        timing = &fgetfree;
        elapsed = free_elapsed;
    } else if (port == CTRL_BASE && (read || data == 1)) {
        timing = read ? &selector_in : &selector_out;
    } else {
        return;
    }
    if (timing->count >= REQUESTS || !bench_add(timing, elapsed))
        mode = IDLE;
}

void bench_watch(uint32_t elapsed)
{
    if (mode == DEBUGGING && !bench_add(&watched, elapsed))
        mode = IDLE;
}

/** @brief Measure timer overhead and check a known delay on the AVR.
 * Only calibration masks interrupts. Leave the SD timeout tick running
 * during bus access and guest execution.
 * @param show Print the empty interval before the direct bus tests.
 * @return True if the timer passed calibration.
 */
static bool calibrate(bool show)
{
    uint32_t overhead = UINT32_MAX;
#ifdef Z80CTRL_HOST
    for (uint8_t i = 0; i < 64; i++) {
        bench_tick_t start = bench_start();
        uint32_t elapsed = bench_elapsed(start);
        if (elapsed < overhead)
            overhead = elapsed;
    }
#else
    TCCR1A = 0;
    TCCR1B = _BV(CS10);
    uint32_t known;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        bench_tick_t start = bench_start();
        overhead = bench_elapsed(start);
        start = bench_start();
        __builtin_avr_delay_cycles(512);
        known = bench_elapsed(start);
    }
    if (known != overhead + 512)
        return false;
#endif
    if (show)
        bench_report(PSTR("timer"), (timing_t){ overhead, 1 });
    return overhead != UINT32_MAX;
}

/** @brief Read an idle port and select alternately marked banks.
 * @return True if all samples and bank checks passed.
 */
static bool ports(void)
{
    int16_t idle = -1;
    DATA_INPUT;
    DATA_WRITE(0xff);
    for (uint16_t p = 0; p < 256; p++) {
#if FEAT_BANKING
        if (mem_type == MEM_512K_RAM && p == MEM_BANK_BASE)
            continue;
        if (mem_type == MEM_512K_ROM_RAM && p >= MEM_BANK_BASE && p < MEM_BANK_BASE + 5)
            continue;
#endif
#if FEAT_SN76489
        if (p == SN76489_PORT)
            continue;
#endif
        if (io_in((uint8_t)p) == 0xff) {
            idle = (int16_t)p;
            break;
        }
    }
    if (idle < 0) {
        DATA_WRITE(0);
        return false;
    }
    timing_t input = { 0 }, output = { 0 };
    bool ok = true;
    while (ok && input.count < SAMPLES) {
        bench_tick_t start = bench_start();
        uint8_t value = io_in(idle);
        uint32_t elapsed = bench_elapsed(start);
        ok = value == 0xff && bench_add(&input, elapsed);
    }
    DATA_WRITE(0);
    if (!ok)
        return false;
    bench_report(PSTR("port-in"), input);

#if FEAT_BANKING
    if (mem_type == MEM_512K_RAM || mem_type == MEM_512K_ROM_RAM) {
        /* Address 4000h maps to different physical pages in the two windows. */
        uint8_t saved[2], pattern[] = { 0x5a, 0xa5 };
        for (uint8_t i = 0; i < 2; i++) {
            uint32_t addr = 0x4000 + i * 0x10000UL;
            mem_read_banked(addr, &saved[i], 1);
            mem_write_banked(addr, &pattern[i], 1);
        }
        while (ok && output.count < SAMPLES) {
            uint8_t bank = output.count & 1;
            uint8_t port, mapping;
            if (mem_type == MEM_512K_RAM) {
                port = MEM_BANK_BASE;
                mapping = bank ? 0x32 : 0x10;
            } else {
                port = MEM_BANK_BASE + 1;
                mapping = bank ? 5 : 1;
            }
            bench_tick_t start = bench_start();
            uint8_t sent = io_out(port, mapping);
            uint32_t elapsed = bench_elapsed(start);
            uint8_t value = 0;
            mem_read16(0x4000, &value, 1);
            ok = sent && value == pattern[bank] && bench_add(&output, elapsed);
        }
        for (uint8_t i = 0; i < 2; i++)
            mem_write_banked(0x4000 + i * 0x10000UL, &saved[i], 1);
        if (ok)
            bench_report(PSTR("port-out"), output);
    }
#endif
    return ok;
}

/** @brief Time transfers with preparation, guard checks and restoration outside the timer.
 * @param addr Start address in the first window, with room for a guard before it.
 * @param len Byte count from 1 through BLOCK.
 * @param read_name Read label in program memory, or NULL to skip timed reads.
 * @param write_name Write label in program memory.
 * @return True if all samples and the readback after restoration passed.
 */
static bool transfer(uint16_t addr, uint16_t len, PGM_P read_name, PGM_P write_name)
{
    uint8_t saved[BLOCK + 2], expected[BLOCK + 2], actual[BLOCK + 2];
    uint16_t span = len + 2;
    bool crosses = (uint32_t)addr + len > 0x10000UL;
    mem_read_banked(addr - 1, saved, span);
    memcpy(expected, saved, span);
    for (uint16_t i = 1; i <= len; i++)
        expected[i] = (uint8_t)(i ^ (i >> 8) ^ 0x5a);

    timing_t reads = { 0 }, writes = { 0 };
    bool ok = true;
    while (ok && writes.count < SAMPLES) {
        for (uint16_t i = 1; i <= len; i++)
            expected[i] ^= 0xff;
        mem_bank_addr(0);
        bench_tick_t start = bench_start();
        if (crosses)
            mem_write_banked(addr, expected + 1, len);
        else
            mem_write16(addr, expected + 1, len);
        ok = bench_add(&writes, bench_elapsed(start));
        mem_read_banked(addr - 1, actual, span);
        if (!ok || memcmp(actual, expected, span)) {
            ok = false;
            break;
        }

        if (read_name == NULL)
            continue;
        memset(actual, 0, span);
        mem_bank_addr(0);
        start = bench_start();
        if (crosses)
            mem_read_banked(addr, actual + 1, len);
        else
            mem_read16(addr, actual + 1, len);
        ok = bench_add(&reads, bench_elapsed(start)) && !memcmp(actual + 1, expected + 1, len);
    }
    mem_write_banked(addr - 1, saved, span);
    mem_read_banked(addr - 1, actual, span);
    if (!ok || memcmp(saved, actual, span))
        return false;
    if (read_name != NULL)
        bench_report(read_name, reads);
    bench_report(write_name, writes);
    return true;
}

/** @brief Stop accepting guest timings and halt Timer1 on the AVR. */
void bench_disarm(void)
{
    mode = IDLE;
    pending = NULL;
#ifndef Z80CTRL_HOST
    TCCR1B = 0;
    TIMSK1 &= ~_BV(TOIE1);
#endif
}

/** @brief Check that a long SD wait can span multiple Timer1 periods.
 * @return True if a forced wrap was counted and the long timer is ready.
 */
bool bench_start_long(void)
{
    if (!calibrate(false))
        return false;
#ifndef Z80CTRL_HOST
    TCCR1B = 0;
    bench_tick_t start = bench_dispatch_start();
    TCNT1 = UINT16_MAX - 64;
    TIMSK1 |= _BV(TOIE1);
    TCCR1B = _BV(CS10);
    __builtin_avr_delay_cycles(512);
    TCCR1B = 0;
    uint32_t elapsed = bench_dispatch_elapsed(start);
    if (elapsed < 65536UL || elapsed >= 131072UL)
        return false;
    TCCR1B = _BV(CS11) | _BV(CS10);
#endif
    return true;
}

/** @brief Time one debugger call per sample, checking the final opcode address.
 * @param pc Address of the previous stop.
 * @param hits Number of fetches to count in each call.
 * @param[out] timing Total elapsed time and number of fetches.
 * @return True if every stop matched the NOP sequence.
 */
static bool steps(uint16_t pc, uint8_t hits, timing_t* timing)
{
    for (uint8_t i = 0; i < STEPS; i++) {
        bench_tick_t start = bench_start();
        z80_debug(hits);
        uint32_t elapsed = bench_elapsed(start);
        pc += hits;
        if (bench_stop_addr != pc || !bench_add(timing, elapsed))
            return false;
    }
    timing->count *= hits;
    return true;
}

/** @brief Compare single steps, counted breakpoints and watched NOPs.
 * @return True after all stops and watch samples have been checked.
 */
static bool debugger(void)
{
    enum { BASE = 0x1000, LAST = BASE + STEPS * (HITS + 2) };
    for (uint8_t i = 0; i < DEBUGCNT; i++)
        if (range_enabled(&breaks[i]) || range_enabled(&watches[i]))
            return false;

    /* Stop on HALT even if a breakpoint is missed. Preserve the reset
     * vector and scratch RAM while the debugger owns the bus. */
    uint8_t program[LAST - BASE + 2] = { 0 };
    uint8_t saved[sizeof program], vector[3];
    program[sizeof program - 1] = 0x76;
    mem_bank_addr(0);
    mem_read16(0, vector, sizeof vector);
    mem_read16(BASE, saved, sizeof saved);
    mem_write16(BASE, program, sizeof program);
    uint8_t mask = get_haltmask();
    set_haltmask(mask | HALT);
    breaks[OPFETCH] = (range){ BASE, LAST };
    timing_t single = { 0 }, counted = { 0 };
    watched = (timing_t){ 0 };
    bench_stop_addr = 0;
    mode = DEBUGGING;
#ifndef Z80CTRL_HOST
    uart_flush();
#endif
    z80_debug_from(BASE);
    bool ok = bench_stop_addr == BASE && steps(BASE, 1, &single)
        && steps(BASE + STEPS, HITS, &counted);
    if (ok) {
        watches[OPFETCH] = (range){ LAST - STEPS + 1, LAST };
        z80_debug(STEPS);
        ok = mode == DEBUGGING && bench_stop_addr == LAST && watched.count == STEPS;
    }
    watches[OPFETCH] = breaks[OPFETCH] = (range)RANGE_DISABLED;
    set_haltmask(mask);
    mem_write16(BASE, saved, sizeof saved);
    mem_write16(0, vector, sizeof vector);
    if (ok) {
        bench_report(PSTR("debug-step"), single);
        bench_report(PSTR("debug-break"), counted);
        bench_report(PSTR("debug-watch"), watched);
    }
    return ok;
}

void cli_bench(int argc, char* argv[])
{
    if (argc == 2 && !strcasecmp_P(argv[1], PSTR("report"))) {
        bool records = mode == COPY && copy_phase == DONE
            && dma_read.count == RECORDS && dma_write.count == RECORDS
            && rpt_dma_read.count == RECORDS && rpt_dma_write.count == RECORDS;
        bool complete = mode == GUEST && selector_out.count == REQUESTS && selector_in.count == REQUESTS
            && fgetfree.count == REQUESTS;
        bool bdos = mode == BDOS_TEST, floppy = mode == FLOPPY;
        bench_disarm();
        if (bdos) {
            bench_report(PSTR("bdos-open"), files.bdos.open);
            bench_report(PSTR("bdos-close"), files.bdos.close);
            bench_report(PSTR("bdos-search"), files.bdos.search);
            bench_report(PSTR("bdos-read"), files.bdos.read);
            bench_report(PSTR("bdos-write"), files.bdos.write);
            return;
        }
        if (floppy) {
            bench_report(PSTR("floppy-read"), files.floppy.read);
            bench_report(PSTR("floppy-write"), files.floppy.write);
            bench_report(PSTR("floppy-control"), files.floppy.control);
            return;
        }
        if (records) {
            bench_report(PSTR("dma-read"), dma_read);
            bench_report(PSTR("dma-write"), dma_write);
            bench_report(PSTR("rpt-dma-read"), rpt_dma_read);
            bench_report(PSTR("rpt-dma-write"), rpt_dma_write);
            static const char p0[] PROGMEM = "ka";
            static const char p1[] PROGMEM = "ak";
            static const char p2[] PROGMEM = "rpt-ka";
            static const char p3[] PROGMEM = "rpt-ak";
            static const PGM_P const prefixes[4] PROGMEM = { p0, p1, p2, p3 };
            for (uint8_t i = 0; i < 4; i++) {
                const block_times_t* block = &files.copy[i];
                PGM_P prefix = (PGM_P)pgm_read_ptr(&prefixes[i]);
                static const char s0[] PROGMEM = "read";
                static const char s1[] PROGMEM = "write";
                static const char s2[] PROGMEM = "back";
                static const char s3[] PROGMEM = "forward";
                static const char s4[] PROGMEM = "sync";
                static const PGM_P const suffixes[5] PROGMEM = { s0, s1, s2, s3, s4 };
                const timing_t* vals[5] = {
                    &block->read, &block->write,
                    &block->disk[BENCH_BACK], &block->disk[BENCH_FORWARD], &block->disk[BENCH_SYNC]
                };
                for (uint8_t j = 0; j < 5; j++) {
                    PGM_P suffix = (PGM_P)pgm_read_ptr(&suffixes[j]);
                    printf_P(PSTR("BENCH " BENCH_UNIT " %S-%S %lu %lu\n"), prefix, suffix,
                             (unsigned long)vals[j]->count, (unsigned long)vals[j]->total);
                }
            }
#ifndef Z80CTRL_HOST
            uart_flush();
#endif
            return;
        }
        if (!complete) {
            printf_P(PSTR("FAIL: incomplete benchmark\n"));
            return;
        }
        bench_report(PSTR("selector-out"), selector_out);
        bench_report(PSTR("selector-in"), selector_in);
        bench_report(PSTR("fgetfree"), fgetfree);
        return;
    }

    bench_disarm();
    if (base_addr || GET_BUSACK) {
        printf_P(PSTR("FAIL: bench requires base zero and bus ownership\n"));
        return;
    }
    if (argc == 2) {
        if (!strcasecmp_P(argv[1], PSTR("records")))
            mode = COPY;
        else if (!strcasecmp_P(argv[1], PSTR("bdos")))
            mode = BDOS_TEST;
#if FEAT_SIMH_FLOPPY
        else if (!strcasecmp_P(argv[1], PSTR("floppy")))
            mode = FLOPPY;
#endif
        if (mode != IDLE && bench_start_long()) {
            memset(&files, 0, sizeof files);
            dma_read = dma_write = rpt_dma_read = rpt_dma_write = (timing_t){ 0 };
            copy_phase = MARKER;
            return;
        }
        bool ok = calibrate(false) &&
            ((!strcasecmp_P(argv[1], PSTR("debug")) && debugger()) ||
             (!strcasecmp_P(argv[1], PSTR("micro")) && bench_micro()));
        bench_disarm();
        if (!ok)
            printf_P(PSTR("FAIL: benchmark option, timer or debugger\n"));
        return;
    }
    bool ok = calibrate(true) && ports()
        && transfer(0x4000, 1, PSTR("read-byte"), PSTR("write-byte"))
        && transfer(0x4000, RECORD, PSTR("read-record"), PSTR("write-record"))
        && transfer(0x40c0, RECORD, PSTR("read-page"), PSTR("write-page"))
        && transfer(0x7fc0, RECORD, PSTR("read-bank"), PSTR("write-bank"))
        && transfer(0xffc0, RECORD, PSTR("read-window"), PSTR("write-window"))
        && transfer(0x4064, BLOCK, NULL, PSTR("write-block-4064"))
        && transfer(0x406c, BLOCK, NULL, PSTR("write-block-406c"));
    mem_bank_addr(0);
    DATA_WRITE(0);
    if (!ok) {
        bench_disarm();
        printf_P(PSTR("FAIL: bus or timer benchmark\n"));
        return;
    }
    selector_in = selector_out = fgetfree = (timing_t){ 0 };
    guest_batch = false;
    free_reply = 0;
    mode = GUEST;
}

#endif
