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
 * @file bdos.c CP/M 2.2 BDOS DMA adapter over shared cpmfs engine
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ff.h"

#include "memory.h"

#include "ffwrap.h"
#include "harvard.h"

#include "bdos.h"
#include "cpmfs.h"
#include "cpnet.h"
#include "fcb.h"

#define DEFFCB 0x5c // Default FCB location
#define DEFDMA 0x80 // Default DMA buffer

// BDOS function call metadata flags
enum {
    BDOS_F_FCB = 1 << 0,
    BDOS_F_WRITE = 1 << 1,
    BDOS_F_RAND = 1 << 2
};

#define BDOS_COMMANDS(X)                                          \
    X(P_TERMCPM,    0)                                            \
    X(C_READ,       0)                                            \
    X(C_WRITE,      0)                                            \
    X(A_READ,       0)                                            \
    X(A_WRITE,      0)                                            \
    X(L_WRITE,      0)                                            \
    X(C_RAWIO,      0)                                            \
    X(C_GETIOB,     0)                                            \
    X(C_SETIOB,     0)                                            \
    X(C_WRITESTR,   0)                                            \
    X(C_READSTR,    0)                                            \
    X(C_STAT,       0)                                            \
    X(S_BDOSVER,    0)                                            \
    X(DRV_ALLRESET, 0)                                            \
    X(DRV_SET,      0)                                            \
    X(F_OPEN,       BDOS_F_FCB)                                   \
    X(F_CLOSE,      BDOS_F_FCB)                                   \
    X(F_SFIRST,     BDOS_F_FCB)                                   \
    X(F_SNEXT,      0)                                            \
    X(F_DELETE,     BDOS_F_FCB | BDOS_F_WRITE)                    \
    X(F_READ,       BDOS_F_FCB)                                   \
    X(F_WRITE,      BDOS_F_FCB | BDOS_F_WRITE)                    \
    X(F_MAKE,       BDOS_F_FCB | BDOS_F_WRITE)                    \
    X(F_RENAME,     BDOS_F_FCB | BDOS_F_WRITE)                    \
    X(DRV_LOGINVEC, 0)                                            \
    X(DRV_GET,      0)                                            \
    X(F_DMAOFF,     0)                                            \
    X(DRV_ALLOCVEC, 0)                                            \
    X(DRV_SETRO,    0)                                            \
    X(DRV_ROVEC,    0)                                            \
    X(F_ATTRIB,     BDOS_F_FCB | BDOS_F_WRITE)                    \
    X(DRV_DPB,      0)                                            \
    X(F_USERNUM,    0)                                            \
    X(F_READRAND,   BDOS_F_FCB | BDOS_F_RAND)                     \
    X(F_WRITERAND,  BDOS_F_FCB | BDOS_F_WRITE | BDOS_F_RAND)      \
    X(F_SIZE,       BDOS_F_FCB)                                   \
    X(F_RANDREC,    BDOS_F_FCB)                                   \
    X(DRV_RESET,    0)                                            \
    X(DRV_ACCESS,   0)                                            \
    X(DRV_FREE,     0)                                            \
    X(F_WRITEZF,    BDOS_F_FCB | BDOS_F_WRITE | BDOS_F_RAND)

static const uint8_t bdos_flags[] PROGMEM = {
#define BDOS_FLAG(op, flags) (flags),
    BDOS_COMMANDS(BDOS_FLAG)
#undef BDOS_FLAG
};
_Static_assert(sizeof bdos_flags == F_WRITEZF + 1, "BDOS flag table");

uint8_t bdos_debug = 0;

static void bdos_log(const char* message, const z8c_bdos_mailbox_t* mb, const fcb_t* fcb)
{
    printf_P(PSTR("\n%S: BDOS %u   fcb %04xh   dma %04xh   ret %02x\n"),
        message, mb->func, mb->de, mb->dma, mb->ret);
    if (fcb != NULL)
        fcb_dump(fcb);
}

static uint8_t bdos_error(const z8c_bdos_mailbox_t* mb, const fcb_t* fcb, FRESULT fr)
{
    if (fr == FR_OK)
        return CPMFS_OK;
    bdos_log(PSTR("Error"), mb, fcb);
    printf_P(PSTR("FatFs error %d: %S\n"), fr, ffw_error(fr));
    return CPMFS_ERROR;
}

static uint8_t search_result(const z8c_bdos_mailbox_t* mb, const fcb_t* fcb, FRESULT fr)
{
    return fr == FR_NO_FILE ? CPMFS_ERROR : bdos_error(mb, fcb, fr);
}

static const char* resolve_drive(uint8_t drv, uint8_t rodsk, bool* out_ro)
{
    if (drv == 0) {
        *out_ro = (rodsk & 1u) != 0;
        return ".";
    }
    if (drv < CPNET_MAX_DRIVES) {
        const cpnet_drive_t* d = cpnet_get_drive(drv);
        if (d) {
            *out_ro = d->readonly || ((rodsk & (1u << drv)) != 0);
            return d->root;
        }
    }
    return NULL;
}

