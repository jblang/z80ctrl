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
#include "compiler.h"
#include "harvard.h"

#include "bdos.h"
#include "searchpath.h"
#include "dma.h"
#include "cpmclock.h"
#include "cpmfs.h"
#include "cpnet.h"
#include "fcb.h"
#if FEAT_BENCHMARK
#include "../../include/benchmark.h"
#endif

#if FEAT_CPM_FAT
_Static_assert(SEARCHPATH_DIR_SIZE <= CPMFS_ROOT_MAX, "utility directories must fit BDOS paths");
/** @brief Address of the default CP/M filename fields. */
#define DEFFCB 0x5c
/** @brief Address of the default DMA buffer, which initially holds the command tail. */
#define DEFDMA 0x80

/** @brief Flags describing guest memory access and drive validation for a BDOS opcode. */
enum {
    BDOS_F_FCB = 1 << 4, /**< Read an FCB at the guest DE address before dispatch. */
    BDOS_F_WRITE = 1 << 2, /**< Reject the operation on a read-only drive. */
    BDOS_F_RAND = CPMFS_RANDOM_READ, /**< Read all three random record bytes along with the sequential prefix. */
    BDOS_F_READ_RECORD = 1 << 3, /**< Copy a record to guest memory. */
    BDOS_F_WRITE_RECORD = CPMFS_SEQ_WRITE, /**< Copy a record from guest memory. */
    BDOS_F_BOUND = 1 << 5 /**< Continue using the user area in an opened FCB. */
};

/** @brief Guest memory and write-protection requirements for file calls. */
static const uint8_t bdos_flags[F_WRITEZF + 1] PROGMEM = {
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

#if FEAT_DEBUG_BDOS
uint8_t bdos_debug;
#endif
uint8_t bdos_initial_user;
/** @brief Select standalone drive A and utility paths during a monitor COM launch. */
static bool launch_active;

/** @brief Select the file conventions for an accepted request.
 * @return True for the standalone ZSDOS runtime.
 */
static bool standalone(void)
{
    return FEAT_BDOS_FAT && (!FEAT_CPNET_FAT || launch_active);
}

/** @brief Drive that owns the search cursor, or UINT8_MAX without a search. */
static uint8_t search_drive = UINT8_MAX;
/** @brief Login bitmap for standalone drives A: through H:. */
static uint8_t logged_drives = 1;
/** @brief Absolute FAT directory captured for standalone drive A:. */
static char launch_root[CPMFS_ROOT_MAX];

FRESULT bdos_capture_launch_root(void)
{
    return f_getcwd(launch_root, sizeof launch_root);
}

#if FEAT_DEBUG_BDOS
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
    bool report = !(mb->error_mode & 1);
#if FEAT_DEBUG_BDOS
    report |= bdos_debug;
    if (report)
        log_op(PSTR("Error"), mb, fcb);
#else
    (void)fcb;
#endif
    if (report)
        printf_P(PSTR("FatFs error %d: %S\n"), fr, ffw_error(fr));
    return CPMFS_ERROR;
}

/** @brief Map a search result to a BDOS reply, treating a miss as normal.
 * @param mb Request context.
 * @param fcb Optional search FCB.
 * @param fr FatFs result.
 * @return CPMFS_ERROR for a miss, otherwise the mapped FatFs result.
 */
static uint16_t search_result(const bdos_mailbox_t* mb, const fcb_t* fcb, FRESULT fr)
{
    if (!standalone() && !((fr == FR_NO_FILE) || (fr == FR_NO_PATH) || (fr == FR_OK)))
        return 0x01ff;
    return fr == FR_NO_FILE ? CPMFS_ERROR : error_result(mb, fcb, fr);
}

/** @brief Resolve a guest drive, including the standalone launch directory on A.
 * @param drive Zero-based logical drive.
 * @return FAT directory or NULL for an unavailable drive.
 */
static const char* drive_root(uint8_t drive)
{
    return standalone() && drive == 0 ? launch_root : cpnet_drive_root(drive);
}

/** @brief Combine guest and monitor protection, masking export A during standalone use.
 * @param guest Guest write-protection bitmap.
 * @return Effective protection bitmap for this request.
 */
static uint8_t readonly_vector(uint8_t guest)
{
    uint8_t exports = cpnet_readonly_drives();
    if (standalone())
        exports &= ~1u;
    return guest | exports;
}

