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
 * @brief Open, create, close and size requests with guest FCB writeback.
 */

#include "internal.h"
#include "searchpath.h"
#include "memory.h"
#include "ffwrap.h"
#include "compiler.h"

#if FEAT_CPM_FAT
/** @brief Open or create a file and populate the CP/M extent and attributes.
 * @param root Normalized FAT directory.
 * @param fcb File name or open pattern and extent to update.
 * @param make True to create a new file.
 * @param drive_ro Effective drive write protection.
 * @param byte_count Optional last-record byte-count destination.
 * @return FR_OK or a path or FatFs error.
 */
static FRESULT open_or_create(const char* root, fcb_t* fcb, bool make, bool drive_ro,
                              uint8_t* byte_count)
{
    uint8_t mode = FA_READ | FA_WRITE;
    FRESULT fr;
    char path[BDOS_PATH_MAX];

    if (!make && path_wildcard(fcb->fn)) {
        FILINFO info;
        fr = path_lookup_pattern(root, fcb->fn, &info, path);
        if (fr != FR_OK)
            return fr;
        fcb_setname(fcb->fn, info.fname);
        if ((info.fattrib & AM_RDO) || drive_ro)
            mode = FA_READ;
    } else {
        fr = path_exact(root, fcb->fn, path);
        if (fr != FR_OK)
            return fr;
        if (make)
            mode |= FA_CREATE_NEW;
        else if (drive_ro)
            mode = FA_READ;
    }

    file_slot_t* slot;
    fr = cache_open(path, mode, !make && (mode & FA_WRITE) != 0, &slot);
    if (fr != FR_OK)
        return fr;
    if (make) {
        fr = search_close_path(path);
        if (fr != FR_OK)
            return fr;
        fcb_setseq(fcb, 0);
        fcb->s1 = 0;
    } else {
        fcb->s2 = 0;
        fcb_set_attributes(fcb->fn, slot->attr);
    }
    fcb_update_extent(fcb, fcb_seqoffset(fcb), f_size(&slot->file));
    if (byte_count)
        *byte_count = FEAT_CPNET_FAT_CPM3 ? f_size(&slot->file) % RECSIZ : 0;
    return FR_OK;
}

/** @brief Open a file and optionally return its last-record byte count.
 * @param root FAT drive root. NULL, empty, or a dot selects the current directory.
 * @param user Requested user number from zero through BDOS_MAX_USER.
 * @param[in,out] fcb Exact name or wildcard selector, updated with file attributes and extent.
 * @param drive_ro True to open the file read-only.
 * @param[out] byte_count Optional file length modulo 128, written on success.
 * @return FR_OK or a validation or FatFs error.
 */
FRESULT metadata_open(const char* root, uint8_t user, fcb_t* fcb, bool drive_ro,
                      uint8_t* byte_count)
{
    root = path_root(root);
    return path_valid_root_user(root, user) ? open_or_create(root, fcb, false, drive_ro, byte_count) :
        FR_INVALID_PARAMETER;
}

/** @brief Open a file from the selected area or the read-only monitor path.
 * Unqualified exact names can fall back to search-path lookup on a miss.
 * @param root Resolved FAT directory of the selected area.
 * @param mb Request including the selected user and error mode.
 * @param[in,out] fcb File name and resulting handle state, including the resolved area.
 * @param ro Whether the selected area is read-only.
 * @return FatFs result.
 */