static uint8_t bdos_search(const char* root, const z8c_bdos_mailbox_t* mb, const fcb_t* curfcb)
{
    if ((uint32_t)mb->dma + RECSIZ > 0x10000UL)
        return bdos_error(mb, curfcb, FR_INVALID_PARAMETER);

    dir_t entry;
    FRESULT fr = FR_OK;
    uint8_t st = mb->func == F_SFIRST
        ? cpmfs_search_first(root, curfcb, &entry, &fr)
        : cpmfs_search_next(&entry, &fr);
    if (st != CPMFS_OK)
        return search_result(mb, curfcb, fr);

    if (bdos_debug) {
        printf_P(PSTR("Directory Entry:\n"));
        dir_dump(&entry);
    }

    uint8_t buf[RECSIZ];
    memcpy(buf, &entry, sizeof entry);
    memset(buf + sizeof entry, 0xe5, RECSIZ - sizeof entry);
    mem_write(mb->dma, buf, RECSIZ);
    return CPMFS_OK;
}

static uint8_t bdos_fcb_dispatch(const char* root, bool drive_ro,
                                 const z8c_bdos_mailbox_t* mb, fcb_t* curfcb)
{
    uint8_t cmd = mb->func;
    uint8_t buf[RECSIZ];
    bool reading = cmd == F_READ || cmd == F_READRAND;
    bool writing = cmd == F_WRITE || cmd == F_WRITERAND || cmd == F_WRITEZF;
    if ((reading || writing) && (uint32_t)mb->dma + RECSIZ > 0x10000UL)
        return bdos_error(mb, curfcb, FR_INVALID_PARAMETER);
    if (writing)
        mem_read(mb->dma, buf, RECSIZ);

    FRESULT fr = FR_OK;
    uint8_t st = cpmfs_fcb_op(cmd, root, curfcb, drive_ro, buf, &fr);
    if (st != CPMFS_OK) {
        if (reading || writing)
            return fr != FR_OK ? bdos_error(mb, curfcb, fr) : st;
        return cmd == F_MAKE ? bdos_error(mb, curfcb, fr) : search_result(mb, curfcb, fr);
    }

    if (reading)
        mem_write(mb->dma, buf, RECSIZ);
    if (cmd == F_RANDREC || cmd == F_SIZE)
        mem_write(mb->de, curfcb, sizeof(fcb_t));
    else if (cmd != F_DELETE && cmd != F_RENAME && cmd != F_ATTRIB)
        mem_write(mb->de, curfcb, FCB_SEQ_SIZE);
    return CPMFS_OK;
}

static FRESULT write_allocation_vector(const z8c_bdos_mailbox_t* mb)
{
    bool ro;
    const char* root = resolve_drive(mb->curdrv, mb->rodsk, &ro);
    if (!root || mb->de > UINT16_MAX - (CPMFS_ALV_BYTES - 1))
        return FR_INVALID_PARAMETER;

    uint16_t used = CPMFS_TOTAL_BLOCKS;
    FRESULT fr = cpmfs_count_used_blocks(root, &used);
    uint8_t buf[32];
    for (uint16_t offset = 0; offset < CPMFS_ALV_BYTES; offset += sizeof buf) {
        cpmfs_fill_alv_bytes(&used, buf, sizeof buf);
        mem_write(mb->de + offset, buf, sizeof buf);
    }
    return fr;
}

/**
 * Emulate a BDOS function using DMA on unified port 0x07
 */