/** @brief Mark a valid drive as logged in.
 * @param drive Zero-based standalone drive number.
 */
static void login_drive(uint8_t drive)
{
    logged_drives |= 1u << drive;
}

/** @brief Enumerate available standalone drives.
 * @return Drive bitmap with A: always set and a bit for each export at B:–H:.
 */
static uint8_t mounted_drives(void)
{
    uint8_t mask = standalone();
    for (uint8_t drive = standalone(); drive < CPNET_MAX_DRIVES; drive++)
        if (cpnet_drive_root(drive))
            mask |= 1u << drive;
    return mask;
}

/** @brief Check logged-in, available drives for a submit file.
 * @param[out] present Whether a submit file was found, valid on success.
 * @return FR_OK or the first filesystem error.
 */
static NOINLINE FRESULT submit_present(bool* present)
{
    *present = false;
    if (!FEAT_BDOS_FAT_SUBMIT_SCAN)
        return FR_OK;
    for (uint8_t drive = 0; drive < CPNET_MAX_DRIVES; drive++) {
        if (!(logged_drives & (1u << drive)))
            continue;
        bool submit;
        const char* root = drive_root(drive);
        if (!root)
            continue;
        FRESULT fr = cpmfs_submit_present(root, &submit);
        if (fr != FR_OK)
            return fr;
        *present |= submit;
    }
    return FR_OK;
}

/** @brief Close cached files and the search cursor for selected drives.
 * @param drives Drive bitmap with bit zero selecting A:.
 * @return FR_OK or the first filesystem error.
 */
static FRESULT reset_selected(uint8_t drives)
{
    FRESULT result = FR_OK;
    for (uint8_t drive = 0; drive < CPNET_MAX_DRIVES; drive++) {
        if (!(drives & (1u << drive)))
            continue;
        const char* root = drive_root(drive);
        FRESULT fr = root ? cpmfs_close_root(root) : FR_OK;
        if (fr == FR_OK && search_drive == drive) {
            fr = cpmfs_close_search();
            if (fr == FR_OK || fr == FR_INVALID_OBJECT)
                search_drive = UINT8_MAX;
        }
        if (result == FR_OK)
            result = fr;
    }
    return result;
}

/** @brief Return the next CP/M directory entry in a 128-byte DMA record.
 * @param root Resolved FAT drive root for Search First.
 * @param drive Drive that owns a new Search First cursor.
 * @param mb Request and guest DMA address.
 * @param curfcb Search-first FCB, or NULL when continuing an active search.
 * @return CP/M status code.
 */
static uint16_t search_files(const char* root, uint8_t drive, bdos_mailbox_t* mb,
                            const fcb_t* curfcb)
{
    if (mb->dma > UINT16_MAX - (RECSIZ - 1))
        return error_result(mb, curfcb, FR_INVALID_PARAMETER);

    FRESULT fr;
    if (curfcb) {
        search_drive = drive;
        fr = cpmfs_search_begin(root, mb->usernum, standalone(), curfcb, NULL);
    } else {
        fr = cpmfs_search_next(mb->usernum, NULL);
    }
    if (fr != FR_OK)
        return search_result(mb, curfcb, fr);

    const dir_t* sector;
    uint8_t slot = cpmfs_search_result(&sector, &mb->count);
#if FEAT_DEBUG_BDOS
    if (bdos_debug) {
        puts_P(PSTR("Directory Entry:"));
        fcb_dir_dump(&sector[slot]);
    }
#endif
    if (mb->count)
        mem_write16(mb->dma, sector, mb->count);
    return slot;
}

/** @brief S1 bit indicating that the FCB retains its resolved user or path index. */
#define FCB_USER_VALID 0x80
/** @brief S1 bit selecting a monitor path index in place of the user number. */
#define FCB_MONITOR_PATH 0x40
/** @brief High bit of F7 marking a file found on the ZSDOS search path. */
#define FCB_PATH_FLAG 0x80

/** @brief Identify a miss that permits searching the next directory.
 * @param fr Result of opening a file in one directory.
 * @return True if the file or directory was missing.
 */
static bool lookup_miss(FRESULT fr)
{
    return fr == FR_NO_FILE || fr == FR_NO_PATH;
}

/** @brief Open a file in one CP/M area over FAT.
 * @param root Resolved FAT directory.
 * @param user CP/M user number.
 * @param[in,out] fcb File name and updated open state.
 * @param ro Whether the area is read-only.
 * @param[out] fr FatFs result.
 * @return CPMFS_OK or CPMFS_ERROR.
 */
