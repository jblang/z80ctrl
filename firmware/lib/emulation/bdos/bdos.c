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
    if (FEAT_CPNET_FAT && func == F_TRUNC)
        return BDOS_F_FCB | BDOS_F_RAND | BDOS_F_WRITE;
    if (FEAT_BDOS_FAT && func == F_SETSTAMP)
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
        if (!FEAT_BDOS_FAT || !FEAT_RTC)
            return BDOS_ERROR;
        mem_read16(mb->de, &clock, sizeof clock);
        return calendar_set_zsdos(&clock) ? 1 : BDOS_ERROR;
    }
    if (!calendar_get_zsdos(&clock))
        return BDOS_ERROR;
    mem_write16(mb->de, &clock, sizeof clock);
    return 1;
}

/** @brief Execute a decoded BDOS request using live guest data.
 * @param[in,out] mb Inputs and resulting status and directory count.
 * @param flags Memory and access requirements for this function.
 */
static void dispatch(bdos_mailbox_t* mb, uint8_t flags)
{
    fcb_t curfcb;
    fcb_t* fcb = NULL;
    mb->ret = BDOS_ERROR;
    mb->count = 0;
    if (!FEAT_CPNET_FAT && !launch_standalone())
        goto reply;
    if (!launch_standalone())
        mb->error_mode = 1;

    if (flags & BDOS_F_FCB) {
        if (!read_fcb(mb, flags, &curfcb))
            goto reply;
        fcb = &curfcb;
    }
#if FEAT_DEBUG_BDOS
    if (bdos_debug)
        error_log(PSTR("Before"), mb, fcb);
#endif

    if (fcb) {
        drive_t drive;
        if (!drive_select(&drive, mb, fcb, flags))
            goto reply;
        if (flags & (BDOS_F_READ_RECORD | BDOS_F_WRITE_RECORD))
            mb->ret = record_request(drive.root, mb, fcb, flags);
        else if (mb->func == F_SFIRST)
            mb->ret = search_request(&drive, mb, fcb);
        else
            mb->ret = metadata_request(drive.root, drive.readonly, mb, fcb, flags);
    } else {
        switch (mb->func) {
        case BDOS_PROBE:
            mb->ret = BDOS_REVISION;
            break;
        case F_SNEXT:
            mb->ret = search_request(NULL, mb, NULL);
            break;
#if FEAT_CPNET_FAT
        case S_GETTIME:
#endif
        case BDOS_CLOCK_READ:
        case BDOS_CLOCK_WRITE:
            mb->ret = clock_request(mb);
            break;
        case F_SETSTAMP:
            break;  /* Disabled stamp writes have no FCB. */
        default:
            mb->ret = drive_request(mb);
            break;
        }
    }
reply:
#if FEAT_BENCHMARK
    bench_bdos(mb->func);
    if (mb->ret == BDOS_OK && (mb->func == F_READ || mb->func == F_WRITE))
        bench_record(mb->func == F_WRITE, curfcb.fn);
#endif
#if FEAT_DEBUG_BDOS
    if (bdos_debug)
        error_log(PSTR("After"), mb, fcb);
#endif
    return;
}

void bdos_execute(uint16_t addr)
{
    bdos_mailbox_t mb;
    mem_read16(addr, &mb, sizeof mb);
    dispatch(&mb, request_flags(mb.func));
    mem_write16(addr + offsetof(bdos_mailbox_t, ret), &mb.ret, 3);
}

/** @brief Persistent BDOS addresses and client state. */
static bdos_mailbox_t control_state = {.dma = 0x80};
/** @brief Whether the FCB address setter completed. */
static bool fcb_valid;
/** @brief Whether the DMA address is usable, initially 0080h. */
static bool dma_valid = true;
/** @brief A reset must complete successfully before another file operation. */
static bool reset_pending;

void bdos_control_reset(void)
{
    control_state = (bdos_mailbox_t){.dma = 0x80};
    fcb_valid = false;
    dma_valid = true;
    reset_pending = false;
}

void bdos_control_pending_reset(void)
{
    reset_pending = true;
}

void bdos_control_start(uint8_t cmd)
{
    if (cmd == 0x51)
        fcb_valid = false;
    if (cmd == 0x52)
        dma_valid = false;
}


void bdos_control_set(uint8_t cmd, uint16_t value)
{
    if (cmd == 0x51) {
        control_state.de = value;
        fcb_valid = true;
    } else {
        control_state.dma = value;
        dma_valid = true;
    }
}

