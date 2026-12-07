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
 * @file fat.c Handle-based native FatFs DMA interface on port 0x07
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "cpmfs.h"
#include "diskimg.h"
#include "memory.h"
#include "memstream.h"
#include "fat.h"

typedef struct {
    FIL fp;
    bool open;
    bool err;
} file_slot_t;

typedef struct {
    DIR dp;
    bool open;
} dir_slot_t;

static file_slot_t file_slots[FAT_MAX_FILES];
static dir_slot_t dir_slots[FAT_MAX_DIRS];

void fat_close_all(void)
{
    for (uint8_t i = 0; i < FAT_MAX_FILES; i++) {
        if (file_slots[i].open) {
            f_close(&file_slots[i].fp);
            file_slots[i].open = false;
        }
        file_slots[i].err = false;
    }
    for (uint8_t i = 0; i < FAT_MAX_DIRS; i++) {
        if (dir_slots[i].open) {
            f_closedir(&dir_slots[i].dp);
            dir_slots[i].open = false;
        }
    }
}

/* Guard mounted disk images and active open handles when FF_FS_LOCK == 0. */
static __attribute__((noinline)) FRESULT check_file_guard(const char* path, bool mutating)
{
    DWORD sclust = 0;
    FRESULT fr = diskimg_probe_cluster(path, &sclust);
    if (fr != FR_OK)
        return fr;

    if (sclust != 0) {
        for (uint8_t i = 0; i < FAT_MAX_FILES; i++) {
            if (file_slots[i].open && file_slots[i].fp.obj.sclust == sclust &&
                (mutating || (file_slots[i].fp.flag & FA_WRITE)))
                return FR_LOCKED;
        }
    }
    if (mutating)
        cpmfs_close_cache();
    return FR_OK;
}

static __attribute__((noinline)) FRESULT write_stat_to_guest(
    uint16_t dst, const FILINFO* fno, fat_mailbox_t* mb)
{
    if (dst != 0 && (uint32_t)dst + sizeof(fat_stat_t) > 0x10000UL)
        return FR_INVALID_PARAMETER;
    mb->ofs = (uint32_t)fno->fsize;
    mb->flags = fno->fattrib;
    if (dst != 0) {
        fat_stat_t st = {
            .fsize = (uint32_t)fno->fsize,
            .fdate = fno->fdate,
            .ftime = fno->ftime,
            .fattrib = fno->fattrib,
        };
        strncpy(st.fname, fno->fname, sizeof st.fname - 1);
        mem_write(dst, &st, sizeof st);
    }
    return FR_OK;
}

static __attribute__((noinline)) FRESULT rw_op(fat_mailbox_t* mb, FIL* fp, bool writing)
{
    if ((uint32_t)mb->buf1 + mb->buf2 > 0x10000UL) {
        mb->buf2 = 0;
        return FR_INVALID_PARAMETER;
    }

    uint8_t scratch[128];
    uint32_t transferred = 0;
    FRESULT fr = writing
        ? mem_stream_to_file(fp, mem_read, mb->buf1, mb->buf2, scratch, sizeof scratch, false, &transferred)
        : mem_stream_from_file(fp, mem_write, mb->buf1, mb->buf2, scratch, sizeof scratch, false, false, &transferred);
    mb->buf2 = (uint16_t)transferred;
    mb->ofs = (uint32_t)f_tell(fp);
    return fr;
}

