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
 * @brief Checked timings for raw bus and FatFs operations.
 */

#include "../lib/emulation/emulation_config.h"

#if FEAT_BENCHMARK

#include <string.h>

#include "benchmark.h"
#include "bus.h"
#include "ff.h"
#include "harvard.h"

/** @brief Keep an expression live in a register across a compiler barrier. */
#define USE(x) __asm__ __volatile__("" : : "r"(x) : "memory")
/** @brief Unroll eight operations between loop branches. */
#define TIMES8(op) do { op; op; op; op; op; op; op; op; } while (0)
/** @brief Time and report 128 bus operations with the same loop control. */
#define BUS_TEST(name, op) do { \
    bench_tick_t start = bench_start(); \
    for (uint8_t i = 0; i < 16; i++) { \
        USE(i); \
        TIMES8(op); \
    } \
    uint32_t ticks = bench_elapsed(start); \
    if (ticks == UINT32_MAX) \
        ok = false; \
    bench_report(PSTR(name), (timing_t){ ticks, 128 }); \
} while (0)

/** @brief Exercise bus signals with the Z80 held and all writes unselected.
 * @return True if bus ownership, readbacks and timer intervals were valid.
 */
static bool bus_primitives(void)
{
    if (GET_BUSACK || !GET_RD || !GET_WR || !GET_MREQ || !GET_IORQ)
        return false;
    bool ok = true;
    uint16_t saved_addr = ADDR_READ;
    DATA_INPUT;
    ADDR_WRITE(0x4055);
    /* The index operand keeps the empty measurement's loop present. */
    BUS_TEST("empty", USE(i));
    BUS_TEST("wait", USE((uint8_t)GET_WAIT));
    BUS_TEST("busack", USE((uint8_t)GET_BUSACK));
    BUS_TEST("busrq", USE((uint8_t)GET_BUSRQ));
    BUS_TEST("ioxint", USE((uint8_t)GET_IOXINT));
    BUS_TEST("rd", USE((uint8_t)GET_RD));
    BUS_TEST("wr", USE((uint8_t)GET_WR));
    BUS_TEST("addrlo-read", USE((uint8_t)ADDRLO_READ));
    BUS_TEST("addrlo-write", ADDRLO_WRITE(0x55));
    BUS_TEST("addrhi-read", USE((uint8_t)ADDRHI_READ));
    BUS_TEST("addrhi-write", ADDRHI_WRITE(0x40));
    BUS_TEST("addr-read", USE((uint16_t)ADDR_READ));
    BUS_TEST("addr-write", ADDR_WRITE(0x4055));
    ok &= ADDR_READ == 0x4055;
    BUS_TEST("mreq", USE((uint8_t)GET_MREQ));
    BUS_TEST("iorq", USE((uint8_t)GET_IORQ));
    BUS_TEST("mreq-pair", do { MREQ_LO; MREQ_HI; } while (0));
    /* No read/write strobes during direction changes. */
    BUS_TEST("data-turn", do { DATA_OUTPUT; DATA_INPUT; } while (0));
    DATA_WRITE(0x5a);
    DATA_OUTPUT;
    BUS_TEST("data-write", DATA_WRITE(0x5a));
    ok &= DATA_READ == 0x5a;
    /* Both request strobes inactive. No RAM or I/O device selected. */
    BUS_TEST("wr-pair", do { WR_LO; WR_HI; } while (0));
    DATA_INPUT;
    DATA_WRITE(0);
    BUS_TEST("rd-pair", do { RD_LO; RD_HI; } while (0));
    /* Sample memory with the Z80 held, and deassert /RD before UART. */
    MREQ_LO;
    RD_LO;
    bench_tick_t start = bench_start();
    for (uint8_t i = 0; i < 16; i++) {
        USE(i);
        TIMES8(USE((uint8_t)DATA_READ));
    }
    uint32_t ticks = bench_elapsed(start);
    RD_HI;
    MREQ_HI;
    bench_report(PSTR("data-read"), (timing_t){ ticks, 128 });
    ADDR_WRITE(saved_addr);
    return ok && ticks != UINT32_MAX && !GET_BUSACK
        && GET_RD && GET_WR && GET_MREQ && GET_IORQ;
}

/** @brief Time a FatFs call and update cleanup state on success. */
#define FILE_SAMPLE_STATE(index, call, on_success) do { \
    bench_tick_t start = bench_dispatch_start(); \
    FRESULT result = (call); \
    uint32_t ticks = bench_dispatch_elapsed(start); \
    if (result != FR_OK) \
        goto fail; \
    on_success; \
    if (!bench_add(&times[index], ticks)) \
        goto fail; \
} while (0)

/** @brief Time a FatFs call that leaves file ownership unchanged. */
#define FILE_SAMPLE(index, call) FILE_SAMPLE_STATE(index, call, (void)0)

/** @brief Time scratch file operations and read-only access to two image drives.
 * @return True if all operations, readbacks and scratch cleanup succeeded.
 */
