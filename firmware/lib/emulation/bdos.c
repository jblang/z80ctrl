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
 * @brief CP/M 2.2 BDOS DMA adapter over shared cpmfs engine.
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

/** @brief Address of the default CP/M filename fields. */
#define DEFFCB 0x5c
/** @brief Address of the default DMA buffer, which initially holds the command tail. */
#define DEFDMA 0x80

/** @brief Flags describing guest memory access and drive validation for a BDOS opcode. */
enum {
    BDOS_F_FCB = 1 << 0, /**< Read an FCB at the guest DE address before dispatch. */
    BDOS_F_WRITE = 1 << 1, /**< Reject the operation on a read-only drive. */
    BDOS_F_RAND = 1 << 2 /**< Read all three random record bytes along with the sequential prefix. */
};

/** @brief Function metadata in opcode order through F_WRITEZF. */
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

/** @def BDOS_FLAG
 * @brief Emit the flags for one opcode in BDOS_COMMANDS order.
 */
/** @brief Flash-resident opcode metadata through F_WRITEZF. */
static const uint8_t bdos_flags[] PROGMEM = {
#define BDOS_FLAG(op, flags) (flags),
    BDOS_COMMANDS(BDOS_FLAG)
#undef BDOS_FLAG
};
_Static_assert(sizeof bdos_flags == F_WRITEZF + 1, "BDOS flag table");

#if DEBUG_BDOS
uint8_t bdos_debug = 0;

/** @brief Print a BDOS transaction and its FCB for diagnostics.
 * @param message Label in program memory.
 * @param mb Transaction fields to log.
 * @param fcb Optional decoded guest FCB.
 */
static void log_op(const char* message, const bdos_mailbox_t* mb, const fcb_t* fcb)
{
    printf_P(PSTR("\n%S: BDOS %u   fcb %04xh   dma %04xh   ret %02x\n"),
        message, mb->func, mb->de, mb->dma, mb->ret);
    if (fcb != NULL)
        fcb_dump(fcb);
}
#endif

/** @brief Map a FatFs result to BDOS success or failure and log errors.
 * @param mb Request context for diagnostics.
 * @param fcb Optional FCB for diagnostics.
 * @param fr FatFs result.
 * @return CPMFS_OK or CPMFS_ERROR.
 */
static uint8_t error_result(const bdos_mailbox_t* mb, const fcb_t* fcb, FRESULT fr)
{
    if (fr == FR_OK)
        return CPMFS_OK;
#if DEBUG_BDOS
    log_op(PSTR("Error"), mb, fcb);
#endif
    printf_P(PSTR("FatFs error %d: %S\n"), fr, ffw_error(fr));
    return CPMFS_ERROR;
}

/** @brief Map a search result to a BDOS reply, treating a miss as normal.
 * @param mb Request context.
 * @param fcb Optional search FCB.
 * @param fr FatFs result.
 * @return CPMFS_ERROR for a miss, otherwise the mapped FatFs result.
 */
static uint8_t search_result(const bdos_mailbox_t* mb, const fcb_t* fcb, FRESULT fr)
{
    return fr == FR_NO_FILE ? CPMFS_ERROR : error_result(mb, fcb, fr);
}

/** @brief Resolve a standalone CP/M drive and combine write protections.
 * @param drv Zero-based drive. A: means the current directory and B:–H: use CP/NET
 * exports.
 * @param rodsk Guest drive write-protection vector.
 * @param out_ro Effective write protection on success.
 * @return FAT root path, or NULL when unavailable.
 */
static const char* resolve_drive(uint8_t drv, uint8_t rodsk, bool* out_ro)
{
    if (drv == 0) {
        *out_ro = (rodsk & 1u) != 0;
        return ".";
    }
    if (drv < CPNET_MAX_DRIVES) {
        /* Mounted network export used by the standalone adapter for B: through H:. */
        const cpnet_drive_t* d = cpnet_get_drive(drv);
        if (d) {
            *out_ro = d->readonly || ((rodsk & (1u << drv)) != 0);
            return d->root;
        }
    }
    return NULL;
}

/** @brief Return the next CP/M directory entry in a 128-byte DMA record.
 * @param root Resolved FAT drive root for Search First.
 * @param mb Request and guest DMA address.
 * @param curfcb Search-first FCB, or NULL when continuing an active search.
 * @return CP/M status code.
 */