static __attribute__((noinline)) FRESULT path_op(fat_mailbox_t* mb, uint8_t cmd)
{
    char path[FAT_PATH_MAX];
    if (cmd == FAT_CMD_GETCWD) {
        FRESULT fr = f_getcwd(path, sizeof path);
        uint16_t len = 0;
        if (fr == FR_OK) {
            fr = mem_write_cstr(mb->buf1, mb->buf2, path, &len);
            if (fr == FR_OK)
                mb->buf2 = len;
        }
        return fr;
    }

    if (cmd == FAT_CMD_GETFREE && mb->buf1 == 0)
        path[0] = '\0';
    else if (!mem_read_cstr(mb->buf1, path, sizeof path))
        return FR_INVALID_NAME;

    switch (cmd) {
    case FAT_CMD_OPEN: {
        if (path[0] == '\0')
            return FR_INVALID_NAME;
        uint8_t slot = 0;
        while (slot < FAT_MAX_FILES && file_slots[slot].open)
            slot++;
        if (slot >= FAT_MAX_FILES)
            return FR_TOO_MANY_OPEN_FILES;

        FRESULT fr = check_file_guard(path, (mb->flags & (uint8_t)~FA_READ) != 0);
        if (fr != FR_OK)
            return fr;

        FIL* fp = &file_slots[slot].fp;
        memset(fp, 0, sizeof *fp);
        fr = f_open(fp, path, mb->flags);
        if (fr != FR_OK)
            return fr;
        if (diskimg_is_cluster_mounted(fp->obj.sclust)) {
            f_close(fp);
            return FR_DENIED;
        }
        file_slots[slot].open = true;
        file_slots[slot].err = false;
        mb->handle = slot;
        mb->ofs = (uint32_t)f_size(fp);
        return FR_OK;
    }
    case FAT_CMD_STAT: {
        FILINFO fno;
        FRESULT fr = f_stat(path, &fno);
        return fr == FR_OK ? write_stat_to_guest(mb->buf2, &fno, mb) : fr;
    }
    case FAT_CMD_OPENDIR: {
        uint8_t slot = 0;
        while (slot < FAT_MAX_DIRS && dir_slots[slot].open)
            slot++;
        if (slot >= FAT_MAX_DIRS)
            return FR_TOO_MANY_OPEN_FILES;
        memset(&dir_slots[slot].dp, 0, sizeof dir_slots[slot].dp);
        FRESULT fr = f_opendir(&dir_slots[slot].dp, path[0] == '\0' ? "." : path);
        if (fr == FR_OK) {
            dir_slots[slot].open = true;
            mb->handle = slot;
        }
        return fr;
    }
    case FAT_CMD_MKDIR:
        return f_mkdir(path);
    case FAT_CMD_UNLINK: {
        FRESULT fr = check_file_guard(path, true);
        return fr == FR_OK ? f_unlink(path) : fr;
    }
    case FAT_CMD_RENAME: {
        char new_path[FAT_PATH_MAX];
        if (!mem_read_cstr(mb->buf2, new_path, sizeof new_path) || new_path[0] == '\0')
            return FR_INVALID_NAME;
        FRESULT fr = check_file_guard(path, true);
        if (fr == FR_OK)
            fr = check_file_guard(new_path, true);
        return fr == FR_OK ? f_rename(path, new_path) : fr;
    }
    case FAT_CMD_CHDIR:
        return f_chdir(path);
    case FAT_CMD_CHMOD: {
        FRESULT fr = check_file_guard(path, true);
        return fr == FR_OK ? f_chmod(path, mb->handle, mb->flags) : fr;
    }
    case FAT_CMD_GETFREE: {
        DWORD fre_clust = 0;
        FATFS* fs = NULL;
        FRESULT fr = f_getfree(path, &fre_clust, &fs);
        if (fr == FR_OK) {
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

__attribute__((noinline)) void fat_execute(uint16_t mb_addr, uint8_t cmd)
{
    if ((uint32_t)mb_addr + sizeof(fat_mailbox_t) > 0x10000UL)
        return;

    fat_mailbox_t mb;
    mem_read(mb_addr, &mb, sizeof mb);
    mb.reserved = 0;

    FRESULT fr;
    if (cmd >= FAT_CMD_CLOSE && cmd <= FAT_CMD_SYNC) {
        if (cmd == FAT_CMD_CLOSE && mb.handle == 0xff) {
            fat_close_all();
            fr = FR_OK;
        } else if (mb.handle >= FAT_MAX_FILES || !file_slots[mb.handle].open) {
            fr = FR_INVALID_OBJECT;
        } else {
            FIL* fp = &file_slots[mb.handle].fp;
            if (cmd == FAT_CMD_CLOSE) {
                fr = f_close(fp);
                file_slots[mb.handle].open = false;
                file_slots[mb.handle].err = false;
            } else if (cmd == FAT_CMD_SEEK) {
                fr = f_lseek(fp, mb.ofs);
                mb.ofs = (uint32_t)f_tell(fp);
            } else if (cmd == FAT_CMD_TRUNC || cmd == FAT_CMD_SYNC) {
                fr = cmd == FAT_CMD_TRUNC ? f_truncate(fp) : f_sync(fp);
                mb.ofs = (uint32_t)f_size(fp);
            } else {
                fr = rw_op(&mb, fp, cmd == FAT_CMD_WRITE);
            }
        }
    } else if (cmd == FAT_CMD_READDIR || cmd == FAT_CMD_CLOSEDIR) {
        if (mb.handle >= FAT_MAX_DIRS || !dir_slots[mb.handle].open) {
            fr = FR_INVALID_OBJECT;
        } else if (cmd == FAT_CMD_CLOSEDIR) {
            fr = f_closedir(&dir_slots[mb.handle].dp);
            dir_slots[mb.handle].open = false;
        } else if (mb.buf1 == 0) {
            fr = FR_INVALID_PARAMETER;
        } else {
            FILINFO fno;
            fr = f_readdir(&dir_slots[mb.handle].dp, &fno);
            if (fr == FR_OK)
                fr = write_stat_to_guest(mb.buf1, &fno, &mb);
        }
    } else {
        fr = path_op(&mb, cmd);
    }

    mb.status = (uint8_t)fr;
    mem_write(mb_addr, &mb, sizeof mb);
}

uint8_t fat_chan_status(uint8_t handle)
{
    if (handle >= FAT_MAX_FILES || !file_slots[handle].open)
        return 0x80;
    FIL* fp = &file_slots[handle].fp;
    uint8_t st = 0;
    if ((fp->flag & FA_READ) && !f_eof(fp))
        st |= 0x01;
    if (fp->flag & FA_WRITE)
        st |= 0x02;
    if (file_slots[handle].err || f_error(fp))
        st |= 0x80;
    return st;
}

uint8_t fat_chan_read(uint8_t handle)
{
    if (handle >= FAT_MAX_FILES || !file_slots[handle].open)
        return 0xFF;
    FIL* fp = &file_slots[handle].fp;
    if (!(fp->flag & FA_READ)) {
        file_slots[handle].err = true;
        return 0xFF;
    }
    uint8_t data = 0xFF;
    UINT br = 0;
    FRESULT fr = f_read(fp, &data, 1, &br);
    if (fr != FR_OK) {
        file_slots[handle].err = true;
        return 0xFF;
    }
    return br == 1 ? data : 0xFF;
}

void fat_chan_write(uint8_t handle, uint8_t data)
{
    if (handle >= FAT_MAX_FILES || !file_slots[handle].open)
        return;
    FIL* fp = &file_slots[handle].fp;
    UINT bw = 0;
    FRESULT fr = f_write(fp, &data, 1, &bw);
    if (fr != FR_OK || bw != 1)
        file_slots[handle].err = true;
}

void fat_chan_control(uint8_t handle, uint8_t data)
{
    if (handle >= FAT_MAX_FILES || !file_slots[handle].open)
        return;
    if (data & 0x01)
        file_slots[handle].err = false;
    if (data & 0x02) {
        if (f_sync(&file_slots[handle].fp) != FR_OK)
            file_slots[handle].err = true;
    }
}
