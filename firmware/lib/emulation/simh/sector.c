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
 * @brief Raw floppy sectors and 512-byte image block transfers.
 */

#include <stdio.h>
#include "internal.h"
#include "compiler.h"
#include "diskio.h"
#include "ffwrap.h"
#include "harvard.h"

#if FEAT_BENCHMARK
#include "../../../include/benchmark.h"
#endif

#if FEAT_DISK_IMAGES
/** @brief Recover a FatFs cursor left between clusters after a disk error.
 * @param fp Open image handle with FR_DISK_ERR latched.
 * @return Rewind result. A failed rewind leaves the error latched for retry.
 */
static NOINLINE FRESULT rewind_after_error(FIL* fp)
{
    fp->err = FR_OK;
    FRESULT fr = f_lseek(fp, 0);
    if (fr != FR_OK)
        fp->err = FR_DISK_ERR;
    return fr;
}

#if FEAT_SIMH_FLOPPY
/** @brief Convert zero-based track and sector coordinates to the byte offset. */
#define RAW137_OFFSET(track, sector) \
    ((FSIZE_t)((track) * SIMH_RAW137_SPT + (sector)) * SIMH_RAW137_SIZE)

/** @brief Seek to a raw sector, checking for a clipped seek on a full volume.
 * @param fp Open image handle.
 * @param offset Byte offset of the sector.
 * @return FR_OK at the requested position or a FatFs error.
 */
static FRESULT seek_raw_sector(FIL* fp, FSIZE_t offset)
{
    if (f_error(fp) == FR_DISK_ERR) {
        FRESULT fr = rewind_after_error(fp);
        if (fr != FR_OK) {
            printf_P(PSTR("error seeking file: %S\n"), ffw_error(fr));
            return fr;
        }
    }
    if (!f_error(fp) && f_tell(fp) == offset)
        return FR_OK;
    FRESULT fr = ffw_seek(fp, offset);
    if (fr == FR_OK && f_tell(fp) != offset) {
        puts_P(PSTR("disk image seek did not reach requested sector"));
        return FR_DENIED;
    }
    return fr;
}

FRESULT sector_read_floppy(uint8_t unit, uint8_t track, uint8_t sector, uint8_t* buf, UINT* br)
{
    *br = 0;
    simh_image_t* slot = image_slot(unit);
    if (!image_is_floppy(slot))
        return FR_NOT_READY;
    FIL* fp = &slot->fp;
    FSIZE_t offset = RAW137_OFFSET(track, sector);
    /* Seeking past EOF on a writable FatFs handle extends the image. */
    if (offset >= f_size(fp))
        return FR_OK;
    FRESULT fr = seek_raw_sector(fp, offset);
    return fr == FR_OK ? ffw_read(fp, buf, SIMH_RAW137_SIZE, br) : fr;
}

NOINLINE bool sector_can_write_floppy(const simh_image_t* slot, uint8_t track, uint8_t sector)
{
    return image_is_floppy(slot) && !slot->readonly &&
        RAW137_OFFSET(track, sector) + SIMH_RAW137_SIZE <= f_size(&slot->fp);
}

FRESULT sector_write_floppy(uint8_t unit, uint8_t track, uint8_t sector, const uint8_t* buf, UINT* bw)
{
    simh_image_t* slot = image_slot(unit);
    if (!slot || !slot->mounted)
        return FR_NOT_READY;
    if (!sector_can_write_floppy(slot, track, sector))
        return FR_DENIED;
    FIL* fp = &slot->fp;
    FRESULT fr = seek_raw_sector(fp, RAW137_OFFSET(track, sector));
    return fr == FR_OK ? ffw_write(fp, buf, SIMH_RAW137_SIZE, bw) : fr;
}
#endif

#if FEAT_SIMH_HDSK
/** @brief Validate the HDSK block and position its file for a transfer.
 * @param unit Monitor slot selected by the controller.
 * @param lba Zero-based block number.
 * @param writing True for a write, which requires writable media.
 * @return Positioned file or NULL for an invalid request or seek failure.
 */
static NOINLINE FIL* seek_block(uint8_t unit, uint32_t lba, bool writing)
{
    simh_image_t* slot = image_slot(unit);
    if (!image_is_hdsk(slot) || (writing && slot->readonly))
        return NULL;

    FIL* fp = &slot->fp;
    if (lba >= f_size(fp) / SIMH_BLOCK_SIZE)
        return NULL;
    /* Only HDSK can use this image. Recover a failed cursor before checking
     * whether a sequential transfer already points at the requested block. */
    if (f_error(fp) && (f_error(fp) != FR_DISK_ERR || rewind_after_error(fp) != FR_OK))
        return NULL;
    FSIZE_t offset = (FSIZE_t)lba * SIMH_BLOCK_SIZE;
    if (f_tell(fp) != offset) {
#if FEAT_BENCHMARK
        bench_disk_op_t direction = offset < f_tell(fp) ? BENCH_BACK : BENCH_FORWARD;
        bench_position_t start = bench_position();
#endif
        if (f_lseek(fp, offset) != FR_OK)
            return NULL;
#if FEAT_BENCHMARK
        bench_disk(direction, start);
#endif
    }

    return fp;
}

bool sector_read_block(uint8_t unit, uint32_t lba, uint8_t* buf)
{
    FIL* fp = seek_block(unit, lba, false);
    UINT br;
    return fp && f_read(fp, buf, SIMH_BLOCK_SIZE, &br) == FR_OK && br == SIMH_BLOCK_SIZE;
}

bool sector_write_block(uint8_t unit, uint32_t lba, const uint8_t* buf)
{
    FIL* fp = seek_block(unit, lba, true);
    UINT bw;
    if (!fp || ffw_write_exact(fp, buf, SIMH_BLOCK_SIZE, &bw) != FR_OK)
        return false;
#if FEAT_BENCHMARK
    bench_position_t start = bench_position();
#endif
    if (disk_sync(fp->obj.fs->pdrv) != RES_OK)
        return false;
#if FEAT_BENCHMARK
    bench_disk(BENCH_SYNC, start);
#endif
    return true;
}
#endif
#endif