static uint8_t search_files(const char* root, const bdos_mailbox_t* mb, const fcb_t* curfcb)
{
    if ((uint32_t)mb->dma + RECSIZ > 0x10000UL)
        return error_result(mb, curfcb, FR_INVALID_PARAMETER);

    /* Synthesized search result, with fr recording FatFs status and st recording CP/M status. */
    dir_t entry;
    /* FatFs detail for diagnostics. st is the CP/M result returned by the shared operation. */
    FRESULT fr = FR_OK;
    uint8_t st = mb->func == F_SFIRST
        ? cpmfs_search_first(root, curfcb, &entry, &fr)
        : cpmfs_search_next(&entry, &fr);
    if (st != CPMFS_OK)
        return search_result(mb, curfcb, fr);

#if DEBUG_BDOS
    if (bdos_debug) {
        printf_P(PSTR("Directory Entry:\n"));
        fcb_dir_dump(&entry);
    }
#endif

    /* Guest record staging buffer for an FCB operation or directory result. */
    uint8_t buf[RECSIZ];
    memcpy(buf, &entry, sizeof entry);
    memset(buf + sizeof entry, 0xe5, RECSIZ - sizeof entry);
    mem_write(mb->dma, buf, RECSIZ);
    return CPMFS_OK;
}

/** @brief Stage an FCB operation and copy successful results to guest RAM.
 * The caller owns the Z80 bus and has validated the FCB length.
 * @param root Resolved FAT drive root.
 * @param drive_ro Effective drive write protection.
 * @param mb Request including the FCB and record-buffer addresses.
 * @param curfcb Mutable decoded FCB.
 * @return CP/M status code.
 */
static uint8_t fcb_dispatch(const char* root, bool drive_ro,
                            const bdos_mailbox_t* mb, fcb_t* curfcb)
{
    /* Function selecting the record direction and FCB writeback length. */
    uint8_t cmd = mb->func;
    /* Guest record staging buffer for an FCB operation or directory result. */
    uint8_t buf[RECSIZ];
    /* reading and writing decide whether the record needs validation and a copy across the Z80 bus. */
    bool reading = cmd == F_READ || cmd == F_READRAND;
    bool writing = cmd == F_WRITE || cmd == F_WRITERAND || cmd == F_WRITEZF;
    if ((reading || writing) && (uint32_t)mb->dma + RECSIZ > 0x10000UL)
        return error_result(mb, curfcb, FR_INVALID_PARAMETER);
    if (writing)
        mem_read(mb->dma, buf, RECSIZ);

    /* FatFs detail for diagnostics. st is the CP/M result returned by the shared operation. */
    FRESULT fr = FR_OK;
    uint8_t st = cpmfs_fcb_op(cmd, root, curfcb, drive_ro, buf, &fr);
    if (st != CPMFS_OK) {
        if (reading || writing)
            return fr != FR_OK ? error_result(mb, curfcb, fr) : st;
        return cmd == F_MAKE ? error_result(mb, curfcb, fr) : search_result(mb, curfcb, fr);
    }

    if (reading)
        mem_write(mb->dma, buf, RECSIZ);
    if (cmd == F_RANDREC || cmd == F_SIZE)
        mem_write(mb->de, curfcb, sizeof(fcb_t));
    else if (cmd != F_DELETE && cmd != F_RENAME && cmd != F_ATTRIB)
        mem_write(mb->de, curfcb, FCB_SEQ_SIZE);
    return CPMFS_OK;
}

/** @brief Write the synthesized allocation vector in chunks to guest memory.
 * @param mb Request with a valid current drive and the destination address in DE.
 * @return FatFs result from counting used blocks.
 */
