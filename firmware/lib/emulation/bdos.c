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
 * @file bdos.c Legacy CP/M 2.2 BDOS DMA adapter over shared cpmfs engine
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ff.h"

#include "io.h"
#include "memory.h"

#include "ffwrap.h"
#include "harvard.h"
#include "strutil.h"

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

enum {
#define BDOS_ENUM(op, flags) op,
    BDOS_COMMANDS(BDOS_ENUM)
#undef BDOS_ENUM
};

const char bdos_names[] PROGMEM =
#define BDOS_NAME(op, flags) #op "\0"
    BDOS_COMMANDS(BDOS_NAME)
#undef BDOS_NAME
    ;

static const uint8_t bdos_flags[] PROGMEM = {
#define BDOS_FLAG(op, flags) (flags),
    BDOS_COMMANDS(BDOS_FLAG)
#undef BDOS_FLAG
};
_Static_assert(sizeof bdos_flags == F_WRITEZF + 1, "BDOS flag table");

// BDOS return codes
enum {
    BDOS_SUCCESS = 0,
    BDOS_EOF = 1,
    BDOS_DISK_FULL = 2,
    BDOS_UNWRITTEN_EXTENT = 4,
    BDOS_RECORD_RANGE = 6,
    BDOS_ERROR = 0xff
};

_Static_assert((int)BDOS_SUCCESS == (int)CPMFS_OK && (int)BDOS_EOF == (int)CPMFS_EOF &&
    (int)BDOS_DISK_FULL == (int)CPMFS_DISK_FULL &&
    (int)BDOS_UNWRITTEN_EXTENT == (int)CPMFS_UNWRITTEN_EXTENT &&
    (int)BDOS_RECORD_RANGE == (int)CPMFS_RECORD_RANGE &&
    (int)BDOS_ERROR == (int)CPMFS_ERROR, "BDOS/CPMFS return codes");

_Static_assert((int)BDOS_SUCCESS == (int)CPMFS_OK && (int)BDOS_EOF == (int)CPMFS_EOF &&
    (int)BDOS_DISK_FULL == (int)CPMFS_DISK_FULL &&
    (int)BDOS_UNWRITTEN_EXTENT == (int)CPMFS_UNWRITTEN_EXTENT &&
    (int)BDOS_RECORD_RANGE == (int)CPMFS_RECORD_RANGE &&
    (int)BDOS_ERROR == (int)CPMFS_ERROR, "BDOS/CPMFS return codes");

// Byte layout shared with the guest BDOS stub in examples/bdos.asm.
typedef struct __attribute__((packed)) {
    uint16_t fcbaddr;
    uint16_t ret;
    uint8_t curdrv;
    uint16_t dmaaddr;
    uint8_t usernum;
    uint16_t rodsk;
    uint16_t dlog;
} bdos_mailbox_t;

_Static_assert(sizeof(bdos_mailbox_t) == 12 && offsetof(bdos_mailbox_t, dmaaddr) == 5 &&
    offsetof(bdos_mailbox_t, rodsk) == 8, "CP/M mailbox layout");

static dma_mailbox_state_t dma_state;
static bdos_mailbox_t params;
static bool updated_stub;
static bool reset_session;

static fcb_t curfcb; // FCB for the current command

uint8_t bdos_debug = 0;

/**
 * Log the current command and parameters
 */
void bdos_log(const char* message)
{
    const char* name = dma_state.command <= F_WRITEZF ? skip_strings(bdos_names, dma_state.command) : PSTR("unknown");
    printf_P(PSTR("\n%S: BDOS %d %S   fcb %04xh   dma %04xh   ret %02x\n"),
        message, dma_state.command, name, params.fcbaddr, params.dmaaddr, params.ret);
    if (dma_state.command != F_SNEXT && dma_state.command != P_TERMCPM)
        fcb_dump(&curfcb);
}

/**
 * Translate FatFS error to BDOS error and log error if appropriate
 */
uint8_t bdos_error(FRESULT fr)
{
    if (fr == FR_OK) {
        return BDOS_SUCCESS;
    } else {
        bdos_log(PSTR("Error"));
        printf_P(PSTR("FatFs error %d: %S\n"), fr, ffw_error(fr));
        return BDOS_ERROR;
    }
}

static uint8_t search_result(FRESULT fr)
{
    return fr == FR_NO_FILE ? BDOS_ERROR : bdos_error(fr);
}

static const cpmfs_geom_t* current_geom(void)
{
    return updated_stub ? &cpmfs_geom_2k : &cpmfs_geom_4k;
}