static uint8_t open_area(const char* root, uint8_t user, fcb_t* fcb, bool ro, FRESULT* fr)
{
    *fr = cpmfs_user_open(root, user, fcb, ro, NULL);
    return *fr == FR_OK ? CPMFS_OK : CPMFS_ERROR;
}

/** @brief Open a file from the selected area or the read-only monitor path.
 * Unqualified exact names can fall back to search-path lookup on a miss.
 * @param root Resolved FAT directory of the selected area.
 * @param mb Request including the selected user and error mode.
 * @param[in,out] fcb File name and resulting handle state, including the resolved area.
 * @param ro Whether the selected area is read-only.
 * @param[out] fr FatFs result.
 * @return CPMFS_OK or CPMFS_ERROR.
 */
static uint8_t open_file(const char* root, const bdos_mailbox_t* mb, fcb_t* fcb,
                         bool ro, FRESULT* fr)
{
    uint8_t selected = mb->usernum;
    if (!standalone()) {
        bool exact = fcb->cr == 0xff;
        bool readonly = (fcb->fn[5] & 0x80) != 0;
        fcb->fn[6] &= 0x7f;
        fcb->fn[7] &= 0x7f;
        if (exact)
            fcb->cr = 0;
        *fr = cpmfs_user_open(root, selected, fcb, ro || readonly, FEAT_CPNET_FAT_CPM3 && exact ? &fcb->cr : NULL);
        if (readonly)
            fcb->fn[6] |= 0x80;
        return *fr == FR_OK ? CPMFS_OK : CPMFS_ERROR;
    }
    bool qualified = fcb->dr || (mb->error_mode && (fcb->s1 & FCB_USER_VALID));
    fcb->fn[6] &= 0x7f;
    uint8_t status = open_area(root, selected, fcb, ro, fr);
    if (status == CPMFS_OK) {
        fcb->s1 = FCB_USER_VALID | selected;
        return status;
    }
    char name[13];
    if (!FEAT_PATH || qualified || !lookup_miss(*fr) || !fcb_fatname(name, fcb->fn))
        return status;

    for (uint8_t i = 0; (root = searchpath_get(i)) != NULL; ++i) {
        status = open_area(root, 0, fcb, true, fr);
        if (status == CPMFS_OK) {
            fcb->s1 = FCB_USER_VALID | FCB_MONITOR_PATH | i;
            fcb->fn[6] |= FCB_PATH_FLAG;
            return status;
        }
        if (!lookup_miss(*fr))
            return status;
    }
    *fr = FR_NO_FILE;
    return CPMFS_ERROR;
}

/** @brief Write back the sequential FCB fields affected by record I/O.
 * Most sequential reads change only CR. A growing file can also change RC,
 * and extent boundaries can change the extent and allocation fields.
 * @param address Base address of the guest FCB.
 * @param fcb Updated FCB.
 * @param before Original sequential FCB bytes starting at the extent field.
 * @param overlapped Whether a DMA read may have overwritten the same guest fields.
 */
static void write_record_fcb(uint16_t address, const fcb_t* fcb, const uint8_t* before,
                             bool overlapped)
{
    const uint8_t first = offsetof(fcb_t, ex);
    const uint8_t* bytes = (const uint8_t*)fcb;
    if (overlapped) {
        mem_write16(address + first, bytes + first, FCB_SEQ_SIZE - first);
        return;
    }
    const uint8_t cr = offsetof(fcb_t, cr);
    uint8_t start = first;
    while (start < cr && before[start - first] == bytes[start])
        ++start;
    if (start < cr) {
        uint8_t end = cr;
        while (end > start + 1 && before[end - first - 1] == bytes[end - 1])
            --end;
        if (end == cr) {
            mem_write16(address + start, bytes + start, cr + 1 - start);
            return;
        }
        mem_write16(address + start, bytes + start, end - start);
    }
    if (before[cr - first] != fcb->cr)
        mem_write16(address + cr, &fcb->cr, 1);
}

/** @brief Translate a failed file operation, checking FAT attributes when access is denied.
 * @param root Resolved FAT directory.
 * @param mb Mailbox containing guest addresses and the CP/M function.
 * @param curfcb Guest FCB staged in AVR memory.
 * @param flags Access and record direction bits from the function table.
 * @param st CP/M operation result.
 * @param fr FatFs detail for diagnostics and extended errors.
 * @return BDOS error word.
 */