static bool file_primitives(void)
{
    const char* path = "/TESTS/WORK/Z8TIME.TMP";
    FIL file;
    FILINFO info;
    uint8_t buf[512];
    UINT n;
    timing_t times[15] = { 0 };
    bool opened = false, created = false;

    if (!bench_start_long())
        return false;
    if (f_open(&file, path, FA_READ | FA_WRITE | FA_CREATE_NEW) != FR_OK)
        return false;
    created = opened = true;

    /* Allocate the file before timing writes to existing sectors. */
    for (uint8_t i = 0; i < 16; i++) {
        for (uint16_t j = 0; j < sizeof buf; j++)
            buf[j] = (uint8_t)(i + j);
        if (f_write(&file, buf, sizeof buf, &n) != FR_OK || n != sizeof buf)
            goto fail;
    }
    if (f_sync(&file) != FR_OK || f_lseek(&file, 0) != FR_OK)
        goto fail;
    for (uint8_t i = 0; i < 16; i++) {
        for (uint16_t j = 0; j < sizeof buf; j++)
            buf[j] = (uint8_t)(i + j + 1);
        FILE_SAMPLE(0, f_write(&file, buf, sizeof buf, &n));
        if (n != sizeof buf)
            goto fail;
        FILE_SAMPLE(1, f_sync(&file));
    }
    if (f_lseek(&file, 0) != FR_OK)
        goto fail;
    for (uint8_t i = 0; i < 16; i++) {
        if (f_read(&file, buf, sizeof buf, &n) != FR_OK || n != sizeof buf)
            goto fail;
        for (uint16_t j = 0; j < sizeof buf; j++)
            if (buf[j] != (uint8_t)(i + j + 1))
                goto fail;
    }

    if (f_lseek(&file, 0) != FR_OK)
        goto fail;
    for (uint8_t i = 0; i < 64; i++) {
        memset(buf, i, 128);
        FILE_SAMPLE(2, f_write(&file, buf, 128, &n));
        if (n != 128)
            goto fail;
    }
    FILE_SAMPLE_STATE(3, f_close(&file), opened = false);
    for (uint8_t i = 0; i < 8; i++) {
        FILE_SAMPLE(4, f_stat(path, &info));
        if (info.fsize != 8192)
            goto fail;
        FILE_SAMPLE_STATE(5, f_open(&file, path, FA_READ), opened = true);
        FILE_SAMPLE_STATE(6, f_close(&file), opened = false);
    }
    if (f_open(&file, path, FA_READ) != FR_OK)
        goto fail;
    opened = true;
    for (uint8_t i = 0; i < 64; i++) {
        FILE_SAMPLE(7, f_read(&file, buf, 128, &n));
        if (n != 128)
            goto fail;
        for (uint8_t j = 0; j < 128; j++)
            if (buf[j] != i)
                goto fail;
    }
    if (f_lseek(&file, 0) != FR_OK)
        goto fail;
    /* Read across the boundaries of the 128-byte patterns. */
    for (uint8_t i = 0; i < 32; i++) {
        FILE_SAMPLE(8, f_read(&file, buf, 137, &n));
        if (n != 137)
            goto fail;
        for (uint8_t j = 0; j < 137; j++)
            if (buf[j] != (i * 137u + j) / 128)
                goto fail;
    }
    if (f_close(&file) != FR_OK)
        goto fail;
    opened = false;
    if (f_unlink(path) != FR_OK)
        goto fail;
    created = false;
    if (f_stat(path, &info) != FR_NO_FILE)
        goto fail;

    /* Open a separate read-only handle without moving any mounted image's cursor. */
    if (f_open(&file, "/ROMWBW/HD0.IMG", FA_READ) != FR_OK)
        goto fail;
    opened = true;
    if (f_size(&file) < 51264UL * 512)
        goto fail;
    for (uint8_t k = 0; k < 2; k++) {
        uint32_t base = (k ? 51232UL : 2080UL) * 512;
        uint32_t end = base + 16UL * 512;
        if (f_lseek(&file, base) != FR_OK)
            goto fail;
        for (uint8_t i = 0; i < 16; i++) {
            FILE_SAMPLE(9 + k, f_read(&file, buf, sizeof buf, &n));
            if (n != sizeof buf)
                goto fail;
        }
        for (uint8_t i = 0; i < 3; i++) {
            FILE_SAMPLE(11 + k, f_lseek(&file, base));
            if (f_tell(&file) != base)
                goto fail;
            FILE_SAMPLE(13 + k, f_lseek(&file, end));
            if (f_tell(&file) != end)
                goto fail;
        }
    }
    if (f_close(&file) != FR_OK)
        goto fail;
    bench_disarm();

#ifndef Z80CTRL_HOST
    /* Convert the divide-by-64 timer's ticks to CPU cycles. */
    for (uint8_t i = 0; i < sizeof times / sizeof times[0]; i++) {
        if (times[i].total > UINT32_MAX / 64)
            return false;
        times[i].total *= 64;
    }
#endif
    bench_report(PSTR("write512"), times[0]);
    bench_report(PSTR("sync"), times[1]);
    bench_report(PSTR("write128"), times[2]);
    bench_report(PSTR("close-dirty"), times[3]);
    bench_report(PSTR("stat"), times[4]);
    bench_report(PSTR("open"), times[5]);
    bench_report(PSTR("close-clean"), times[6]);
    bench_report(PSTR("read128"), times[7]);
    bench_report(PSTR("read137"), times[8]);
    bench_report(PSTR("read512-0"), times[9]);
    bench_report(PSTR("read512-3"), times[10]);
    bench_report(PSTR("back-0"), times[11]);
    bench_report(PSTR("back-3"), times[12]);
    bench_report(PSTR("forward-0"), times[13]);
    bench_report(PSTR("forward-3"), times[14]);
    return true;

fail:
    if (opened)
        f_close(&file);
    if (created)
        f_unlink(path);
    return false;
}

bool bench_micro(void)
{
    return bus_primitives() && file_primitives();
}

#endif
