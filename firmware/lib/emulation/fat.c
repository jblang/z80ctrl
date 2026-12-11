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
 * @brief Handle-based native FatFs DMA interface on port 0x07.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "cpmfs.h"
#include "diskimg.h"
#include "ffwrap.h"
#include "memory.h"
#include "memstream.h"
#include "dma.h"

/** @brief Firmware-owned file object and state for a native handle. */
typedef struct {
    FIL fp;    /**< Open FatFs file and current file position. */
    bool open; /**< Whether the guest handle is valid. */
    bool err;  /**< Byte-channel error latch, separate from the FatFs file error. */
} file_slot_t;

/** @brief Firmware-owned directory cursor for a native handle. */
typedef struct {
    DIR dp;    /**< FatFs directory cursor used by READDIR. */
    bool open; /**< Whether the guest directory handle is valid. */
} dir_slot_t;

/** @brief Open file table indexed by the guest file handle. */
static file_slot_t file_slots[FAT_MAX_FILES];
/** @brief Open directory table indexed by the guest directory handle. */
static dir_slot_t dir_slots[FAT_MAX_DIRS];

/** @brief Discard the BDOS directory cursor after a successful native writer close or sync.
 * @param fp Native file handle whose access mode identifies writers.
 */
static void invalidate_writer(const FIL* fp)
{
    if (FEAT_BDOS_FAT && (fp->flag & FA_WRITE))
        cpmfs_invalidate();
}

void fat_close_all(void)
{
    /* i indexes the native file slots. */
    for (uint8_t i = 0; i < FAT_MAX_FILES; i++) {
        if (file_slots[i].open) {
            FIL* fp = &file_slots[i].fp;
            if (f_close(fp) == FR_OK)
                invalidate_writer(fp);
            file_slots[i].open = false;
        }
        file_slots[i].err = false;
    }
    /* i indexes the native directory slots. */
    for (uint8_t i = 0; i < FAT_MAX_DIRS; i++) {
        if (dir_slots[i].open) {
            f_closedir(&dir_slots[i].dp);
            dir_slots[i].open = false;
        }
    }
}

/** @brief Flush CP/M file handles and invalidate both directory searches.
 * @return FR_OK when all handles were released, or the first failure.
 */
static FRESULT prepare_fat_mutation(void)
{
    if (!FEAT_BDOS_FAT)
        return FR_OK;
    FRESULT fr = cpmfs_close_cache();
    if (fr == FR_OK)
        fr = cpmfs_close_search();
    return fr;
}

FRESULT fat_check_open(const FIL* file, bool writing)
{
    for (uint8_t i = 0; i < FAT_MAX_FILES; i++) {
        const file_slot_t* slot = &file_slots[i];
        if (slot->open && (writing || (slot->fp.flag & FA_WRITE)) &&
            ffw_same_file(file, &slot->fp))
            return FR_LOCKED;
    }
    return FR_OK;
}

/** @brief Check access conflicts by FAT directory entry before opening or changing a path.
 * @param path FAT path to check.
 * @param writing Whether the operation requires write access.
 * @param close_cpmfs Close conflicting CP/M handles after the access check.
 * @return FR_OK for an available or absent file, otherwise the conflict or filesystem error.
 */
static FRESULT probe_file(const char* path, bool writing, bool close_cpmfs)
{
    FIL probe;
    FRESULT fr = f_open(&probe, path, FA_READ);
    if (fr != FR_OK)
        return fr == FR_NO_FILE ? FR_OK : fr;
    fr = diskimg_has_file(&probe) ? FR_DENIED :
        fat_check_open(&probe, writing);
    if (FEAT_BDOS_FAT && fr == FR_OK && close_cpmfs)
        fr = cpmfs_close_file(&probe, !writing);
    FRESULT closed = f_close(&probe);
    return fr == FR_OK ? closed : fr;
}

FRESULT fat_guard_mutation(const char* path, bool close_cpmfs)
{
    return probe_file(path, true, close_cpmfs);
}

/** @brief Check native access and invalidate cached CP/M state before a mutation.
 * @param path Target FAT path.
 * @param mutating Whether this request may modify the file.
 * @param native_reader Whether a reader needs a cached CP/M writer flushed.
 * @return FR_OK on success, otherwise a conflict or filesystem error.
 */
static FRESULT check_file_guard(const char* path, bool mutating, bool native_reader)
{
    FRESULT fr = probe_file(path, mutating, native_reader);
    return fr == FR_OK && mutating ? prepare_fat_mutation() : fr;
}

