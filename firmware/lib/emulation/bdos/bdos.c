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
#include "control.h"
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

/** @brief Execute a decoded BDOS request using live guest data.
 * @param[in,out] mb Inputs and resulting status and directory count.
 * @param flags Memory and access requirements for this function.
 * @param control True when called through the CTRL/DATA control path.
 */
static void dispatch(bdos_mailbox_t* mb, uint8_t flags, bool control)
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
        if (!read_fcb(mb, flags, &curfcb)) {
            if (control)
                mb->ret = 0x01ff;
            goto reply;
        }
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
        case F_SNEXT:
            mb->ret = search_request(NULL, mb, NULL);
            break;
#if FEAT_CPNET_FAT
        case S_GETTIME: {
            uint8_t time[5] = {0};
            if (mb->dma <= UINT16_MAX - (sizeof time - 1)) {
                calendar_get_cpm3(time);
                mem_write16(mb->dma, time, sizeof time);
                mb->ret = BDOS_OK;
            }
            break;
        }
#endif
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
    dispatch(&mb, request_flags(mb.func), false);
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
    if (cmd == CTRL_CMD_BDOS_FCB)
        fcb_valid = false;
    if (cmd == CTRL_CMD_BDOS_DMA)
        dma_valid = false;
}


void bdos_control_set(uint8_t cmd, uint16_t value)
{
    if (cmd == CTRL_CMD_BDOS_FCB) {
        control_state.de = value;
        fcb_valid = true;
    } else {
        control_state.dma = value;
        dma_valid = true;
    }
}

void bdos_control_flags(uint8_t rodsk, uint8_t error_mode)
{
    control_state.rodsk = rodsk;
    control_state.error_mode = error_mode;
}

void bdos_control_execute(uint8_t cmd, uint8_t* data)
{
    uint16_t word;
    bdos_mailbox_t mb = control_state;
    static const uint8_t records[] = {F_READ, F_WRITE, F_READRAND, F_WRITERAND};
    mb.func = cmd == CTRL_CMD_BDOS_CALL ? data[0] : records[cmd - CTRL_CMD_BDOS_READ];
    mb.ret = 0xff;
    mb.count = 0;
    word = control_get_u16(data + 1);
    switch (mb.func) {
    case DRV_SET: case F_DIRLBL: case DRV_RESET: case DRV_FREE:
        mb.de = word;
        break;
    case S_GETTIME: case F_SETSTAMP: mb.dma = word; break;
    case F_OPEN: case F_MAKE:
        if (launch_standalone()) mb.usernum = data[1];
        break;
    case F_SFIRST:
        mb.usernum = data[1];
        if (!launch_standalone()) mb.curdrv = data[2];
        break;
    case F_SNEXT:
        if (!launch_standalone()) mb.usernum = data[1];
        break;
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
    if (((mb.func == F_SFIRST || mb.func == F_SNEXT) &&
         mb.dma > UINT16_MAX - 127) ||
        (mb.func == S_GETTIME && mb.dma > UINT16_MAX - 4) ||
        (mb.func == F_SETSTAMP && mb.dma > UINT16_MAX - 3)) {
        mb.ret = 0x01ff;
        goto result;
    }
    dispatch(&mb, flags, true);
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

#if !FEAT_CPM_FAT
void bdos_control_reset(void) {}
void bdos_control_pending_reset(void) {}
void bdos_control_start(uint8_t cmd) { (void)cmd; }
void bdos_control_set(uint8_t cmd, uint16_t value) { (void)cmd; (void)value; }
void bdos_control_flags(uint8_t rodsk, uint8_t error_mode) { (void)rodsk; (void)error_mode; }
void bdos_control_execute(uint8_t cmd, uint8_t* data)
{
    (void)cmd;
    data[0] = 0xff;
    data[1] = data[2] = 0;
}
#endif