void bdos_control_execute(uint8_t cmd, uint8_t* data)
{
    uint16_t word;
    bdos_mailbox_t mb = control_state;
    static const uint8_t records[] = {F_READ, F_WRITE, F_READRAND, F_WRITERAND};
    mb.func = cmd == 0x50 ? data[0] : records[cmd - 0x54];
    mb.ret = 0xff;
    mb.count = 0;
    if (!FEAT_CPNET_FAT && !launch_standalone())
        goto result;
    if (!launch_standalone())
        mb.error_mode = 1;
    word = data[1] | (uint16_t)data[2] << 8;
    switch (mb.func) {
    case 14: case 101: case 37: case 39: case 0x80: case 0x81:
        mb.de = word;
        break;
    case 105: case 103: mb.dma = word; break;
    case 15: case 22:
        if (launch_standalone()) mb.usernum = data[1];
        break;
    case 17:
        mb.usernum = data[1];
        if (!launch_standalone()) mb.curdrv = data[2];
        break;
    case 18:
        if (!launch_standalone()) mb.usernum = data[1];
        break;
    case 28:
        control_state.rodsk = data[1];
        mb.ret = 0;
        goto result;
    case 45:
        control_state.error_mode = data[1];
        mb.ret = 0;
        goto result;
    }
    uint8_t flags = request_flags(mb.func);
    if ((reset_pending && ((flags & BDOS_F_FCB) || mb.func == F_SNEXT)) ||
        ((flags & BDOS_F_FCB) && !fcb_valid) ||
        (((flags & (BDOS_F_READ_RECORD | BDOS_F_WRITE_RECORD)) ||
          mb.func == F_SFIRST || mb.func == F_SNEXT) && !dma_valid)) {
        mb.ret = 0x01ff;
        goto result;
    }
    if ((flags & (BDOS_F_READ_RECORD | BDOS_F_WRITE_RECORD)) &&
        mb.dma > UINT16_MAX - 127) {
        mb.ret = 0x01ff;
        goto result;
    }
    if ((flags & BDOS_F_FCB) && mb.de > UINT16_MAX -
        ((flags & BDOS_F_RAND || mb.func == F_SIZE ||
          (!launch_standalone() && (mb.func == F_OPEN || mb.func == F_MAKE))) ?
         sizeof(fcb_t) - 1 : FCB_SEQ_SIZE - 1)) {
        mb.ret = 0x01ff;
        goto result;
    }
    if (((mb.func == F_SFIRST || mb.func == F_SNEXT) &&
         mb.dma > UINT16_MAX - 127) ||
        ((mb.func == BDOS_CLOCK_READ || mb.func == BDOS_CLOCK_WRITE) &&
         mb.de > UINT16_MAX - 5) ||
        (mb.func == S_GETTIME && mb.dma > UINT16_MAX - 4) ||
        (mb.func == F_SETSTAMP && mb.dma > UINT16_MAX - 3)) {
        mb.ret = 0x01ff;
        goto result;
    }
    dispatch(&mb, flags);
    if (mb.func == DRV_SET && mb.ret == 0 && launch_standalone())
        control_state.curdrv = mb.de;
    if ((mb.func == DRV_ALLRESET || mb.func == DRV_RESET) &&
        (mb.ret == 0 || mb.ret == 0xff))
        reset_pending = false;
    if (mb.func == DRV_ALLRESET && (mb.ret == 0 || mb.ret == 0xff)) {
        control_state.de = 0;
        control_state.dma = 0x80;
        control_state.curdrv = 0;
        fcb_valid = false;
        dma_valid = true;
    }
result:
    data[0] = mb.ret;
    data[1] = mb.ret >> 8;
    data[2] = mb.count;
}
#endif

bool bdos_control_standalone(void)
{
#if FEAT_CPM_FAT
    return launch_standalone();
#else
    return false;
#endif
}

uint8_t bdos_control_operands(uint8_t func)
{
    switch (func) {
    case 14: case 101: case 28: case 45:
        return 1;
    case 15: case 22: return bdos_control_standalone() ? 1 : 0;
    case 17: return bdos_control_standalone() ? 1 : 2;
    case 18: return bdos_control_standalone() ? 0 : 1;
    case 37: case 39: case 0x80: case 0x81: case 105: case 103:
        return 2;
    case 255: case 13: case 16: case 19: case 23: case 30:
    case 35: case 36: case 99: case 24: case 27: case 29:
    case 40: case 48: case 98:
        return 0;
    default: return 0xff;
    }
}

#if !FEAT_CPM_FAT
void bdos_control_reset(void) {}
void bdos_control_pending_reset(void) {}
void bdos_control_start(uint8_t cmd) { (void)cmd; }
void bdos_control_set(uint8_t cmd, uint16_t value) { (void)cmd; (void)value; }
void bdos_control_execute(uint8_t cmd, uint8_t* data)
{
    (void)cmd;
    data[0] = 0xff;
    data[1] = data[2] = 0;
}
#endif