static FRESULT open_selected(const char* root, const bdos_mailbox_t* mb, fcb_t* fcb, bool ro)
{
    uint8_t selected = mb->usernum;
    if (!launch_standalone()) {
        bool exact = fcb->cr == 0xff;
        bool readonly = (fcb->fn[5] & 0x80) != 0;
        fcb->fn[6] &= 0x7f;
        fcb->fn[7] &= 0x7f;
        if (exact)
            fcb->cr = 0;
        FRESULT fr = metadata_open(root, selected, fcb, ro || readonly, FEAT_CPNET_FAT_CPM3 && exact ? &fcb->cr : NULL);
        if (readonly)
            fcb->fn[6] |= 0x80;
        return fr;
    }
    bool qualified = fcb->dr || (mb->error_mode && (fcb->s1 & FCB_USER_VALID));
    fcb->fn[6] &= 0x7f;
    FRESULT fr = metadata_open(root, selected, fcb, ro, NULL);
    if (fr == FR_OK) {
        fcb->s1 = FCB_USER_VALID | selected;
        return fr;
    }
    char name[13];
    if (!FEAT_PATH || qualified || !ffw_missing(fr) || !fcb_fatname(name, fcb->fn))
        return fr;

    for (uint8_t i = 0; (root = searchpath_get(i)) != NULL; ++i) {
        fr = metadata_open(root, 0, fcb, true, NULL);
        if (fr == FR_OK) {
            fcb->s1 = FCB_USER_VALID | FCB_MONITOR_PATH | i;
            fcb->fn[6] |= FCB_PATH_FLAG;
            return fr;
        }
        if (!ffw_missing(fr))
            return fr;
    }
    return FR_NO_FILE;
}

/** @brief Close a cached file or validate an uncached file by its exact FCB name.
 * @param root Normalized FAT directory.
 * @param fcb FCB holding an exact filename.
 * @return FR_OK or the lookup or close status.
 */
static FRESULT close_by_name(const char* root, const fcb_t* fcb)
{
    char path[BDOS_PATH_MAX];
    FRESULT fr = path_exact(root, fcb->fn, path);
    if (fr != FR_OK)
        return fr;
    file_slot_t* slot;
    fr = cache_find_alias(path, &slot);
    if (fr != FR_OK)
        return fr;
    if (slot)
        return cache_close_slot(slot);
    FILINFO info;
    return path_stat_file(path, &info);
}

/** @brief Store the rounded-up record count of an exact or wildcard file in the FCB.
 * @param root Normalized FAT directory.
 * @param fcb File selector and destination random record fields.
 * @return FR_OK or a lookup or synchronization error.
 */
static FRESULT get_file_size(const char* root, fcb_t* fcb)
{
    char path[BDOS_PATH_MAX];
    FILINFO info;
    bool pattern = path_wildcard(fcb->fn);
    FRESULT fr = pattern ? path_lookup_pattern(root, fcb->fn, &info, path) :
        path_exact(root, fcb->fn, path);
    if (fr != FR_OK)
        return fr;

    file_slot_t* slot;
    fr = cache_find_alias(path, &slot);
    if (fr != FR_OK)
        return fr;
    if (slot) {
        info.fsize = f_size(&slot->file);
    } else if (!pattern) {
        fr = path_stat_file(path, &info);
    }
    if (fr == FR_OK)
        fcb_setrand(fcb, fcb_record_count(info.fsize));
    return fr;
}

/** @brief Create, close, delete, rename, set attributes, size, or truncate a file.
 * The mailbox checks drive write protection before dispatching mutations.
 * @param op CP/M file function number from bdos/calls.h.
 * @param root FAT drive directory, or NULL for the current directory.
 * @param user CP/M user number.
 * @param fcb File name and operation-specific parameters and result fields.
 * @param[out] out_fr Optional FatFs result.
 * @return CP/M status for the selected operation.
 */