/** @brief Fill native metadata fields and optionally copy the packed directory entry.
 * @param dst Guest destination address, or zero to omit the packed result.
 * @param fno FatFs information to encode.
 * @param[in,out] mb Mailbox receiving file size and attributes.
 * @return FR_OK or FR_INVALID_PARAMETER for a result that would wrap.
 */
static __attribute__((noinline)) FRESULT write_stat_to_guest(
    uint16_t dst, const FILINFO* fno, fat_mailbox_t* mb)
{
    if (dst != 0 && (uint32_t)dst + sizeof(fat_stat_t) > 0x10000UL)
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
        mem_write(dst, &st, sizeof st);
    }
    return FR_OK;
}

/** @brief Stream a native file transfer in the current guest mapping.
 * @param[in,out] mb Requested buffer and byte count. Returns actual bytes and file position.
 * @param fp Open native file handle.
 * @param writing True to write from guest RAM, false to read into guest RAM.
 * @return FatFs status. A checked short write reports an error with the partial count.
 */
static __attribute__((noinline)) FRESULT rw_op(fat_mailbox_t* mb, FIL* fp, bool writing)
{
    if ((uint32_t)mb->buf1 + mb->buf2 > 0x10000UL) {
        mb->buf2 = 0;
        return FR_INVALID_PARAMETER;
    }

    FRESULT fr = writing && mb->buf2 ? prepare_fat_mutation() : FR_OK;
    if (fr != FR_OK) {
        mb->buf2 = 0;
        return fr;
    }
    /* Shared transfer buffer. transferred counts actual bytes and fr records the transfer result. */
    uint8_t scratch[128];
    uint32_t transferred = 0;
    fr = writing
        ? mem_stream_to_file(fp, mem_read, mb->buf1, mb->buf2, scratch, sizeof scratch, false, &transferred)
        : mem_stream_from_file(fp, mem_write, mb->buf1, mb->buf2, scratch, sizeof scratch, false, false, &transferred);
    mb->buf2 = (uint16_t)transferred;
    mb->ofs = (uint32_t)f_tell(fp);
    return fr;
}

/** @brief Dispatch a native FAT command whose operand is a path.
 * @param[in,out] mb Guest path address and command fields, with result fields updated.
 * @param cmd Path-based FAT opcode.
 * @return FatFs result or a parameter error.
 */