static NOINLINE uint16_t file_error(const char* root, const bdos_mailbox_t* mb,
                                    fcb_t* curfcb, uint8_t flags, uint8_t st, FRESULT fr)
{
    uint8_t cmd = mb->func;
    if (st != CPMFS_ERROR)
        return st;
    if (fr == FR_DISK_ERR || fr == FR_NOT_READY || fr == FR_WRITE_PROTECTED) {
        error_result(mb, curfcb, fr);
        return fr == FR_WRITE_PROTECTED ? 0x02ff : 0x01ff;
    }
    if (fr == FR_DENIED && ((flags & BDOS_F_WRITE_RECORD) || cmd == F_DELETE || cmd == F_RENAME)) {
        FILINFO info;
        char path[CPMFS_PATH_MAX];
        if (cpmfs_find_file(root, mb->usernum, curfcb->fn, path, &info) == FR_OK &&
            (info.fattrib & AM_RDO))
            return 0x03ff;
    }
    if (!standalone() && !lookup_miss(fr) && fr != FR_OK) {
        if (fr == FR_EXIST)
            return 0x08ff;
        if (fr == FR_INVALID_NAME || fr == FR_INVALID_PARAMETER)
            return 0x09ff;
        return 0x01ff;
    }
    if ((flags & (BDOS_F_READ_RECORD | BDOS_F_WRITE_RECORD)) || fr == FR_OK)
        return fr != FR_OK ? error_result(mb, curfcb, fr) : st;
    return cmd == F_MAKE ? error_result(mb, curfcb, fr) : search_result(mb, curfcb, fr);
}

/** @brief Stage one data record and write back the FCB fields changed by the transfer.
 * @param root Resolved FAT directory.
 * @param mb Mailbox containing guest addresses and the CP/M function.
 * @param curfcb Guest FCB staged in AVR memory.
 * @param flags Access and record direction bits from the function table.
 * @return BDOS record status.
 */
static NOINLINE uint16_t record_io(const char* root, const bdos_mailbox_t* mb,
                                   fcb_t* curfcb, uint8_t flags)
{
    if (mb->dma > UINT16_MAX - (RECSIZ - 1))
        return error_result(mb, curfcb, FR_INVALID_PARAMETER);
    bool writing = flags & BDOS_F_WRITE_RECORD;
    if (writing && !standalone() && (curfcb->fn[6] & 0x80))
        return 0x03ff;

    uint8_t buf[RECSIZ];
    uint8_t before[FCB_SEQ_SIZE - offsetof(fcb_t, ex)];
    if (writing)
        mem_read16(mb->dma, buf, RECSIZ);
    memcpy(before, (const uint8_t*)curfcb + offsetof(fcb_t, ex), sizeof before);
    bool was_clean = (curfcb->s2 & 0x80) != 0;
    FRESULT fr;
    uint8_t st = cpmfs_transfer_record(root, mb->usernum, curfcb,
                                      flags & (BDOS_F_WRITE_RECORD | BDOS_F_RAND), buf, &fr);
    if (st != CPMFS_OK)
        return file_error(root, mb, curfcb, flags, st, fr);
    if (!writing) {
        if (standalone() && was_clean)
            curfcb->s2 |= 0x80;
        mem_write16(mb->dma, buf, RECSIZ);
    }
    /* Compare address distances to avoid wrapping at the end of Z80 RAM. */
    uint16_t fcb_start = mb->de + offsetof(fcb_t, ex);
    bool overlapped = !writing && (mb->dma <= fcb_start
        ? fcb_start - mb->dma < RECSIZ
        : mb->dma - fcb_start < FCB_SEQ_SIZE - offsetof(fcb_t, ex));
    write_record_fcb(mb->de, curfcb, before, overlapped);
    return CPMFS_OK;
}

/** @brief Apply metadata-specific FCB conventions and copy results to the guest.
 * @param root Resolved FAT directory.
 * @param mb Mailbox containing guest addresses and the CP/M function.
 * @param curfcb Guest FCB staged in AVR memory.
 * @param flags Access and record direction bits from the function table.
 * @param drive_ro Effective protection used when opening files.
 * @return BDOS metadata status.
 */
