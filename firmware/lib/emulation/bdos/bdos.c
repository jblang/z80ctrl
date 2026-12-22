/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2026 J.B. Langston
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

/*
 * Credit to RunCPM https://github.com/MockbaTheBorg/RunCPM for showing me
 * that emulating BDOS on a FAT filesystem was possible, and for serving as
 * a sanity check to help me understand BDOS behavior when I wasn't sure
 * from reading the BDOS assembly code.  No code has been copied though.
 */

/**
 * @file
 * @ingroup guest
 * @brief Decode BDOS mailbox requests and return replies to the guest.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "internal.h"
#include "calendar.h"
#include "compiler.h"
#include "harvard.h"
#include "memory.h"
#if FEAT_BENCHMARK
#include "../../../include/benchmark.h"
#endif

#if FEAT_CPM_FAT
/** @brief Guest memory and write-protection requirements for file calls. */
static const uint8_t call_flags[F_WRITEZF + 1] PROGMEM = {
    [F_OPEN] = BDOS_F_FCB,
    [F_CLOSE] = BDOS_F_FCB | BDOS_F_BOUND,
    [F_SFIRST] = BDOS_F_FCB,
    [F_DELETE] = BDOS_F_FCB | BDOS_F_WRITE,
    [F_READ] = BDOS_F_FCB | BDOS_F_READ_RECORD | BDOS_F_BOUND,
    [F_WRITE] = BDOS_F_FCB | BDOS_F_WRITE | BDOS_F_WRITE_RECORD | BDOS_F_BOUND,
    [F_MAKE] = BDOS_F_FCB | BDOS_F_WRITE,
    [F_RENAME] = BDOS_F_FCB | BDOS_F_WRITE,
    [F_ATTRIB] = BDOS_F_FCB | BDOS_F_WRITE,
    [F_READRAND] = BDOS_F_FCB | BDOS_F_RAND | BDOS_F_READ_RECORD | BDOS_F_BOUND,
    [F_WRITERAND] = BDOS_F_FCB | BDOS_F_WRITE | BDOS_F_RAND | BDOS_F_WRITE_RECORD | BDOS_F_BOUND,
    [F_SIZE] = BDOS_F_FCB,
    [F_RANDREC] = BDOS_F_FCB | BDOS_F_RAND,
    [F_WRITEZF] = BDOS_F_FCB | BDOS_F_WRITE | BDOS_F_RAND | BDOS_F_WRITE_RECORD | BDOS_F_BOUND,
};

/** @brief Look up the guest memory and access requirements of a call.
 * @param func BDOS function number.
 * @return Flags for enabled FCB calls, or zero for other requests.
 */
static uint8_t request_flags(uint8_t func)
{
    if (func <= F_WRITEZF)
        return pgm_read_byte(&call_flags[func]);
    if (FEAT_CPNET_FAT_CPM3 && func == F_TRUNC)
        return BDOS_F_FCB | BDOS_F_RAND | BDOS_F_WRITE;
    if (FEAT_BDOS_FAT_FILE_STAMP_WRITE && func == F_SETSTAMP)
        return BDOS_F_FCB | BDOS_F_BOUND | BDOS_F_WRITE;
    return 0;
}

/** @brief Check the guest FCB span and read only the fields needed as input.
 * @param mb Request giving the guest address and operation.
 * @param flags Access requirements of this operation.
 * @param[out] fcb Decoded FCB with unused random record bytes cleared.
 * @return False if the input or reply would wrap past the end of RAM.
 */
static bool read_fcb(const bdos_mailbox_t* mb, uint8_t flags, fcb_t* fcb)
{
    bool random = flags & BDOS_F_RAND;
    uint8_t length = random ? sizeof *fcb : FCB_SEQ_SIZE;
    bool full_reply = mb->func == F_SIZE ||
        (!launch_standalone() && (mb->func == F_OPEN || mb->func == F_MAKE));
    uint8_t required = full_reply ? sizeof *fcb : length;
    if (mb->de > UINT16_MAX - (required - 1))
        return false;
    mem_read16(mb->de, fcb, length);
    if (!random)
        fcb->r0 = fcb->r1 = fcb->r2 = 0;
    return true;
}

