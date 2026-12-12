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
#include "harvard.h"

#include "diskimg.h"

#if FEAT_DISK_IMAGES
/** @brief Convert zero-based track and sector coordinates to the byte offset. */
#define RAW137_OFFSET(track, sector) \
    (((FSIZE_t)(track) * DISKIMG_RAW137_SPT + (sector)) * DISKIMG_RAW137_SIZE)
/** @brief Bytes in a complete 137-byte-sector track. */
#define RAW137_TRACK_BYTES ((uint32_t)DISKIMG_RAW137_SPT * DISKIMG_RAW137_SIZE)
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
#if FEAT_SIMH_FLOPPY
/** @brief Controller callback to invoke before conflicting access to the shared file. */
static diskimg_flush_hook_t flush_hook;

void diskimg_set_flush_hook(diskimg_flush_hook_t hook)
{
    flush_hook = hook;
}
#endif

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

    /* Mutable metadata for this unit and its owned file. */
    diskimg_slot_t* slot = &slots[unit];
    if (!slot->mounted)
        return FR_OK;

#if FEAT_SIMH_FLOPPY
    if (flush_hook) {
        /* Flush result determines whether the shared file can be closed. */
        FRESULT fr = flush_hook(unit, false);
        if (fr != FR_OK)
            return fr;
    }
#endif

    /* Close result determines whether the slot can be cleared. */
    FRESULT fr = ffw_close(&slot->fp);
    if (fr != FR_OK)
        return fr;

#if FEAT_SIMH_FLOPPY
    if (flush_hook)
        flush_hook(unit, true);
#endif
    memset(slot, 0, sizeof *slot);
    return FR_OK;
}

#if FEAT_ROMWBW
/** @brief Recognize a 512-byte floppy image by its exact length.
 * @param fsize Image length in bytes.
 * @param[out] slot Mounted slot whose geometry is filled on a match.
 * @return One for a match, otherwise zero.
 */
static uint8_t detect_floppy(FSIZE_t fsize, diskimg_slot_t* slot)
{
    /* i selects a known geometry. expected is the exact image length for that entry. */
    for (uint8_t i = 0; i < sizeof floppy_geoms / sizeof floppy_geoms[0]; i++) {
        uint32_t expected = pgm_read_dword(&floppy_geoms[i].bytes);
        if (fsize == expected) {
            slot->format = DISKIMG_FMT_RAW512_FD;
            slot->media_id = pgm_read_byte(&floppy_geoms[i].media_id);
            slot->dev_attr = 0x80;
            slot->spt = pgm_read_byte(&floppy_geoms[i].spt);
            slot->blocks = expected / DISKIMG_BLOCK_SIZE;
            return 1;
        }
    }
    return 0;
}
#endif