static NOINLINE uint16_t file_metadata(const char* root, bool drive_ro,
                                       const bdos_mailbox_t* mb, fcb_t* curfcb, uint8_t flags)
{
    uint8_t cmd = mb->func;
    if (cmd == F_RANDREC) {
        fcb_setrand(curfcb, fcb_seqrecord(curfcb));
        mem_write16(mb->de + offsetof(fcb_t, r0), &curfcb->r0, 3);
        return CPMFS_OK;
    }
    FRESULT fr;
    bool exact = !standalone() && (curfcb->fn[5] & 0x80);
    bool truncate = FEAT_CPNET_FAT_CPM3 && cmd == F_TRUNC;
    if (truncate && !standalone() && (curfcb->fn[6] & 0x80))
        return 0x03ff;
    if (cmd == F_ATTRIB && exact) {
#if FEAT_CPNET_FAT_CPM3
        fr = cpmfs_set_byte_count(root, mb->usernum, curfcb->fn, curfcb->cr);
        if (fr != FR_OK)
            return fr == FR_WRITE_PROTECTED ? 0x02ff : CPMFS_ERROR;
#else
        return CPMFS_ERROR;
#endif
    }
    if (!standalone() && cmd == F_DELETE && (curfcb->fn[4] & 0x80))
        return CPMFS_OK; /* Password deletion on a passwordless export. */

    uint8_t st = cmd == F_OPEN ? open_file(root, mb, curfcb, drive_ro, &fr) :
        cpmfs_metadata(cmd, root, mb->usernum, curfcb, &fr);
    if (st != CPMFS_OK)
        return file_error(root, mb, curfcb, flags, st, fr);
    if (standalone() && cmd == F_MAKE)
        curfcb->s1 = FCB_USER_VALID | mb->usernum;
    if (standalone() && cmd == F_OPEN)
        curfcb->s2 |= 0x80;
    if (cmd == F_SIZE)
        mem_write16(mb->de + offsetof(fcb_t, r0), &curfcb->r0, 3);
    else if (cmd == F_OPEN || cmd == F_MAKE || truncate) {
        bool unlocked = !standalone() && (curfcb->fn[4] & 0x80) && !exact && !truncate;
        if (unlocked)
            fcb_setrand(curfcb, 0);
        mem_write16(mb->de, curfcb, unlocked || truncate ? sizeof *curfcb : FCB_SEQ_SIZE);
    }
    return CPMFS_OK;
}