static __attribute__((noinline)) FRESULT path_op(fat_mailbox_t* mb, uint8_t cmd)
{
    /* Validated path operand, or current-directory scratch for GETCWD. */
    char path[FAT_PATH_MAX];
    if (cmd == FAT_CMD_GETCWD) {
        /* Lookup or guest-copy status. len counts returned path bytes excluding its NUL. */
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
        /* First unused slot in the handle table for this object type. */
        uint8_t slot = 0;
        while (slot < FAT_MAX_FILES && file_slots[slot].open)
            slot++;
        if (slot >= FAT_MAX_FILES)
            return FR_TOO_MANY_OPEN_FILES;

        /* Status from checking the path against mounted images and open files. */
        FRESULT fr = check_file_guard(path, (mb->flags & (uint8_t)~FA_READ) != 0,
                                     mb->flags == FA_READ);
        if (fr != FR_OK)
            return fr;

        /* FatFs object owned by the chosen free file slot. */
        FIL* fp = &file_slots[slot].fp;
        memset(fp, 0, sizeof *fp);
        fr = f_open(fp, path, mb->flags);
        if (fr != FR_OK)
            return fr;
        if (diskimg_has_file(fp)) {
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
        /* FatFs metadata populated by stat or by advancing the directory cursor. */
        FILINFO fno;
        /* Status of the path metadata lookup. */
        FRESULT fr = f_stat(path, &fno);
        return fr == FR_OK ? write_stat_to_guest(mb->buf2, &fno, mb) : fr;
    }
    case FAT_CMD_OPENDIR: {
        /* First unused slot in the handle table for this object type. */
        uint8_t slot = 0;
        while (slot < FAT_MAX_DIRS && dir_slots[slot].open)
            slot++;
        if (slot >= FAT_MAX_DIRS)
            return FR_TOO_MANY_OPEN_FILES;
        memset(&dir_slots[slot].dp, 0, sizeof dir_slots[slot].dp);
        /* Directory open result, controlling whether the handle is registered. */
        FRESULT fr = f_opendir(&dir_slots[slot].dp, path[0] == '\0' ? "." : path);
        if (fr == FR_OK) {
            dir_slots[slot].open = true;
            mb->handle = slot;
        }
        return fr;
    }
    case FAT_CMD_MKDIR: {
        FRESULT fr = prepare_fat_mutation();
        return fr == FR_OK ? f_mkdir(path) : fr;
    }
    case FAT_CMD_UNLINK: {
        /* Status from checking the path against mounted images and open files. */
        FRESULT fr = check_file_guard(path, true, false);
        return fr == FR_OK ? f_unlink(path) : fr;
    }
    case FAT_CMD_RENAME: {
        /* Validated destination path for the rename. */
        char new_path[FAT_PATH_MAX];
        if (!mem_read_cstr(mb->buf2, new_path, sizeof new_path) || new_path[0] == '\0')
            return FR_INVALID_NAME;
        /* Status from checking the path against mounted images and open files. */
        FRESULT fr = fat_guard_mutation(path, false);
        if (fr == FR_OK)
            fr = check_file_guard(new_path, true, false);
        return fr == FR_OK ? f_rename(path, new_path) : fr;
    }
    case FAT_CMD_CHDIR:
        return f_chdir(path);
    case FAT_CMD_CHMOD: {
        /* Status from checking the path against mounted images and open files. */
        FRESULT fr = check_file_guard(path, true, false);
        return fr == FR_OK ? f_chmod(path, mb->handle, mb->flags) : fr;
    }
    case FAT_CMD_GETFREE: {
        /* Free cluster count, volume pointer fs, and status fr from FatFs. */
        DWORD fre_clust = 0;
        FATFS* fs = NULL;
        FRESULT fr = f_getfree(path, &fre_clust, &fs);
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

__attribute__((noinline)) void fat_execute(uint8_t cmd)
{
    /* AVR-side copy of the guest request and resulting fields. */
    fat_mailbox_t mb;
    mem_read(DMA_MAILBOX_ADDR, &mb, sizeof mb);
    mb.reserved = 0;

    /* Operation result written to the mailbox status byte. */
    FRESULT fr;
    if (cmd >= FAT_CMD_CLOSE && cmd <= FAT_CMD_SYNC) {
        if (cmd == FAT_CMD_CLOSE && mb.handle == 0xff) {
            fat_close_all();
            fr = FR_OK;
        } else if (mb.handle >= FAT_MAX_FILES || !file_slots[mb.handle].open) {
            fr = FR_INVALID_OBJECT;
        } else {
            /* Validated open file selected by the mailbox handle. */
            FIL* fp = &file_slots[mb.handle].fp;
            if (cmd == FAT_CMD_CLOSE) {
                fr = f_close(fp);
                if (fr == FR_OK)
                    invalidate_writer(fp);
                file_slots[mb.handle].open = false;
                file_slots[mb.handle].err = false;
            } else if (cmd == FAT_CMD_SEEK) {
                fr = mb.ofs > f_size(fp) && (fp->flag & FA_WRITE) ? prepare_fat_mutation() : FR_OK;
                if (fr == FR_OK)
                    fr = f_lseek(fp, mb.ofs);
                mb.ofs = (uint32_t)f_tell(fp);
            } else if (cmd == FAT_CMD_TRUNC || cmd == FAT_CMD_SYNC) {
                if (cmd == FAT_CMD_TRUNC) {
                    fr = prepare_fat_mutation();
                    if (fr == FR_OK)
                        fr = f_truncate(fp);
                } else {
                    fr = f_sync(fp);
                    if (fr == FR_OK)
                        invalidate_writer(fp);
                }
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
    mem_write(DMA_MAILBOX_ADDR, &mb, sizeof mb);
}

uint8_t fat_chan_status(uint8_t handle)
{
    if (handle >= FAT_MAX_FILES || !file_slots[handle].open)
        return 0x80;
    /* Native file object bound to the byte channel. */
    FIL* fp = &file_slots[handle].fp;
    /* Accumulated FAT channel status bits. */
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
    /* Native file object bound to the byte channel. */
    FIL* fp = &file_slots[handle].fp;
    if (!(fp->flag & FA_READ)) {
        file_slots[handle].err = true;
        return 0xFF;
    }
    /* Readback byte, actual count br, and read result fr. */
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
    /* Native file object bound to the byte channel. */
    FIL* fp = &file_slots[handle].fp;
    /* Actual write count and write status. Either can indicate a failed byte transfer. */
    UINT bw = 0;
    FRESULT fr = prepare_fat_mutation();
    if (fr == FR_OK)
        fr = f_write(fp, &data, 1, &bw);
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
        FIL* fp = &file_slots[handle].fp;
        if (f_sync(fp) != FR_OK)
            file_slots[handle].err = true;
        else
            invalidate_writer(fp);
    }
}