/** @brief Transfer a clock value using the selected guest format.
 * @param mb Clock function and guest buffer addresses.
 * @return Guest status for the selected clock service.
 */
static uint16_t clock_request(const bdos_mailbox_t* mb)
{
#if FEAT_CPNET_FAT
    if (mb->func == S_GETTIME) {
        uint8_t time[5] = {0};
        if (mb->dma > UINT16_MAX - (sizeof time - 1))
            return BDOS_ERROR;
        calendar_get_cpm3(time);
        mem_write16(mb->dma, time, sizeof time);
        return BDOS_OK;
    }
#endif
    zsdos_clock_t clock;
    if (mb->de > UINT16_MAX - (sizeof clock - 1))
        return BDOS_ERROR;
    if (mb->func == BDOS_CLOCK_WRITE) {
        if (!FEAT_BDOS_FAT_CLOCK_SET)
            return BDOS_ERROR;
        mem_read16(mb->de, &clock, sizeof clock);
        return calendar_set_zsdos(&clock) ? 1 : BDOS_ERROR;
    }
    if (!calendar_get_zsdos(&clock))
        return BDOS_ERROR;
    mem_write16(mb->de, &clock, sizeof clock);
    return 1;
}

NOINLINE void bdos_execute(uint16_t addr)
{
    bdos_mailbox_t mb;
    fcb_t curfcb;
    fcb_t* fcb = NULL;
    mem_read16(addr, &mb, sizeof mb);
    mb.ret = BDOS_ERROR;
    mb.count = 0;
    if (!FEAT_CPNET_FAT && !launch_standalone())
        goto reply;
    if (!launch_standalone())
        mb.error_mode = 1;

    uint8_t flags = request_flags(mb.func);
    if (flags & BDOS_F_FCB) {
        if (!read_fcb(&mb, flags, &curfcb))
            goto reply;
        fcb = &curfcb;
    }
#if FEAT_DEBUG_BDOS
    if (bdos_debug)
        error_log(PSTR("Before"), &mb, fcb);
#endif

    if (fcb) {
        drive_t drive;
        if (!drive_select(&drive, &mb, fcb, flags))
            goto reply;
        if (flags & (BDOS_F_READ_RECORD | BDOS_F_WRITE_RECORD))
            mb.ret = record_request(drive.root, &mb, fcb, flags);
        else if (mb.func == F_SFIRST)
            mb.ret = search_request(&drive, &mb, fcb);
        else
            mb.ret = metadata_request(drive.root, drive.readonly, &mb, fcb, flags);
    } else {
        switch (mb.func) {
        case BDOS_PROBE:
            mb.ret = BDOS_REVISION;
            break;
        case F_SNEXT:
            mb.ret = search_request(NULL, &mb, NULL);
            break;
#if FEAT_CPNET_FAT
        case S_GETTIME:
#endif
        case BDOS_CLOCK_READ:
        case BDOS_CLOCK_WRITE:
            mb.ret = clock_request(&mb);
            break;
        case F_SETSTAMP:
            break;  /* Disabled stamp writes have no FCB. */
        default:
            mb.ret = drive_request(&mb);
            break;
        }
    }
reply:
#if FEAT_BENCHMARK
    bench_bdos(mb.func);
    if (mb.ret == BDOS_OK && (mb.func == F_READ || mb.func == F_WRITE))
        bench_record(mb.func == F_WRITE, curfcb.fn);
#endif
#if FEAT_DEBUG_BDOS
    if (bdos_debug)
        error_log(PSTR("After"), &mb, fcb);
#endif

    /* Aligned copy of the result for writing just the packed return field. */
    mem_write16(addr + offsetof(bdos_mailbox_t, ret),
                (const uint8_t*)&mb + offsetof(bdos_mailbox_t, ret), sizeof mb.ret + sizeof mb.count);
}
#endif