NOINLINE void bdos_execute(uint16_t addr)
{
    bdos_mailbox_t mb;
    fcb_t curfcb;
    mem_read16(addr, &mb, sizeof mb);
    mb.ret = CPMFS_ERROR;
    mb.count = 0;
    if (!FEAT_CPNET_FAT && !launch_active)
        goto reply;
    if (!standalone())
        mb.error_mode = 1;

    /* Opcode metadata from flash. has_fcb controls whether the guest FCB must be read. */
    uint8_t flags = 0;
    if (mb.func <= F_WRITEZF)
        flags = pgm_read_byte(&bdos_flags[mb.func]);
    else if (FEAT_CPNET_FAT_CPM3 && mb.func == F_TRUNC)
        flags = BDOS_F_FCB | BDOS_F_RAND | BDOS_F_WRITE;
    else if (FEAT_BDOS_FAT_FILE_STAMP_WRITE && mb.func == 103)
        flags = BDOS_F_FCB | BDOS_F_BOUND | BDOS_F_WRITE;
    bool has_fcb = (flags & BDOS_F_FCB) != 0;
    /* Resolved FAT root and effective drive_ro flag. log_fcb is NULL until the FCB is available. */
    const char* root = NULL;
    uint8_t drv = mb.curdrv;
    bool drive_ro = false;
    fcb_t* log_fcb = NULL;

    if (has_fcb) {
        /* Select the full FCB including random record fields. fcb_len is the corresponding guest byte count. */
        bool random_record = (flags & BDOS_F_RAND) != 0;
        uint8_t fcb_len = random_record ? sizeof(fcb_t) : FCB_SEQ_SIZE;
        uint8_t required = (mb.func == F_SIZE || (!standalone() && (mb.func == F_OPEN || mb.func == F_MAKE))) ? sizeof(fcb_t) : fcb_len;
        if (mb.de > UINT16_MAX - (required - 1))
            goto reply;
        mem_read16(mb.de, &curfcb, fcb_len);
        if (!random_record)
            curfcb.r0 = curfcb.r1 = curfcb.r2 = 0;
        log_fcb = &curfcb;
    }
#if FEAT_DEBUG_BDOS
    if (bdos_debug)
        log_op(PSTR("Before"), &mb, log_fcb);
#endif

    if (has_fcb) {
        /* Allow Search First to scan all names/extents. drv selects the current drive or the one in the FCB. */
        bool wildcard_user = (mb.func == F_SFIRST && (curfcb.dr & 0x7f) == '?');
        drv = (wildcard_user || curfcb.dr == 0) ? mb.curdrv : (uint8_t)(curfcb.dr - 1u);
        bool path_hit = standalone() && (curfcb.s1 & (FCB_USER_VALID | FCB_MONITOR_PATH)) ==
                (FCB_USER_VALID | FCB_MONITOR_PATH) &&
            (curfcb.fn[6] & FCB_PATH_FLAG) && mb.func != F_OPEN && mb.func != F_MAKE;
        if (path_hit) {
            root = searchpath_get(curfcb.s1 & 31);
            drive_ro = true;
            mb.usernum = 0;
        } else {
            if (standalone() && ((flags & BDOS_F_BOUND) || mb.error_mode) && (curfcb.s1 & FCB_USER_VALID))
                mb.usernum = curfcb.s1 & 31;
            if (mb.usernum <= (standalone() ? 31 : 15))
                root = drive_root(drv);
        }

        if (!standalone() && mb.usernum > 15) {
            mb.ret = 0x09ff;
            goto reply;
        }
        if (mb.func == F_ATTRIB &&
            ((curfcb.fn[0] | curfcb.fn[1] | curfcb.fn[2] | curfcb.fn[3] | curfcb.fn[7]) & 0x80))
            goto reply;
        if (mb.func == F_SFIRST) {
            bool unsupported = !FEAT_CPNET_FAT_CPM3 && !standalone() && curfcb.dr == 0xbf;
            if (!root || unsupported || (!wildcard_user && curfcb.ex != '?' && curfcb.ex >= EXTCNT)) {
                cpmfs_close_search();
                search_drive = UINT8_MAX;
                if (!standalone())
                    mb.ret = root ? 0x09ff : 0x04ff;
                goto reply;
            }
        }
        if (!root) {
            if (!path_hit)
                mb.ret = 0x04ff;
            goto reply;
        }
        if (drv < CPNET_MAX_DRIVES) {
            uint8_t bit = 1u << drv;
            logged_drives |= bit;
            drive_ro |= (readonly_vector(mb.rodsk) & bit) != 0;
        }
        if (drive_ro && (flags & BDOS_F_WRITE)) {
            error_result(&mb, log_fcb, FR_WRITE_PROTECTED);
            mb.ret = 0x02ff;
            goto reply;
        }
    }

    switch (mb.func) {
    case 103: {
        if (!FEAT_BDOS_FAT_FILE_STAMP_WRITE)
            break;
        uint16_t stamp[2];  /* FAT date and time, packed by the guest. */
        if (mb.dma > UINT16_MAX - (sizeof stamp - 1))
            break;
        mem_read16(mb.dma, stamp, sizeof stamp);
        if (cpmfs_set_mtime(root, mb.usernum, curfcb.fn, stamp[0], stamp[1]) == FR_OK)
            mb.ret = 1;
        break;
    }
    case BDOS_PROBE:
        mb.ret = BDOS_REVISION;
        break;
#if FEAT_CPNET_FAT
    case F_FLUSH:
        mb.ret = cpmfs_sync(NULL) == FR_OK ? 0 : 0x01ff;
        break;
    case F_FREEBLK:
        mb.ret = cpmfs_close_cache() == FR_OK ? 0 : 0x01ff;
        break;
    case DRV_FREE:
        mb.ret = reset_selected(mb.de) == FR_OK ? 0 : 0x01ff;
        break;
    case S_GETTIME: {
        uint8_t time[5] = {0};
        if (mb.dma <= UINT16_MAX - (sizeof time - 1)) {
            cpm3_get_clock(time);
            mem_write16(mb.dma, time, sizeof time);
            mb.ret = 0;
        }
        break;
    }
#endif
    case BDOS_CLOCK_READ:
    case BDOS_CLOCK_WRITE: {
        zsdos_clock_t clock;
        if (mb.de > UINT16_MAX - (sizeof clock - 1))
            break;
        if (mb.func == BDOS_CLOCK_WRITE) {
            if (!FEAT_BDOS_FAT_CLOCK_SET)
                break;
            mem_read16(mb.de, &clock, sizeof clock);
            if (cpm_set_clock(&clock))
                mb.ret = 1;
        } else if (cpm_get_clock(&clock)) {
            mem_write16(mb.de, &clock, sizeof clock);
            mb.ret = 1;
        }
        break;
    }
    case DRV_ALLRESET:
    case DRV_RESET: {
        bool all = mb.func == DRV_ALLRESET;
        FRESULT fr;
        if (all) {
            fr = cpmfs_close_cache();
            if (fr == FR_OK)
                fr = cpmfs_close_search();
            if (fr == FR_OK)
                search_drive = UINT8_MAX;
        } else {
            fr = reset_selected(mb.de);
        }
        if (!standalone()) {
            mb.ret = fr == FR_OK ? 0 : 0x01ff;
            break;
        }
        if (fr == FR_OK) {
            uint8_t reset = all ? UINT8_MAX : (uint8_t)mb.de;
            logged_drives &= ~reset;
            uint8_t drive = all ? 0 : mb.curdrv;
            bool present;
            if (!drive_root(drive)) {
                mb.ret = 0x04ff;
                break;
            }
            login_drive(drive);
            fr = submit_present(&present);
            if (fr == FR_OK) {
                mb.ret = present ? 0xff : 0;
                break;
            }
        }
        error_result(&mb, NULL, fr);
        mb.ret = 0x01ff;
        break;
    }
    case DRV_SET:
#if FEAT_CPNET_FAT
    case F_DIRLBL:
#endif
    case DRV_ALLOCVEC: {
        uint8_t drive = mb.func == DRV_ALLOCVEC ? mb.curdrv : (uint8_t)mb.de;
        if (drive_root(drive)) {
            login_drive(drive);
            mb.ret = FEAT_CPNET_FAT_CPM3 && mb.func == F_DIRLBL ? 1 : CPMFS_OK;
        } else if (mb.func != DRV_ALLOCVEC) {
            mb.ret = 0x04ff;
        } else {
            mb.ret = error_result(&mb, NULL, FR_INVALID_PARAMETER);
        }
        break;
    }
    case DRV_LOGINVEC:
        mb.ret = mounted_drives() & (standalone() ? logged_drives : UINT8_MAX);
        break;
    case DRV_ROVEC:
        mb.ret = readonly_vector(mb.rodsk);
        break;
    case F_SFIRST:
    case F_SNEXT:
        mb.ret = search_files(root, drv, &mb, log_fcb);
        break;
    default:
        /* The FCB flags table already identifies every ordinary file operation. */
        if (flags & (BDOS_F_READ_RECORD | BDOS_F_WRITE_RECORD))
            mb.ret = record_io(root, &mb, &curfcb, flags);
        else if (has_fcb)
            mb.ret = file_metadata(root, drive_ro, &mb, &curfcb, flags);
        else
            mb.ret = error_result(&mb, NULL, FR_INVALID_PARAMETER);
        break;
    }
reply:
#if FEAT_BENCHMARK
    bench_bdos(mb.func);
    if (mb.ret == CPMFS_OK && (mb.func == F_READ || mb.func == F_WRITE))
        bench_record(mb.func == F_WRITE, curfcb.fn);
#endif
#if FEAT_DEBUG_BDOS
    if (bdos_debug)
        log_op(PSTR("After"), &mb, log_fcb);
#endif

    /* Aligned copy of the result for writing just the packed return field. */
    mem_write16(addr + offsetof(bdos_mailbox_t, ret),
                (const uint8_t*)&mb + offsetof(bdos_mailbox_t, ret), sizeof mb.ret + sizeof mb.count);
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
    logged_drives = 1;
    search_drive = UINT8_MAX;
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
    mem_write16(DEFFCB, &deffcb, sizeof(fcb_t));
    mem_write16(DEFDMA, tail, BDOS_COMMAND_TAIL_SIZE);
    mem_write_banked(DMA_MAILBOX_ADDR + offsetof(bdos_mailbox_t, usernum), &bdos_initial_user, 1);
    launch_active = true;
}

void bdos_finish(void)
{
    launch_active = false;
}
#endif
