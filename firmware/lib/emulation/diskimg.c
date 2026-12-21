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
 * @brief Shared disk image table, numbered image discovery, and block/sector access.
 */

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "ffwrap.h"
#include "diskio.h"
#include "compiler.h"
#include "harvard.h"

#include "diskimg.h"
#include "simh_hdsk.h"
#if FEAT_BENCHMARK
#include "../../include/benchmark.h"
#endif
#include "fat.h"
#if FEAT_SIMH_FLOPPY
#include "floppy.h"
#endif

#if FEAT_DISK_IMAGES
/** @brief Convert zero-based track and sector coordinates to the byte offset. */
#define RAW137_OFFSET(track, sector) \
    ((FSIZE_t)((track) * DISKIMG_RAW137_SPT + (sector)) * DISKIMG_RAW137_SIZE)
#if FEAT_ROMWBW
/** @brief Recognized 512-byte floppy geometry for a particular image length. */
typedef struct {
    uint32_t bytes;   /**< Exact image length in bytes. */
    uint8_t media_id; /**< RomWBW media identifier for this geometry. */
    uint8_t spt;      /**< 512-byte sectors per track. */
} floppy_geom_t;

/** @brief Flash lookup table of recognized floppy image sizes. */
static const floppy_geom_t floppy_geoms[] PROGMEM = {
    { 368640UL,  DISKIMG_MID_FD360, 9 },
    { 737280UL,  DISKIMG_MID_FD720, 9 },
    { 1182720UL, DISKIMG_MID_FD111, 15 },
    { 1228800UL, DISKIMG_MID_FD120, 15 },
    { 1474560UL, DISKIMG_MID_FD144, 18 },
};
#endif

/** @brief Image slots and their FatFs objects, one per emulated unit. */
static diskimg_slot_t slots[DISKIMG_NUM_DRIVES];

const diskimg_slot_t* diskimg_get(uint8_t unit)
{
    return unit < DISKIMG_NUM_DRIVES ? &slots[unit] : NULL;
}

uint8_t diskimg_is_mounted(uint8_t unit)
{
    return unit < DISKIMG_NUM_DRIVES && slots[unit].mounted;
}

bool diskimg_has_file(const FIL* file)
{
    for (uint8_t i = 0; i < DISKIMG_NUM_DRIVES; ++i)
        if (slots[i].mounted && ffw_same_file(&slots[i].fp, file))
            return true;
    return false;
}

FRESULT diskimg_unmount(uint8_t unit)
{
    if (unit >= DISKIMG_NUM_DRIVES)
        return FR_INVALID_PARAMETER;

    diskimg_slot_t* slot = &slots[unit];
    if (!slot->mounted)
        return FR_OK;

    FRESULT fr;
#if FEAT_SIMH_FLOPPY
    fr = floppy_flush(unit);
    if (fr != FR_OK)
        return fr;
#endif
    fr = ffw_close(&slot->fp);
    if (fr != FR_OK)
        return fr;

#if FEAT_SIMH_FLOPPY
    floppy_closed(unit);
#endif
#if FEAT_SIMH_HDSK
    simh_hdsk_closed(unit);
#endif
    memset(slot, 0, sizeof *slot);
    return FR_OK;
}

void diskimg_sync_all(bool flush_floppy)
{
    for (uint8_t unit = 0; unit < DISKIMG_NUM_DRIVES; ++unit) {
        diskimg_slot_t* slot = &slots[unit];
        if (!slot->mounted || slot->readonly)
            continue;
        FRESULT fr = FR_OK;
#if FEAT_SIMH_FLOPPY
        if (flush_floppy)
            fr = floppy_flush(unit);
#else
        (void)flush_floppy;
#endif
        if (fr == FR_OK)
            fr = f_sync(&slot->fp);
        if (fr != FR_OK)
            printf_P(PSTR("error syncing drive %c: %S\n"), 'A' + unit, ffw_error(fr));
    }
}

#if FEAT_ROMWBW
/** @brief Recognize a 512-byte floppy image by its exact length.
 * @param fsize Image length in bytes.
 * @param[out] slot Mounted slot whose geometry is filled on a match.
 * @return One for a match, otherwise zero.
 */
static bool detect_floppy(FSIZE_t fsize, diskimg_slot_t* slot)
{
    for (uint8_t i = 0; i < sizeof floppy_geoms / sizeof floppy_geoms[0]; i++) {
        uint32_t expected = pgm_read_dword(&floppy_geoms[i].bytes);
        if (fsize == expected) {
            slot->format = DISKIMG_FMT_RAW512_FD;
            slot->media_id = pgm_read_byte(&floppy_geoms[i].media_id);
            slot->dev_attr = 0x80;
            slot->spt = pgm_read_byte(&floppy_geoms[i].spt);
            slot->blocks = expected / DISKIMG_BLOCK_SIZE;
            return true;
        }
    }
    return false;
}
#endif