uint8_t diskimg_mount(uint8_t unit, const char* filename, uint8_t flags)
{
    bool automatic = FEAT_ROMWBW && (flags & DISKIMG_MNT_AUTO);
    if (unit >= DISKIMG_NUM_DRIVES) {
        if (!automatic)
            printf_P(PSTR("error: valid drive numbers are 0-%d\n"), DISKIMG_NUM_DRIVES - 1);
        return 0;
    }
    if (diskimg_unmount(unit) != FR_OK)
        return 0;

    /* Mutable metadata for this unit and its owned file. */
    diskimg_slot_t* slot = &slots[unit];
    memset(slot, 0, sizeof *slot);

    /* Open result and whether the selected open mode is read-only. */
    FRESULT fr;
    uint8_t readonly = 0;
    if (FEAT_SIMH_FLOPPY && (flags & DISKIMG_MNT_CREATE)) {
        fr = ffw_open(&slot->fp, NULL, filename, FA_READ | FA_WRITE | FA_OPEN_ALWAYS);
    } else {
        fr = f_open(&slot->fp, filename, FA_READ | FA_WRITE | FA_OPEN_EXISTING);
        if (fr == FR_DENIED) {
            fr = f_open(&slot->fp, filename, FA_READ | FA_OPEN_EXISTING);
            if (fr == FR_OK)
                readonly = 1;
        }
        if (fr != FR_OK && !automatic)
            printf_P(PSTR("error opening '%s': %S\n"), filename, ffw_error(fr));
    }
    if (fr != FR_OK)
        return 0;

    /* Compare the open file, including directory identity for empty images,
     * before publishing this slot. Two handles can allocate separate chains. */
    if (diskimg_has_file(&slot->fp)) {
        f_close(&slot->fp);
        if (!automatic)
            printf_P(PSTR("error: image already mounted\n"));
        return 0;
    }

    slot->mounted = 1;
    slot->readonly = readonly;
#if FEAT_ROMWBW
    slot->automatic = automatic;
#endif

    /* buf holds the signature probe. br is the actual count and read_fr is the read status. */
    UINT br = 0;
    uint8_t buf[3] = { 0 };
    FRESULT read_fr = automatic
        ? f_read(&slot->fp, buf, sizeof buf, &br)
        : ffw_read(&slot->fp, buf, sizeof buf, &br);

    /* Full file length and a flag for three leading E5h signature bytes. */
    FSIZE_t fsize = f_size(&slot->fp);
    uint8_t is_simh_hdr = (read_fr == FR_OK && br == sizeof buf &&
                           buf[0] == 0xE5 && buf[1] == 0xE5 && buf[2] == 0xE5);

#if FEAT_ROMWBW
    if (detect_floppy(fsize, slot))
        return 1;
#endif

    /* At a length shared by both layouts, an Altair-only build accepts whole
     * legacy tracks. Block discovery requires a readable signature probe. */
    bool exclude_block = !FEAT_ROMWBW || is_simh_hdr ||
                         ((automatic || !FEAT_SIMH_FLOPPY) && (read_fr != FR_OK || br != sizeof buf));
    if (fsize >= DISKIMG_BLOCK_SIZE && (fsize % DISKIMG_BLOCK_SIZE) == 0 &&
        !((fsize % RAW137_TRACK_BYTES) == 0 && exclude_block)) {
#if FEAT_ROMWBW
        /* 512-byte block count, capped at the supported file-offset ceiling. */
        uint32_t blocks = (uint32_t)(fsize / DISKIMG_BLOCK_SIZE);
        if (blocks > DISKIMG_MAX_BLOCKS)
            blocks = DISKIMG_MAX_BLOCKS;
        slot->format = DISKIMG_FMT_RAW512_HD;
        slot->media_id = DISKIMG_MID_HD;
        slot->dev_attr = (blocks > 16640UL) ? 0x20 : 0x00;
        slot->spt = 16;
        slot->blocks = blocks;
        return 1;
#else
        printf_P(PSTR("512-byte block images disabled: %s\n"), filename);
        diskimg_unmount(unit);
        return 0;
#endif
    }

#if FEAT_SIMH_FLOPPY
    if (!automatic) {
        slot->format = read_fr != FR_OK ? DISKIMG_FMT_UNKNOWN
                     : is_simh_hdr      ? DISKIMG_FMT_SIMH
                                        : DISKIMG_FMT_ALTAIR;
        return 1;
    }
#endif
    if (!automatic)
        printf_P(PSTR("unsupported block image: %s\n"), filename);
    diskimg_unmount(unit);
    return 0;
}

#if FEAT_ROMWBW
__attribute__((noinline)) uint8_t diskimg_init(void)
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
        if (slot->mounted &&
            (slot->format == DISKIMG_FMT_RAW512_HD || slot->format == DISKIMG_FMT_RAW512_FD))
            mask |= (uint8_t)(1u << unit);
    }
    return mask;
}
#endif

#if FEAT_SIMH_FLOPPY
/** @brief Seek to a raw sector, rewinding first after a previous disk I/O error.
 * @param fp Open image handle.
 * @param offset Byte offset of the sector.
 * @return FR_OK at the requested position or a FatFs error.
 */