static uint8_t bdos_search(void)
{
    dir_t entry;
    FRESULT fr = FR_OK;
    uint8_t st = dma_state.command == F_SFIRST
        ? cpmfs_search_first(".", current_geom(), &curfcb, &entry, &fr)
        : cpmfs_search_next(current_geom(), &entry, &fr);
    if (st != CPMFS_OK)
        return search_result(fr);

    if (bdos_debug) {
        printf_P(PSTR("Directory Entry:\n"));
        dir_dump(&entry);
    }

    uint8_t buf[RECSIZ];
    memcpy(buf, &entry, sizeof entry);
    memset(buf + sizeof entry, 0xe5, RECSIZ - sizeof entry);
    mem_write(params.dmaaddr, buf, RECSIZ);
    return BDOS_SUCCESS;
}

static uint8_t bdos_open(void)
{
    FRESULT fr = FR_OK;
    bool make_new = dma_state.command == F_MAKE;
    uint8_t st = cpmfs_open(".", current_geom(), &curfcb, make_new, (params.rodsk & 1) != 0, &fr);
    if (st != CPMFS_OK)
        return make_new ? bdos_error(fr) : search_result(fr);

    mem_write(params.fcbaddr, &curfcb, FCB_SEQ_SIZE);
    return BDOS_SUCCESS;
}

static uint8_t bdos_close(void)
{
    FRESULT fr = FR_OK;
    uint8_t st = cpmfs_close(".", &curfcb, &fr);
    if (st != CPMFS_OK)
        return search_result(fr);

    mem_write(params.fcbaddr, &curfcb, FCB_SEQ_SIZE);
    return BDOS_SUCCESS;
}

static uint8_t bdos_readwrite(void)
{
    uint8_t buf[RECSIZ];
    FRESULT fr = FR_OK;
    bool reading = dma_state.command == F_READ || dma_state.command == F_READRAND;
    bool random_io = dma_state.command == F_READRAND ||
        dma_state.command == F_WRITERAND || dma_state.command == F_WRITEZF;

    uint8_t st;
    if (reading) {
        st = cpmfs_read(".", current_geom(), &curfcb, random_io, buf, &fr);
        if (st == CPMFS_OK)
            mem_write(params.dmaaddr, buf, RECSIZ);
    } else {
        mem_read(params.dmaaddr, buf, RECSIZ);
        st = cpmfs_write(".", current_geom(), &curfcb, random_io, buf, &fr);
    }
    if (st != CPMFS_OK)
        return fr != FR_OK ? bdos_error(fr) : st;

    mem_write(params.fcbaddr, &curfcb, FCB_SEQ_SIZE);
    return BDOS_SUCCESS;
}

static uint8_t bdos_randrec(void)
{
    cpmfs_rand_record(&curfcb);
    mem_write(params.fcbaddr, &curfcb, sizeof(fcb_t));
    return BDOS_SUCCESS;
}

static uint8_t bdos_delete(void)
{
    FRESULT fr = FR_OK;
    uint8_t st = cpmfs_delete(".", &curfcb, &fr);
    return st == CPMFS_OK ? BDOS_SUCCESS : search_result(fr);
}

static uint8_t bdos_rename(void)
{
    FRESULT fr = FR_OK;
    uint8_t st = cpmfs_rename(".", &curfcb, &fr);
    return st == CPMFS_OK ? BDOS_SUCCESS : search_result(fr);
}

static uint8_t bdos_attributes(void)
{
    FRESULT fr = FR_OK;
    uint8_t st = cpmfs_set_attrib(".", &curfcb, &fr);
    return st == CPMFS_OK ? BDOS_SUCCESS : search_result(fr);
}

static uint8_t bdos_size(void)
{
    FRESULT fr = FR_OK;
    uint8_t st = cpmfs_file_size(".", &curfcb, &fr);
    if (st != CPMFS_OK)
        return search_result(fr);

    mem_write(params.fcbaddr, &curfcb, sizeof(fcb_t));
    return BDOS_SUCCESS;
}

static uint8_t bdos_terminate(void)
{
    return bdos_error(cpmfs_close_all());
}

static FRESULT write_allocation_vector(void)
{
    if (!updated_stub || params.fcbaddr > UINT16_MAX - (ALLOC_VECTOR_BYTES - 1))
        return FR_INVALID_PARAMETER;

    uint16_t used = ALLOC_BLOCKS;
    FRESULT fr = cpmfs_count_used_blocks(".", &cpmfs_geom_2k, &used);
    uint8_t buf[32];
    for (uint16_t offset = 0; offset < ALLOC_VECTOR_BYTES; offset += sizeof buf) {
        cpmfs_fill_alv_bytes(&used, buf, sizeof buf);
        mem_write(params.fcbaddr + offset, buf, sizeof buf);
    }
    return fr;
}

