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

/**
 * @file
 * @ingroup guest
 * @brief Guest DMA, sequential and random record I/O and file truncation.
 */

#include <string.h>

#include "internal.h"
#include "ffwrap.h"
#include "compiler.h"
#include "memory.h"

#if FEAT_CPM_FAT
/** @brief Set the sequential fields and refresh their extent metadata.
 * @param fcb FCB to update.
 * @param slot Open file supplying its current size.
 * @param position New sequential byte position.
 */
static void update_fcb_position(fcb_t* fcb, const file_slot_t* slot, uint32_t position)
{
    fcb_setseq(fcb, position);
    fcb_update_extent(fcb, position, f_size(&slot->file));
}

/** @brief Position a file at an exact byte offset, skipping redundant seeks.
 * @param file Open FatFs file.
 * @param offset Required byte position.
 * @return FR_OK, FR_INT_ERR if the seek was clipped, or a FatFs error.
 */
static FRESULT seek_file(FIL* file, uint32_t offset)
{
    if (offset == f_tell(file))
        return FR_OK;
    FRESULT fr = f_lseek(file, offset);
    return fr == FR_OK && offset != f_tell(file) ? FR_INT_ERR : fr;
}

/** @brief Extend a file with zero bytes up to a requested position.
 * @param file Writable FatFs file.
 * @param offset First byte past the zero-filled gap.
 * @return FR_OK or the seek or write error.
 */
static FRESULT fill_gap(FIL* file, uint32_t offset)
{
    uint8_t zero[RECSIZ] = { 0 };
    FRESULT fr = seek_file(file, f_size(file));
    while (fr == FR_OK && f_tell(file) < offset) {
        uint32_t remaining = offset - f_tell(file);
        UINT count, length = remaining < RECSIZ ? (UINT)remaining : RECSIZ;
        fr = ffw_write_exact(file, zero, length, &count);
    }
    return fr;
}

/** @brief Transfer a single record on a resolved drive with the requested access.
 * @param root Drive directory, or NULL for the current directory.
 * @param user CP/M user number.
 * @param fcb File name, extent and record position.
 * @param mode Sequential or random read or write. The caller enforces drive protection.
 * @param buffer Source or destination for 128 bytes.
 * @param[out] out_fr Optional FatFs result, FR_OK for logical EOF or range errors.
 * @return CP/M record status.
 */
uint8_t record_transfer(const char* root, uint8_t user, fcb_t* fcb, uint8_t mode,
                        uint8_t buffer[RECSIZ], FRESULT* out_fr)
{
    FRESULT ignored;
    FRESULT* fr = out_fr ? out_fr : &ignored;
    *fr = FR_OK;
    root = path_root(root);
    if (!path_valid_root_user(root, user)) {
        *fr = FR_INVALID_PARAMETER;
        return BDOS_ERROR;
    }
    bool random = mode & BDOS_RANDOM_READ;
    bool writing = mode & BDOS_SEQ_WRITE;
    uint32_t offset = random ? fcb_randoffset(fcb) : fcb_seqoffset(fcb);
    if (offset >= FILE_LIMIT) {
        if (random)
            return BDOS_RECORD_RANGE;
        return writing ? BDOS_DISK_FULL : BDOS_EOF;
    }

    file_slot_t* slot;
    *fr = cache_open_record(root, fcb, writing, &slot);
    if (*fr != FR_OK)
        return BDOS_ERROR;

    FIL* file = &slot->file;
    uint32_t size = f_size(file);
    if (!writing && offset >= size)
        return random && offset / EXTSIZ > (size ? (size - 1) / EXTSIZ : 0)
            ? BDOS_UNWRITTEN_EXTENT : BDOS_EOF;

    *fr = offset > size ? fill_gap(file, offset) : seek_file(file, offset);
    UINT count;
    if (writing) {
        if (*fr == FR_OK)
            *fr = ffw_write_exact(file, buffer, RECSIZ, &count);
        if (*fr != FR_OK)
            return *fr == FR_DENIED ? BDOS_DISK_FULL : BDOS_ERROR;
        slot->attr |= AM_ARC;
    } else {
        if (*fr == FR_OK)
            *fr = f_read(file, buffer, RECSIZ, &count);
        if (*fr != FR_OK)
            return BDOS_ERROR;
        if (!count)
            return BDOS_EOF;
        memset(buffer + count, 0x1a, RECSIZ - count);
    }
    update_fcb_position(fcb, slot, random ? offset : offset + RECSIZ);
    return BDOS_OK;
}

/** @brief Write back the sequential FCB fields affected by record I/O.
 * Most sequential reads change only CR. A growing file can also change RC,
 * and extent boundaries can change the extent and allocation fields.
 * @param address Base address of the guest FCB.
 * @param fcb Updated FCB.
 * @param before Original sequential FCB bytes starting at the extent field.
 * @param overlapped Whether a DMA read may have overwritten the same guest fields.
 */
