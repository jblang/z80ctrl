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
 * @ingroup guest
 * @brief Native FAT file handles, access conflicts and guest data transfers.
 */

#include <string.h>
#include "internal.h"
#include "simh/acia.h"
#include "bdos/bdos.h"
#include "compiler.h"
#include "simh/image.h"
#include "ffwrap.h"
#include "memory.h"
#include "memstream.h"

/** @brief Firmware-owned file object and state for a native handle. */
typedef struct {
    FIL fp;    /**< Open FatFs file and current file position. */
    bool open; /**< Whether the guest handle is valid. */
} file_slot_t;

/** @brief Open file table indexed by the guest file handle. */
static file_slot_t slots[FAT_MAX_FILES];

FRESULT fat_check_open(const FIL* file, bool writing)
{
    if (acia_conflict(file, writing))
        return FR_LOCKED;
    if (!FEAT_NATIVE_FAT)
        return FR_OK;
    for (uint8_t i = 0; i < FAT_MAX_FILES; i++) {
        const file_slot_t* slot = &slots[i];
        if (slot->open && (writing || (slot->fp.flag & FA_WRITE)) &&
            ffw_same_file(file, &slot->fp))
            return FR_LOCKED;
    }
    return FR_OK;
}

/** @brief Discard buffered CP/M directory entries after a native writer closes or syncs.
 * @param fp Native file handle whose access mode identifies writers.
 */
static void invalidate_after_write(const FIL* fp)
{
    if (FEAT_CPM_FAT && (fp->flag & FA_WRITE))
        bdos_invalidate_search();
}

/** @brief Close one native file and release its handle.
 * @param slot Open native file slot.
 * @return FatFs close result.
 */
static FRESULT close_file(file_slot_t* slot)
{
    FRESULT fr = f_close(&slot->fp);
    if (fr == FR_OK)
        invalidate_after_write(&slot->fp);
    slot->open = false;
    return fr;
}

FRESULT file_close_all(void)
{
    FRESULT result = FR_OK;
    for (uint8_t i = 0; i < FAT_MAX_FILES; i++) {
        if (slots[i].open) {
            FRESULT fr = close_file(&slots[i]);
            if (result == FR_OK)
                result = fr;
        }
    }
    return result;
}

FRESULT file_sync_all(void)
{
    FRESULT result = FR_OK;
    for (uint8_t i = 0; i < FAT_MAX_FILES; i++) {
        if (slots[i].open && (slots[i].fp.flag & FA_WRITE)) {
            FRESULT fr = f_sync(&slots[i].fp);
            if (fr == FR_OK)
                invalidate_after_write(&slots[i].fp);
            else if (result == FR_OK)
                result = fr;
        }
    }
    return result;
}

void file_drop_all(void)
{
    for (uint8_t i = 0; i < FAT_MAX_FILES; i++)
        slots[i].open = false;
}

FRESULT file_open(fat_mailbox_t* mb, const char* path)
{
    if (path[0] == '\0')
        return FR_INVALID_NAME;
    uint8_t slot = 0;
    while (slot < FAT_MAX_FILES && slots[slot].open)
        slot++;
    if (slot >= FAT_MAX_FILES)
        return FR_TOO_MANY_OPEN_FILES;

    FRESULT fr = fat_check_access(path, mb->flags);
    if (fr != FR_OK)
        return fr;

    FIL* fp = &slots[slot].fp;
    memset(fp, 0, sizeof *fp);
    fr = f_open(fp, path, mb->flags);
    if (fr != FR_OK)
        return fr;
    if (simh_image_has_file(fp)) {
        f_close(fp);
        return FR_DENIED;
    }
    slots[slot].open = true;
    mb->handle = slot;
    mb->ofs = (uint32_t)f_size(fp);
    return FR_OK;
}

/** @brief Stream a native file transfer in the current guest mapping.
 * @param[in,out] mb Requested buffer and byte count. Returns actual bytes and file position.
 * @param fp Open native file handle.
 * @param writing True to write from guest RAM, false to read into guest RAM.
 * @return FatFs status. A checked short write reports an error with the partial count.
 */
static NOINLINE FRESULT transfer_data(fat_mailbox_t* mb, FIL* fp, bool writing)
{
    if ((uint32_t)mb->buf1 + mb->buf2 > 0x10000UL) {
        mb->buf2 = 0;
        return FR_INVALID_PARAMETER;
    }

    FRESULT fr = writing && mb->buf2 ? fat_close_bdos() : FR_OK;
    if (fr != FR_OK) {
        mb->buf2 = 0;
        return fr;
    }
    /* A sector-sized buffer lets aligned FatFs transfers bypass the shared window. */
    uint8_t scratch[512];
    uint32_t transferred = 0;
    fr = writing
        ? mem_stream_to_file(fp, mem_read, mb->buf1, mb->buf2, scratch, sizeof scratch, false, &transferred)
        : mem_stream_from_file(fp, mem_write, mb->buf1, mb->buf2, scratch, sizeof scratch,
                               false, false, &transferred);
    mb->buf2 = (uint16_t)transferred;
    mb->ofs = (uint32_t)f_tell(fp);
    return fr;
}

FRESULT file_request(fat_mailbox_t* mb, uint8_t cmd)
{
    if (mb->handle >= FAT_MAX_FILES || !slots[mb->handle].open) {
        if (cmd == FAT_CMD_READ || cmd == FAT_CMD_WRITE)
            mb->buf2 = 0;
        return FR_INVALID_OBJECT;
    }
    file_slot_t* slot = &slots[mb->handle];
    FIL* fp = &slot->fp;
    FRESULT fr;
    switch (cmd) {
    case FAT_CMD_CLOSE:
        return close_file(slot);
    case FAT_CMD_READ:
    case FAT_CMD_WRITE:
        return transfer_data(mb, fp, cmd == FAT_CMD_WRITE);
    case FAT_CMD_SEEK:
        fr = mb->ofs > f_size(fp) && (fp->flag & FA_WRITE) ? fat_close_bdos() : FR_OK;
        if (fr == FR_OK)
            fr = f_lseek(fp, mb->ofs);
        mb->ofs = (uint32_t)f_tell(fp);
        return fr;
    case FAT_CMD_TRUNC:
        fr = fat_close_bdos();
        if (fr == FR_OK)
            fr = f_truncate(fp);
        break;
    case FAT_CMD_SYNC:
        fr = f_sync(fp);
        if (fr == FR_OK)
            invalidate_after_write(fp);
        break;
    default:
        return FR_INVALID_PARAMETER;
    }
    mb->ofs = (uint32_t)f_size(fp);
    return fr;
}