static FRESULT raw137_seek(FIL* fp, FSIZE_t offset)
{
    if (f_error(fp) == FR_DISK_ERR) {
        // FatFs can leave the cursor between clusters after an I/O error.
        // Rewind to retry from the first cluster of the same mounted image.
        fp->err = FR_OK;
        /* Rewind result during recovery from a disk error. */
        FRESULT fr = ffw_seek(fp, 0);
        if (fr != FR_OK) {
            fp->err = FR_DISK_ERR;
            return fr;
        }
    }

    /* Requested byte offset and resulting seek status. */
    FRESULT fr = ffw_seek(fp, offset);
    if (fr == FR_OK && f_tell(fp) != offset) {
        printf_P(PSTR("disk image seek did not reach requested sector\n"));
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

FRESULT diskimg_write_raw137(uint8_t unit, uint8_t track, uint8_t sector, const uint8_t* buf, UINT* bw)
{
    if (!diskimg_is_mounted(unit))
        return FR_NOT_READY;
    FIL* fp = &slots[unit].fp;
    FRESULT fr = raw137_seek(fp, RAW137_OFFSET(track, sector));
    return fr == FR_OK ? ffw_write(fp, buf, DISKIMG_RAW137_SIZE, bw) : fr;
}

#endif

#if FEAT_ROMWBW
/** @brief Validate the block, flush the floppy cache, and seek the image.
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
    /* Mutable metadata for this unit and its owned file. */
    diskimg_slot_t* slot = &slots[unit];
    if (!slot->mounted ||
        (slot->format != DISKIMG_FMT_RAW512_HD && slot->format != DISKIMG_FMT_RAW512_FD))
        return DISKIMG_ERR_NOMEDIA;
    if (writing && slot->readonly)
        return DISKIMG_ERR_RO;

    lba &= 0x7FFFFFFFUL;
    if (lba >= slot->blocks || lba >= DISKIMG_MAX_BLOCKS)
        return DISKIMG_ERR_RANGE;

#if FEAT_SIMH_FLOPPY
    if (flush_hook && flush_hook(unit, false) != FR_OK)
        return DISKIMG_ERR_IO;
#endif
    if (f_lseek(&slot->fp, (FSIZE_t)lba * DISKIMG_BLOCK_SIZE) != FR_OK)
        return DISKIMG_ERR_IO;

    *out_slot = slot;
    return DISKIMG_OK;
}

uint8_t diskimg_read_block(uint8_t unit, uint32_t lba, uint8_t* buf)
{
    /* Resolved slot and preparation status from the shared block seek. */
    diskimg_slot_t* slot;
    uint8_t st = prepare_block_io(unit, lba, 0, &slot);
    if (st != DISKIMG_OK)
        return st;

    /* Actual bytes read. A full block is required for success. */
    UINT br = 0;
    return (f_read(&slot->fp, buf, DISKIMG_BLOCK_SIZE, &br) == FR_OK && br == DISKIMG_BLOCK_SIZE)
        ? DISKIMG_OK : DISKIMG_ERR_IO;
}

uint8_t diskimg_write_block(uint8_t unit, uint32_t lba, const uint8_t* buf)
{
    /* Resolved slot and preparation status from the shared block seek. */
    diskimg_slot_t* slot;
    uint8_t st = prepare_block_io(unit, lba, 1, &slot);
    if (st != DISKIMG_OK)
        return st;

    /* Actual bytes written, checked before syncing the image. */
    UINT bw = 0;
    return (ffw_write_exact(&slot->fp, buf, DISKIMG_BLOCK_SIZE, &bw) == FR_OK &&
            f_sync(&slot->fp) == FR_OK)
        ? DISKIMG_OK : DISKIMG_ERR_IO;
}
#endif
#else
bool diskimg_has_file(const FIL* file)
{
    (void)file;
    return false;
}
#endif /* FEAT_DISK_IMAGES */