/** @brief Obtain exclusive access and open an existing image, falling back to read-only.
 * @param slot Empty slot that will own the file.
 * @param filename FAT image path.
 * @param automatic Suppress diagnostics during numbered discovery.
 * @return True when the slot owns an open file.
 */
static bool open_image(diskimg_slot_t* slot, const char* filename, bool automatic)
{
    /* Close cached CP/M writers before opening so FatFs sees the committed
     * size and first cluster, including through aliases of an empty file. */
    FRESULT fr = fat_guard_mutation(filename, true);
    if (fr == FR_DENIED) {
        if (!automatic)
            puts_P(PSTR("error: image already mounted"));
        return false;
    }
    if (fr == FR_OK) {
        fr = f_open(&slot->fp, filename, FA_READ | FA_WRITE | FA_OPEN_EXISTING);
        if (fr == FR_DENIED || fr == FR_WRITE_PROTECTED) {
            fr = f_open(&slot->fp, filename, FA_READ | FA_OPEN_EXISTING);
            slot->readonly = fr == FR_OK;
        }
    }
    if (fr != FR_OK && !automatic)
        printf_P(PSTR("error opening '%s': %S\n"), filename, ffw_error(fr));
    return fr == FR_OK;
}

/** @brief Identify the layout and fill in block geometry when applicable.
 * @param slot Slot with an open file positioned at the beginning.
 * @return FR_OK for a recognized or unknown layout, or the signature read error.
 */
static NOINLINE FRESULT detect_format(diskimg_slot_t* slot)
{
    FSIZE_t size = f_size(&slot->fp);
    if (size == 0) {
        slot->format = DISKIMG_FMT_UNKNOWN;
        return FR_OK;
    }
#if FEAT_ROMWBW
    if (detect_floppy(size, slot))
        return FR_OK;
#endif

    /* Neither 77- nor 254-track 137-byte image length is a multiple of 512. */
    if (size == DISKIMG_RAW137_77_BYTES || size == DISKIMG_RAW137_254_BYTES) {
        uint8_t header[3];
        UINT read;
        FRESULT fr = f_read(&slot->fp, header, sizeof header, &read);
        if (fr != FR_OK)
            return fr;
        if (read != sizeof header)
            return FR_DISK_ERR;
        slot->format = (header[0] == 0xe5 && header[1] == 0xe5 && header[2] == 0xe5)
            ? DISKIMG_FMT_SIMH : DISKIMG_FMT_ALTAIR;
        return FR_OK;
    }

    if (size % DISKIMG_BLOCK_SIZE == 0 && (size / DISKIMG_BLOCK_SIZE) <= DISKIMG_MAX_BLOCKS) {
        slot->format = DISKIMG_FMT_RAW512_HD;
#if FEAT_ROMWBW
        slot->blocks = size / DISKIMG_BLOCK_SIZE;
        slot->media_id = DISKIMG_MID_HD;
        slot->dev_attr = slot->blocks > 16640UL ? 0x20 : 0;
        slot->spt = 16;
#endif
        return FR_OK;
    }

    slot->format = DISKIMG_FMT_UNKNOWN;
    return FR_OK;
}