__attribute__((noinline)) void bdos_execute(uint16_t mb_addr)
{
    if ((uint32_t)mb_addr + sizeof(z8c_bdos_mailbox_t) > 0x10000UL)
        return;

    z8c_bdos_mailbox_t mb;
    fcb_t curfcb;
    mem_read(mb_addr, &mb, sizeof mb);
    mb.ret = CPMFS_ERROR;

    uint8_t flags = mb.func <= F_WRITEZF ? pgm_read_byte(&bdos_flags[mb.func]) : 0;
    bool has_fcb = (flags & BDOS_F_FCB) != 0;
    const char* root = NULL;
    bool drive_ro = false;
    fcb_t* log_fcb = NULL;

    if (has_fcb) {
        bool random_record = (flags & BDOS_F_RAND) != 0;
        uint8_t fcb_len = random_record ? sizeof(fcb_t) : FCB_SEQ_SIZE;
        if ((uint32_t)mb.de + fcb_len > 0x10000UL)
            goto reply;
        mem_read(mb.de, &curfcb, fcb_len);
        if (!random_record)
            curfcb.r0 = curfcb.r1 = curfcb.r2 = 0;
        log_fcb = &curfcb;
    }
    if (bdos_debug)
        bdos_log(PSTR("Before"), &mb, log_fcb);

    if (has_fcb) {
        bool wildcard_user = (mb.func == F_SFIRST && curfcb.dr == '?');
        uint8_t drv = (wildcard_user || curfcb.dr == 0) ? mb.curdrv : (uint8_t)(curfcb.dr - 1u);
        if (wildcard_user || mb.usernum == 0)
            root = resolve_drive(drv, mb.rodsk, &drive_ro);

        if (mb.func == F_SFIRST) {
            if (!root || (!wildcard_user && curfcb.ex != '?' && curfcb.ex >= EXTCNT)) {
                cpmfs_close_search();
                goto reply;
            }
        }
        if (!root)
            goto reply;
        if (drive_ro && (flags & BDOS_F_WRITE)) {
            mb.ret = bdos_error(&mb, log_fcb, FR_WRITE_PROTECTED);
            goto reply;
        }
    }

    switch (mb.func) {
    case P_TERMCPM:
    case DRV_ALLRESET:
    case DRV_RESET:
        mb.ret = bdos_error(&mb, NULL, cpmfs_close_all());
        break;
    case DRV_SET: {
        bool ro;
        mb.ret = resolve_drive((uint8_t)(mb.de & 0xffu), 0, &ro) ? CPMFS_OK : CPMFS_ERROR;
        break;
    }
    case DRV_LOGINVEC: {
        uint16_t vec = 1u;
        for (uint8_t i = 1; i < CPNET_MAX_DRIVES; i++) {
            if (cpnet_get_drive(i))
                vec |= (uint16_t)(1u << i);
        }
        mb.ret = vec;
        break;
    }
    case DRV_ROVEC: {
        uint16_t vec = mb.rodsk;
        for (uint8_t i = 1; i < CPNET_MAX_DRIVES; i++) {
            const cpnet_drive_t* d = cpnet_get_drive(i);
            if (d && d->readonly)
                vec |= (uint16_t)(1u << i);
        }
        mb.ret = vec;
        break;
    }
    case DRV_ALLOCVEC:
        mb.ret = bdos_error(&mb, NULL, write_allocation_vector(&mb));
        break;
    case F_SFIRST:
    case F_SNEXT:
        mb.ret = bdos_search(root, &mb, log_fcb);
        break;
    case F_OPEN:
    case F_MAKE:
    case F_CLOSE:
    case F_READ:
    case F_WRITE:
    case F_READRAND:
    case F_WRITERAND:
    case F_WRITEZF:
    case F_DELETE:
    case F_RENAME:
    case F_ATTRIB:
    case F_SIZE:
    case F_RANDREC:
        mb.ret = bdos_fcb_dispatch(root, drive_ro, &mb, &curfcb);
        break;
    default:
        mb.ret = bdos_error(&mb, NULL, FR_INVALID_PARAMETER);
        break;
    }
reply:
    if (bdos_debug)
        bdos_log(PSTR("After"), &mb, log_fcb);

    uint16_t ret = mb.ret;
    mem_write(mb_addr + offsetof(z8c_bdos_mailbox_t, ret), &ret, sizeof ret);
}

/**
 * Build the command tail for the CP/M buffer at 0x80.
 */
uint8_t bdos_build_command_tail(int argc, char* argv[], char tail[BDOS_COMMAND_TAIL_SIZE])
{
    size_t used = 1; // Reserve the length byte.
    for (int i = 1; i < argc; i++) {
        size_t len = strlen(argv[i]);
        // Leave room for the leading separator and the terminating NUL.
        if (len + 1 >= BDOS_COMMAND_TAIL_SIZE - used)
            return 0;
        tail[used++] = ' ';
        memcpy(tail + used, argv[i], len);
        used += len;
    }
    tail[0] = used - 1;
    memset(tail + used, 0, BDOS_COMMAND_TAIL_SIZE - used);
    return 1;
}

/**
 * Initialize the default FCB and copy the prepared command tail to guest RAM.
 */
void bdos_init(int argc, char* argv[], const char tail[BDOS_COMMAND_TAIL_SIZE])
{
    fcb_t deffcb;
    // Set up default FCB with filenames on command line
    memset(&deffcb, 0, sizeof(fcb_t));
    if (argc >= 2)
        fcb_setdrivename(&deffcb.dr, deffcb.fn, argv[1]);
    else
        memset(deffcb.fn, ' ', 11);
    if (argc >= 3)
        fcb_setdrivename(deffcb.al, deffcb.al + 1, argv[2]);
    else
        memset(deffcb.al + 1, ' ', 11);
    mem_write(DEFFCB, &deffcb, sizeof(fcb_t));
    mem_write(DEFDMA, tail, BDOS_COMMAND_TAIL_SIZE);
}
