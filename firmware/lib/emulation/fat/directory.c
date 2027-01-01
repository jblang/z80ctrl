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
 * @brief Native FAT directory cursors and guest metadata records.
 */

#include <string.h>
#include "internal.h"
#include "compiler.h"
#include "memory.h"

/** @brief Firmware-owned directory cursor for a native handle. */
typedef struct {
    DIR dp;    /**< FatFs directory cursor used by READDIR. */
    bool open; /**< Whether the guest directory handle is valid. */
} dir_slot_t;

/** @brief Open directory table indexed by the guest directory handle. */
static dir_slot_t slots[FAT_MAX_DIRS];

/** @brief Close one cursor and release its handle even after a close error.
 * @param slot Occupied directory slot.
 * @return FatFs close status.
 */
static FRESULT close_cursor(dir_slot_t* slot)
{
    FRESULT fr = f_closedir(&slot->dp);
    slot->open = false;
    return fr;
}

FRESULT directory_close_all(void)
{
    FRESULT result = FR_OK;
    for (uint8_t i = 0; i < FAT_MAX_DIRS; i++) {
        if (slots[i].open) {
            FRESULT fr = close_cursor(&slots[i]);
            if (result == FR_OK)
                result = fr;
        }
    }
    return result;
}

void directory_drop_all(void)
{
    for (uint8_t i = 0; i < FAT_MAX_DIRS; i++)
        slots[i].open = false;
}

FRESULT directory_open(fat_mailbox_t* mb, const char* path)
{
    uint8_t slot = 0;
    while (slot < FAT_MAX_DIRS && slots[slot].open)
        slot++;
    if (slot >= FAT_MAX_DIRS)
        return FR_TOO_MANY_OPEN_FILES;
    memset(&slots[slot].dp, 0, sizeof slots[slot].dp);
    FRESULT fr = f_opendir(&slots[slot].dp, path[0] == '\0' ? "." : path);
    if (fr == FR_OK) {
        slots[slot].open = true;
        mb->handle = slot;
    }
    return fr;
}

NOINLINE FRESULT directory_write_stat(
    uint16_t dst, const FILINFO* fno, fat_mailbox_t* mb)
{
    if (dst != 0 && dst > UINT16_MAX - (sizeof(fat_stat_t) - 1))
        return FR_INVALID_PARAMETER;
    mb->ofs = (uint32_t)fno->fsize;
    mb->flags = fno->fattrib;
    if (dst != 0) {
        /* Packed metadata staged in AVR RAM, with a NUL-terminated filename. */
        fat_stat_t st = {
            .fsize = (uint32_t)fno->fsize,
            .fdate = fno->fdate,
            .ftime = fno->ftime,
            .fattrib = fno->fattrib,
        };
        strncpy(st.fname, fno->fname, sizeof st.fname - 1);
        mem_write16(dst, &st, sizeof st);
    }
    return FR_OK;
}

FRESULT directory_request(fat_mailbox_t* mb, uint8_t cmd)
{
    if (mb->handle >= FAT_MAX_DIRS || !slots[mb->handle].open)
        return FR_INVALID_OBJECT;
    dir_slot_t* slot = &slots[mb->handle];
    if (cmd == FAT_CMD_CLOSEDIR)
        return close_cursor(slot);
    if (!mb->buf1)
        return FR_INVALID_PARAMETER;
    /* At end of directory FatFs sets only fname[0]. */
    FILINFO info = { 0 };
    FRESULT fr = f_readdir(&slot->dp, &info);
    mb->reserved = !info.fname[0];
    return fr == FR_OK ? directory_write_stat(mb->buf1, &info, mb) : fr;
}