uint8_t diskimg_mount(uint8_t unit, const char* filename, uint8_t flags)
{
    bool automatic = FEAT_ROMWBW && (flags & DISKIMG_MNT_AUTO);
    if (unit >= DISKIMG_NUM_DRIVES) {
        if (!automatic)
            printf_P(PSTR("error: valid drive numbers are 0-%d\n"), DISKIMG_NUM_DRIVES - 1);
        return 0;
    }
#if FEAT_SIMH_HDSK_ALTAIR
    bool simh = flags & DISKIMG_MNT_SIMH;
    if (simh && unit == 0) {
        puts_P(PSTR("HDSK sector size requires a drive B-H"));
        return 0;
    }
#endif
    if (diskimg_unmount(unit) != FR_OK)
        return 0;

    diskimg_slot_t* slot = &slots[unit];
    if (!open_image(slot, filename, automatic))
        return 0;
    slot->mounted = 1;
#if FEAT_ROMWBW
    slot->automatic = automatic;
#endif

    FRESULT fr = detect_format(slot);
#if FEAT_SIMH_HDSK_ALTAIR
    if (fr == FR_OK && simh) {
        if (slot->format != DISKIMG_FMT_RAW512_HD || f_size(&slot->fp) != DISKIMG_HDSK_BYTES) {
            puts_P(PSTR("SIMH hard disk requires an 8 MiB image"));
            diskimg_unmount(unit);
            return 0;
        }
        slot->hdsk_simh = true;
    }
#endif
    bool supported = diskimg_is_block(slot)
        ? (FEAT_ROMWBW
#if FEAT_SIMH_HDSK
           || (unit && !automatic && diskimg_is_hdsk(slot))
#endif
          )
        : (FEAT_SIMH_FLOPPY && !automatic &&
           (slot->format == DISKIMG_FMT_SIMH || slot->format == DISKIMG_FMT_ALTAIR));
#if FF_USE_FASTSEEK
    if (fr == FR_OK && supported) {
        /* Two extent pairs plus the size and terminator. FatFs replaces
         * the capacity with the used or required length on every build. */
        static DWORD maps[DISKIMG_NUM_DRIVES][6];
        maps[unit][0] = sizeof maps[unit] / sizeof maps[unit][0];
        slot->fp.cltbl = maps[unit];
        fr = f_lseek(&slot->fp, CREATE_LINKMAP);
        if (fr != FR_OK) {
            slot->fp.cltbl = NULL;
            if (fr == FR_NOT_ENOUGH_CORE)
                fr = FR_OK;
        }
    }
#endif
    if (fr != FR_OK) {
        if (!automatic)
            printf_P(PSTR("error reading file: %S\n"), ffw_error(fr));
    } else if (supported) {
        return 1;
    } else if (diskimg_is_block(slot)) {
        printf_P(PSTR("512-byte block images disabled: %s\n"), filename);
    } else if (!automatic) {
        printf_P(PSTR("unsupported disk image: %s\n"), filename);
    }
    diskimg_unmount(unit);
    return 0;
}

#if FEAT_ROMWBW
NOINLINE uint8_t diskimg_init(void)
{
    char path[sizeof "/ROMWBW/HD0.IMG"];
    strcpy_P(path, PSTR("/ROMWBW/HD0.IMG"));
    uint8_t mask = 0;
    for (uint8_t unit = 0; unit < DISKIMG_NUM_DRIVES; ++unit) {
        const diskimg_slot_t* slot = &slots[unit];
        if (!slot->mounted || slot->automatic) {
            path[sizeof "/ROMWBW/HD" - 1] = '0' + unit;
            diskimg_mount(unit, path, DISKIMG_MNT_AUTO);
        }
        if (diskimg_is_block(slot))
            mask |= (uint8_t)(1u << unit);
    }
    return mask;
}
#endif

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
/** @brief Seek to a raw sector, checking for a clipped seek on a full volume.
 * @param fp Open image handle.
 * @param offset Byte offset of the sector.
 * @return FR_OK at the requested position or a FatFs error.
 */
static FRESULT raw137_seek(FIL* fp, FSIZE_t offset)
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

FRESULT diskimg_read_raw137(uint8_t unit, uint8_t track, uint8_t sector, uint8_t* buf, UINT* br)
{
    *br = 0;
    if (!diskimg_is_mounted(unit))
        return FR_NOT_READY;
    FIL* fp = &slots[unit].fp;
    FSIZE_t offset = RAW137_OFFSET(track, sector);
    /* Seeking past EOF on a writable FatFs handle extends the image. */
    if (offset >= f_size(fp))
        return FR_OK;
    FRESULT fr = raw137_seek(fp, offset);
    return fr == FR_OK ? ffw_read(fp, buf, DISKIMG_RAW137_SIZE, br) : fr;
}

NOINLINE bool diskimg_can_write_raw137(const diskimg_slot_t* slot, uint8_t track, uint8_t sector)
{
    return !slot->readonly &&
        RAW137_OFFSET(track, sector) + DISKIMG_RAW137_SIZE <= f_size(&slot->fp);
}

FRESULT diskimg_write_raw137(uint8_t unit, uint8_t track, uint8_t sector, const uint8_t* buf, UINT* bw)
{
    if (!diskimg_is_mounted(unit))
        return FR_NOT_READY;
    if (!diskimg_can_write_raw137(&slots[unit], track, sector))
        return FR_DENIED;
    FIL* fp = &slots[unit].fp;
    FRESULT fr = raw137_seek(fp, RAW137_OFFSET(track, sector));
    return fr == FR_OK ? ffw_write(fp, buf, DISKIMG_RAW137_SIZE, bw) : fr;
}

#endif