static FRESULT write_allocation_vector(const bdos_mailbox_t* mb)
{
    /* Effective drive write protection returned alongside the resolved root, unused by this query. */
    bool ro;
    const char* root = resolve_drive(mb->curdrv, mb->rodsk, &ro);
    if (!root || mb->de > UINT16_MAX - (CPMFS_ALV_BYTES - 1))
        return FR_INVALID_PARAMETER;

    /* Used blocks remaining to encode. fr records whether the count was available. */
    uint16_t used = CPMFS_TOTAL_BLOCKS;
    FRESULT fr = cpmfs_count_used_blocks(root, &used);
    /* Allocation vector staging bytes. offset tracks the destination within the guest vector. */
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
    if ((uint32_t)mb_addr + sizeof(bdos_mailbox_t) > 0x10000UL)
        return;

    /* Local request copy and response value. curfcb holds the validated guest FCB when required. */
    bdos_mailbox_t mb;
    fcb_t curfcb;
    uint16_t ret;
    mem_read(mb_addr, &mb, sizeof mb);
    mb.ret = CPMFS_ERROR;

    /* Opcode metadata from flash. has_fcb controls whether the guest FCB must be read. */
    uint8_t flags = mb.func <= F_WRITEZF ? pgm_read_byte(&bdos_flags[mb.func]) : 0;
    bool has_fcb = (flags & BDOS_F_FCB) != 0;
    /* Resolved FAT root and effective drive_ro flag. log_fcb is NULL until the FCB is available. */
    const char* root = NULL;
    bool drive_ro = false;
    fcb_t* log_fcb = NULL;

    if (has_fcb) {
        /* Select the full FCB including random record fields. fcb_len is the corresponding guest byte count. */
        bool random_record = (flags & BDOS_F_RAND) != 0;
        uint8_t fcb_len = random_record ? sizeof(fcb_t) : FCB_SEQ_SIZE;
        if ((uint32_t)mb.de + fcb_len > 0x10000UL)
            goto reply;
        mem_read(mb.de, &curfcb, fcb_len);
        if (!random_record)
            curfcb.r0 = curfcb.r1 = curfcb.r2 = 0;
        log_fcb = &curfcb;
    }
#if DEBUG_BDOS
    if (bdos_debug)
        log_op(PSTR("Before"), &mb, log_fcb);
#endif

    if (has_fcb) {
        /* Allow Search First to scan all names/extents. drv selects the current drive or the one in the FCB. */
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
            mb.ret = error_result(&mb, log_fcb, FR_WRITE_PROTECTED);
            goto reply;
        }
    }

    switch (mb.func) {
    case P_TERMCPM:
    case DRV_ALLRESET:
    case DRV_RESET:
        mb.ret = error_result(&mb, NULL, cpmfs_close_all());
        break;
    case DRV_SET: {
        /* Effective drive write protection returned alongside the resolved root, unused by this query. */
        bool ro;
        mb.ret = resolve_drive((uint8_t)(mb.de & 0xffu), 0, &ro) ? CPMFS_OK : CPMFS_ERROR;
        break;
    }
    case DRV_LOGINVEC: {
        /* Logged-in drives, with A: always present and i testing each exported drive. */
        uint16_t vec = 1u;
        for (uint8_t i = 1; i < CPNET_MAX_DRIVES; i++) {
            if (cpnet_get_drive(i))
                vec |= (uint16_t)(1u << i);
        }
        mb.ret = vec;
        break;
    }
    case DRV_ROVEC: {
        /* Guest read-only bits plus read-only exports discovered by the loop. */
        uint16_t vec = mb.rodsk;
        for (uint8_t i = 1; i < CPNET_MAX_DRIVES; i++) {
            /* Export at the current index i, if mounted. */
            const cpnet_drive_t* d = cpnet_get_drive(i);
            if (d && d->readonly)
                vec |= (uint16_t)(1u << i);
        }
        mb.ret = vec;
        break;
    }
    case DRV_ALLOCVEC:
        mb.ret = error_result(&mb, NULL, write_allocation_vector(&mb));
        break;
    case F_SFIRST:
    case F_SNEXT:
        mb.ret = search_files(root, &mb, log_fcb);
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
        mb.ret = fcb_dispatch(root, drive_ro, &mb, &curfcb);
        break;
    default:
        mb.ret = error_result(&mb, NULL, FR_INVALID_PARAMETER);
        break;
    }
reply:
#if DEBUG_BDOS
    if (bdos_debug)
        log_op(PSTR("After"), &mb, log_fcb);
#endif

    /* Aligned copy of the result for writing just the packed return field. */
    ret = mb.ret;
    mem_write(mb_addr + offsetof(bdos_mailbox_t, ret), &ret, sizeof ret);
}

uint8_t bdos_build_command_tail(int argc, char* argv[], char tail[BDOS_COMMAND_TAIL_SIZE])
{
    /* Encoded bytes so far, including the reserved length byte. */
    size_t used = 1; // Reserve the length byte.
    for (int i = 1; i < argc; i++) {
        /* Payload length of argument i, which follows the program name. */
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

void bdos_init(int argc, char* argv[], const char tail[BDOS_COMMAND_TAIL_SIZE])
{
    /* Combined page-zero filename fields for the first two arguments. */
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