static void write_fcb(uint16_t address, const fcb_t* fcb, const uint8_t* before,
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

/** @brief Stage one data record and write back the FCB fields changed by the transfer.
 * @param root Resolved FAT directory.
 * @param mb Mailbox containing guest addresses and the CP/M function.
 * @param fcb Guest FCB staged in AVR memory.
 * @param flags Access and record direction bits from the function table.
 * @return BDOS record status.
 */
NOINLINE uint16_t record_request(const char* root, const bdos_mailbox_t* mb,
                                 fcb_t* fcb, uint8_t flags)
{
    if (mb->dma > UINT16_MAX - (RECSIZ - 1))
        return error_result(mb, fcb, FR_INVALID_PARAMETER);
    bool writing = flags & BDOS_F_WRITE_RECORD;
    if (writing && !launch_standalone() && (fcb->fn[6] & 0x80))
        return 0x03ff;

    uint8_t buf[RECSIZ];
    uint8_t before[FCB_SEQ_SIZE - offsetof(fcb_t, ex)];
    if (writing)
        mem_read16(mb->dma, buf, RECSIZ);
    memcpy(before, (const uint8_t*)fcb + offsetof(fcb_t, ex), sizeof before);
    bool was_clean = (fcb->s2 & 0x80) != 0;
    FRESULT fr;
    uint8_t st = record_transfer(root, mb->usernum, fcb,
                                 flags & (BDOS_F_WRITE_RECORD | BDOS_F_RAND), buf, &fr);
    if (st != BDOS_OK)
        return error_file(root, mb, fcb, flags, st, fr);
    if (!writing) {
        if (launch_standalone() && was_clean)
            fcb->s2 |= 0x80;
        mem_write16(mb->dma, buf, RECSIZ);
    }
    /* Compare address distances to avoid wrapping at the end of Z80 RAM. */
    uint16_t fcb_start = mb->de + offsetof(fcb_t, ex);
    bool overlapped = !writing && (mb->dma <= fcb_start
        ? fcb_start - mb->dma < RECSIZ
        : mb->dma - fcb_start < FCB_SEQ_SIZE - offsetof(fcb_t, ex));
    write_fcb(mb->de, fcb, before, overlapped);
    return BDOS_OK;
}

#if FEAT_CPNET_FAT_CPM3
/** @brief Truncate and synchronize a writable cached file.
 * @param slot Writable cache slot.
 * @param offset Desired file length in bytes.
 * @return FR_OK or the seek, truncate, or sync error.
 */
static FRESULT shrink_file(file_slot_t* slot, uint32_t offset)
{
    FRESULT fr = seek_file(&slot->file, offset);
    if (fr == FR_OK)
        fr = f_truncate(&slot->file);
    if (fr == FR_OK) {
        slot->attr |= AM_ARC;
        fr = f_sync(&slot->file);
    }
    return fr;
}

/** @brief Truncate at the FCB random record position and refresh its extent fields.
 * @param root Normalized FAT directory.
 * @param fcb Filename and random position, with sequential fields updated on success.
 * @param fr FatFs status when a file operation is attempted.
 * @return CP/M success, range, or error status.
 */
uint8_t record_truncate(const char* root, fcb_t* fcb, FRESULT* fr)
{
    uint32_t offset = fcb_randoffset(fcb);
    if (offset >= FILE_LIMIT)
        return BDOS_RECORD_RANGE;

    file_slot_t* slot;
    *fr = cache_open_record(root, fcb, true, &slot);
    if (*fr != FR_OK)
        return BDOS_ERROR;

    if (offset > f_size(&slot->file))
        return BDOS_ERROR;
    if (offset < f_size(&slot->file))
        *fr = shrink_file(slot, offset);
    if (*fr != FR_OK)
        return BDOS_ERROR;

    update_fcb_position(fcb, slot, offset);
    return BDOS_OK;
}

/** @brief Adjust the CP/M 3 last record without changing the record count.
 * @param root FAT drive root. NULL, empty, or a dot selects the current directory.
 * @param user Requested user number from zero through BDOS_MAX_USER.
 * @param name Eleven-byte exact FCB filename.
 * @param count Bytes in the last partial record, with zero indicating a full or empty record.
 * @return FR_OK or a validation, write, truncate, or sync error.
 */
FRESULT record_set_byte_count(const char* root, uint8_t user, const uint8_t* name, uint8_t count)
{
    if (count >= RECSIZ)
        return FR_INVALID_PARAMETER;
    char path[BDOS_PATH_MAX];
    FRESULT fr = path_resolve(root, user, name, path);
    if (fr != FR_OK)
        return fr;

    file_slot_t* slot;
    fr = cache_open(path, FA_READ | FA_WRITE, false, &slot);
    if (fr != FR_OK)
        return fr;
    uint32_t size = f_size(&slot->file);
    if (size == 0)
        return count == 0 ? FR_OK : FR_INVALID_PARAMETER;
    uint32_t end = (fcb_record_count(size) - 1) * RECSIZ + (count ? count : RECSIZ);
    if (end < size)
        return shrink_file(slot, end);
    if (end > size) {
        fr = fill_gap(&slot->file, end);
        if (fr == FR_OK) {
            slot->attr |= AM_ARC;
            fr = f_sync(&slot->file);
        }
    }
    return fr;
}

#endif
#endif