#if FEAT_ROMWBW || FEAT_SIMH_HDSK
/** @brief Validate the block, flush the floppy cache, and seek the slot's image.
 * Kept NOINLINE with a slot pointer so AVR-GCC avoids recomputing slots + unit * sizeof(*slot).
 * @param slot Target image slot corresponding to unit.
 * @param unit Slot number passed to floppy_flush().
 * @param lba Block number. Bit 31 is ignored.
 * @param writing Nonzero for a write, which requires writable media.
 * @return DISKIMG_OK or the applicable DISKIMG_ERR_* code.
 */
static NOINLINE uint8_t prepare_block_slot(diskimg_slot_t* slot, uint8_t unit, uint32_t lba, uint8_t writing)
{
    if (!diskimg_is_block(slot))
        return DISKIMG_ERR_NOMEDIA;
    if (writing && slot->readonly)
        return DISKIMG_ERR_RO;

    lba &= 0x7FFFFFFFUL;
    if (lba >= DISKIMG_MAX_BLOCKS ||
#if FEAT_ROMWBW
        lba >= slot->blocks)
#else
        lba >= f_size(&slot->fp) / DISKIMG_BLOCK_SIZE)
#endif
        return DISKIMG_ERR_RANGE;

#if FEAT_SIMH_FLOPPY
    if (floppy_flush(unit) != FR_OK)
        return DISKIMG_ERR_IO;
#endif
    /* Only trust the cursor after flushing competing writes and recovering
     * from disk errors. Sequential transfers already point at the next block. */
    FIL* fp = &slot->fp;
    if (f_error(fp) && (f_error(fp) != FR_DISK_ERR || rewind_after_error(fp) != FR_OK))
        return DISKIMG_ERR_IO;
    FSIZE_t offset = (FSIZE_t)lba * DISKIMG_BLOCK_SIZE;
    if (f_tell(fp) != offset) {
#if FEAT_BENCHMARK
        bench_disk_op_t direction = offset < f_tell(fp) ? BENCH_BACK : BENCH_FORWARD;
        bench_position_t start = bench_position();
#endif
        if (f_lseek(fp, offset) != FR_OK)
            return DISKIMG_ERR_IO;
#if FEAT_BENCHMARK
        bench_disk(direction, start);
#endif
    }

    return DISKIMG_OK;
}

/** @brief Look up the slot for unit, validate the block, flush the floppy cache, and seek.
 * @param unit Slot number.
 * @param lba Block number. Bit 31 is ignored.
 * @param writing Nonzero for a write, which requires writable media.
 * @param[out] out_slot Slot with its file positioned at the block on success.
 * @return DISKIMG_OK or the applicable DISKIMG_ERR_* code.
 */
static uint8_t prepare_block_io(uint8_t unit, uint32_t lba, uint8_t writing, diskimg_slot_t** out_slot)
{
    if (unit >= DISKIMG_NUM_DRIVES)
        return DISKIMG_ERR_NOMEDIA;
    diskimg_slot_t* slot = &slots[unit];
    *out_slot = slot;
    return prepare_block_slot(slot, unit, lba, writing);
}

uint8_t diskimg_read_block(uint8_t unit, uint32_t lba, uint8_t* buf)
{
    diskimg_slot_t* slot;
    uint8_t st = prepare_block_io(unit, lba, 0, &slot);
    if (st != DISKIMG_OK)
        return st;

    UINT br = 0;
    return (f_read(&slot->fp, buf, DISKIMG_BLOCK_SIZE, &br) == FR_OK && br == DISKIMG_BLOCK_SIZE)
        ? DISKIMG_OK : DISKIMG_ERR_IO;
}

uint8_t diskimg_write_block(uint8_t unit, uint32_t lba, const uint8_t* buf)
{
    diskimg_slot_t* slot;
    uint8_t st = prepare_block_io(unit, lba, 1, &slot);
    if (st != DISKIMG_OK)
        return st;

    UINT bw = 0;
    if (ffw_write_exact(&slot->fp, buf, DISKIMG_BLOCK_SIZE, &bw) != FR_OK)
        return DISKIMG_ERR_IO;
#if FEAT_BENCHMARK
    bench_position_t start = bench_position();
#endif
    if (disk_sync(slot->fp.obj.fs->pdrv) != RES_OK)
        return DISKIMG_ERR_IO;
#if FEAT_BENCHMARK
    bench_disk(BENCH_SYNC, start);
#endif
    return DISKIMG_OK;
}
#endif
#else
void diskimg_sync_all(bool flush_floppy)
{
    (void)flush_floppy;
}

bool diskimg_has_file(const FIL* file)
{
    (void)file;
    return false;
}
#endif /* FEAT_DISK_IMAGES */