NOINLINE uint8_t metadata_apply(uint8_t op, const char* root, uint8_t user, fcb_t* fcb, FRESULT* out_fr)
{
    FRESULT fr = FR_OK;
    uint8_t status = BDOS_ERROR;
    root = path_root(root);
    if (!path_valid_root_user(root, user)) {
        fr = FR_INVALID_PARAMETER;
#if FEAT_CPNET_FAT_CPM3
    } else if (op == F_TRUNC) {
        status = record_truncate(root, fcb, &fr);
#endif
    } else {
        switch (op) {
        case F_MAKE:
            fr = open_or_create(root, fcb, true, false, NULL);
            break;
        case F_CLOSE:
            fr = close_by_name(root, fcb);
            break;
        case F_DELETE:
        case F_RENAME:
        case F_ATTRIB:
            fr = mutate_files(root, op, fcb);
            break;
        case F_SIZE:
            fr = get_file_size(root, fcb);
            break;
        default:
            fr = FR_INVALID_PARAMETER;
            break;
        }
        status = fr == FR_OK ? BDOS_OK : BDOS_ERROR;
    }
    if (out_fr)
        *out_fr = fr;
    return status;
}

/** @brief Apply metadata-specific FCB conventions and copy results to the guest.
 * @param root Resolved FAT directory.
 * @param mb Mailbox containing guest addresses and the CP/M function.
 * @param fcb Guest FCB staged in AVR memory.
 * @param flags Access and record direction bits from the function table.
 * @param drive_ro Effective protection used when opening files.
 * @return BDOS metadata status.
 */
NOINLINE uint16_t metadata_request(const char* root, bool drive_ro,
                                   const bdos_mailbox_t* mb, fcb_t* fcb, uint8_t flags)
{
    uint8_t cmd = mb->func;
    if (cmd == F_SETSTAMP) {
        uint16_t stamp[2];  /* Packed FAT date and time. */
        if (mb->dma > UINT16_MAX - (sizeof stamp - 1))
            return BDOS_ERROR;
        mem_read16(mb->dma, stamp, sizeof stamp);
        return mutate_set_mtime(root, mb->usernum, fcb->fn, stamp[0], stamp[1]) == FR_OK
            ? 1 : BDOS_ERROR;
    }
    FRESULT fr;
    bool exact = !launch_standalone() && (fcb->fn[5] & 0x80);
    bool truncate = FEAT_CPNET_FAT_CPM3 && cmd == F_TRUNC;
    if (truncate && !launch_standalone() && (fcb->fn[6] & 0x80))
        return 0x03ff;
    if (cmd == F_ATTRIB && exact) {
#if FEAT_CPNET_FAT_CPM3
        fr = record_set_byte_count(root, mb->usernum, fcb->fn, fcb->cr);
        if (fr != FR_OK)
            return fr == FR_WRITE_PROTECTED ? 0x02ff : BDOS_ERROR;
#else
        return BDOS_ERROR;
#endif
    }
    if (!launch_standalone() && cmd == F_DELETE && (fcb->fn[4] & 0x80))
        return BDOS_OK; /* Password deletion on a passwordless export. */

    uint8_t st;
    if (cmd == F_RANDREC) {
        fcb_setrand(fcb, fcb_seqrecord(fcb));
        st = BDOS_OK;
    } else if (cmd == F_OPEN) {
        fr = open_selected(root, mb, fcb, drive_ro);
        st = fr == FR_OK ? BDOS_OK : BDOS_ERROR;
    } else {
        st = metadata_apply(cmd, root, mb->usernum, fcb, &fr);
    }
    if (st != BDOS_OK)
        return error_file(root, mb, fcb, flags, st, fr);
    if (launch_standalone() && cmd == F_MAKE)
        fcb->s1 = FCB_USER_VALID | mb->usernum;
    if (launch_standalone() && cmd == F_OPEN)
        fcb->s2 |= 0x80;
    if (cmd == F_SIZE || cmd == F_RANDREC)
        mem_write16(mb->de + offsetof(fcb_t, r0), &fcb->r0, 3);
    else if (cmd == F_OPEN || cmd == F_MAKE || truncate) {
        bool unlocked = !launch_standalone() && (fcb->fn[4] & 0x80) && !exact && !truncate;
        if (unlocked)
            fcb_setrand(fcb, 0);
        mem_write16(mb->de, fcb, unlocked || truncate ? sizeof *fcb : FCB_SEQ_SIZE);
    }
    return BDOS_OK;
}

#endif