static bool supported_drive(void)
{
    // The FAT bridge maps the monitor's current directory to drive A, user 0.
    if (dma_state.command == F_SFIRST && curfcb.dr == '?')
        return true; // The guest requested a directory scan across all users.
    return params.usernum == 0 &&
        (curfcb.dr == 1 || (curfcb.dr == 0 && params.curdrv == 0));
}

/**
 * Emulate a BDOS curdrv function using DMA
 */
void bdos_dma_execute(void)
{
    if (dma_state.command == CPNET_DMA_SEND) {
        cpnet_dma_send(dma_state.addr);
        return;
    }
    if (dma_state.command == CPNET_DMA_RECV) {
        cpnet_dma_recv(dma_state.addr);
        return;
    }

    // Get DMA parameters
    mem_read(dma_state.addr, &params, sizeof(bdos_mailbox_t));
    params.ret = BDOS_ERROR;

    uint8_t flags = dma_state.command <= F_WRITEZF ? pgm_read_byte(&bdos_flags[dma_state.command]) : 0;
    bool has_fcb = flags & BDOS_F_FCB;
    if (has_fcb) {
        bool random_record = flags & BDOS_F_RAND;
        mem_read(params.fcbaddr, &curfcb, random_record ? sizeof(fcb_t) : FCB_SEQ_SIZE);
        if (!random_record)
            curfcb.r0 = curfcb.r1 = curfcb.r2 = 0;
    }
    if (bdos_debug)
        bdos_log(PSTR("Before"));

    if (reset_session) {
        // Close the previous guest's files after the mailbox has been set and
        // the firmware owns the bus; the reset-port read does no filesystem I/O.
        params.ret = bdos_terminate();
        if (params.ret != BDOS_SUCCESS)
            goto reply;
        reset_session = false;
        params.ret = BDOS_ERROR;
    }

    if (dma_state.command == F_SFIRST) {
        // A rejected search cannot leave the previous search available to Search Next.
        if (!supported_drive() || (curfcb.ex != '?' && curfcb.ex >= EXTCNT)) {
            cpmfs_close_search();
            goto reply;
        }
    }
    if (has_fcb && !supported_drive())
        goto reply;
    if ((params.rodsk & 1) && (flags & BDOS_F_WRITE)) {
        params.ret = bdos_error(FR_WRITE_PROTECTED);
        goto reply;
    }

    switch (dma_state.command) {
    case DRV_ALLRESET:
        // The shipped stub sends this during cold boot. Older stubs use 4 KiB blocks.
        updated_stub = true;
        // Fall through.
    case P_TERMCPM:
    case DRV_RESET:
        params.ret = bdos_terminate();
        break;
    case DRV_ALLOCVEC:
        params.ret = bdos_error(write_allocation_vector());
        break;
    case F_OPEN:
    case F_MAKE:
        params.ret = bdos_open();
        break;
    case F_CLOSE:
        params.ret = bdos_close();
        break;
    case F_SFIRST:
    case F_SNEXT:
        params.ret = bdos_search();
        break;
    case F_READ:
    case F_WRITE:
    case F_READRAND:
    case F_WRITERAND:
    case F_WRITEZF:
        params.ret = bdos_readwrite();
        break;
    case F_DELETE:
        params.ret = bdos_delete();
        break;
    case F_RENAME:
        params.ret = bdos_rename();
        break;
    case F_ATTRIB:
        params.ret = bdos_attributes();
        break;
    case F_SIZE:
        params.ret = bdos_size();
        break;
    case F_RANDREC:
        params.ret = bdos_randrec();
        break;
    default:
        params.ret = bdos_error(FR_INVALID_PARAMETER);
        break;
    }
reply:
    if (bdos_debug)
        bdos_log(PSTR("After"));

    uint16_t ret = params.ret;
    mem_write(dma_state.addr + offsetof(bdos_mailbox_t, ret), &ret, sizeof ret);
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

/**
 * Reset the DMA parameter address
 */
uint8_t bdos_dma_reset(void)
{
    dma_mailbox_reset(&dma_state);
    updated_stub = false;
    reset_session = true;
    return 0xa5;
}

/**
 * Queue a DMA command for execution
 */
void bdos_dma_command(uint8_t data)
{
    dma_mailbox_command(&dma_state, data, bdos_dma_execute);
}
