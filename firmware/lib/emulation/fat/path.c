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
 * @brief Native FAT pathname commands and guest string buffers.
 */

#include <stddef.h>

#include "internal.h"
#include "compiler.h"
#include "memstream.h"

/** @brief Scratch buffers held by path_request() so dispatch() keeps a compact frame. */
typedef struct {
    char path[FAT_PATH_MAX]; /**< Validated path operand or GETCWD result buffer. */
    union {
        FILINFO fno;                 /**< Metadata populated by FAT_CMD_STAT. */
        char new_path[FAT_PATH_MAX]; /**< Validated destination path for FAT_CMD_RENAME. */
    };
} path_work_t;

/** @brief Dispatch a native FAT command whose operand is a path.
 * @param[in,out] mb Guest path address and command fields, with result fields updated.
 * @param cmd Path-based FAT opcode.
 * @param work Caller-supplied path and metadata scratch storage.
 * @return FatFs result or a parameter error.
 */
static NOINLINE FRESULT dispatch(fat_mailbox_t* mb, uint8_t cmd, path_work_t* work)
{
    if (cmd == FAT_CMD_GETCWD) {
        /* Lookup or guest-copy status. len counts returned path bytes excluding its NUL. */
        FRESULT fr = f_getcwd(work->path, sizeof work->path);
        uint16_t len = 0;
        if (fr == FR_OK) {
            fr = mem_write_cstr(mb->buf1, mb->buf2, work->path, &len);
            if (fr == FR_OK)
                mb->buf2 = len;
        }
        return fr;
    }

    if (cmd == FAT_CMD_GETFREE && mb->buf1 == 0)
        work->path[0] = '\0';
    else if (!mem_read_cstr(mb->buf1, work->path, sizeof work->path))
        return FR_INVALID_NAME;

    switch (cmd) {
    case FAT_CMD_OPEN:
        return file_open(mb, work->path);
    case FAT_CMD_OPENDIR:
        return directory_open(mb, work->path);
    case FAT_CMD_STAT: {
        FRESULT fr = f_stat(work->path, &work->fno);
        return fr == FR_OK ? directory_write_stat(mb->buf2, &work->fno, mb) : fr;
    }
    case FAT_CMD_MKDIR: {
        FRESULT fr = fat_close_bdos();
        return fr == FR_OK ? f_mkdir(work->path) : fr;
    }
    case FAT_CMD_UNLINK: {
        FRESULT fr = fat_check_access(work->path, FA_WRITE);
        return fr == FR_OK ? f_unlink(work->path) : fr;
    }
    case FAT_CMD_RENAME: {
        if (!mem_read_cstr(mb->buf2, work->new_path, sizeof work->new_path) || work->new_path[0] == '\0')
            return FR_INVALID_NAME;
        FRESULT fr = fat_guard_mutation(work->path, false);
        if (fr == FR_OK)
            fr = fat_check_access(work->new_path, FA_WRITE);
        return fr == FR_OK ? f_rename(work->path, work->new_path) : fr;
    }
    case FAT_CMD_CHDIR:
        return f_chdir(work->path);
    case FAT_CMD_CHMOD: {
        FRESULT fr = fat_check_access(work->path, FA_WRITE);
        return fr == FR_OK ? f_chmod(work->path, mb->handle, mb->flags) : fr;
    }
    case FAT_CMD_GETFREE: {
        DWORD fre_clust = 0;
        FATFS* fs = NULL;
        FRESULT fr = f_getfree(work->path, &fre_clust, &fs);
        if (fr == FR_OK) {
            /* Sectors per cluster on the queried volume. */
            uint16_t csize = fs ? fs->csize : 0;
            mb->buf2 = csize;
            mb->ofs = csize >= 2 ? (uint32_t)fre_clust * (csize >> 1) : (uint32_t)(fre_clust >> 1);
        }
        return fr;
    }
    default:
        return FR_INVALID_PARAMETER;
    }
}

NOINLINE FRESULT path_request(fat_mailbox_t* mb, uint8_t cmd)
{
    path_work_t work;
    return dispatch(mb, cmd, &work);
}
