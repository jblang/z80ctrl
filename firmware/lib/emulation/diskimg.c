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
 * @file diskimg.c Shared disk image table and block/sector access
 */

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "ffwrap.h"
#include "harvard.h"

#include "diskimg.h"

#define RAW137_OFFSET(track, sector) \
    (((FSIZE_t)(track) * DISKIMG_RAW137_SPT + (sector)) * DISKIMG_RAW137_SIZE)
#define RAW137_TRACK_BYTES ((uint32_t)DISKIMG_RAW137_SPT * DISKIMG_RAW137_SIZE)

typedef struct {
    uint32_t bytes;
    uint8_t media_id;
    uint8_t spt;
} floppy_geom_t;

static const floppy_geom_t floppy_geoms[] PROGMEM = {
    { 368640UL,  DISKIMG_MID_FD360, 9 },
    { 737280UL,  DISKIMG_MID_FD720, 9 },
    { 1182720UL, DISKIMG_MID_FD111, 15 },
    { 1228800UL, DISKIMG_MID_FD120, 15 },
    { 1474560UL, DISKIMG_MID_FD144, 18 },
};

static diskimg_slot_t slots[DISKIMG_NUM_DRIVES];
static diskimg_flush_hook_t flush_hook;

void diskimg_set_flush_hook(diskimg_flush_hook_t hook)
{
    flush_hook = hook;
}

const diskimg_slot_t* diskimg_get(uint8_t unit)
{
    if (unit >= DISKIMG_NUM_DRIVES)
        return NULL;
    return &slots[unit];
}

uint8_t diskimg_is_mounted(uint8_t unit)
{
    return unit < DISKIMG_NUM_DRIVES && slots[unit].mounted;
}

bool diskimg_is_cluster_mounted(DWORD sclust)
{
    if (sclust == 0)
        return false;
    for (uint8_t u = 0; u < DISKIMG_NUM_DRIVES; u++) {
        if (slots[u].mounted && slots[u].fp.obj.sclust == sclust)
            return true;
    }
    return false;
}

FRESULT diskimg_unmount(uint8_t unit)
{
    if (unit >= DISKIMG_NUM_DRIVES)
        return FR_INVALID_PARAMETER;

    diskimg_slot_t* slot = &slots[unit];
    if (!slot->mounted)
        return FR_OK;

    if (flush_hook) {
        FRESULT fr = flush_hook(unit);
        if (fr != FR_OK)
            return fr;
    }

    FRESULT fr = ffw_close(&slot->fp);
    if (fr != FR_OK)
        return fr;

    memset(slot, 0, sizeof *slot);
    return FR_OK;
}

void diskimg_unmount_cfg(void)
{
    for (uint8_t u = 0; u < DISKIMG_NUM_DRIVES; u++) {
        if (slots[u].mounted && slots[u].from_cfg)
            diskimg_unmount(u);
    }
}

static uint8_t detect_floppy(FSIZE_t fsize, diskimg_slot_t* slot)
{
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

uint8_t diskimg_mount(uint8_t unit, const char* filename, uint8_t flags)
{
    if (unit >= DISKIMG_NUM_DRIVES) {
        if (!(flags & DISKIMG_MNT_QUIET))
            printf_P(PSTR("error: valid drive numbers are 0-%d\n"), DISKIMG_NUM_DRIVES - 1);
        return 0;
    }
    if (diskimg_unmount(unit) != FR_OK)
        return 0;

    diskimg_slot_t* slot = &slots[unit];
    memset(slot, 0, sizeof *slot);

    FRESULT fr;
    uint8_t readonly = 0;
    if (flags & DISKIMG_MNT_CREATE) {
        fr = ffw_open(&slot->fp, NULL, filename, FA_READ | FA_WRITE | FA_OPEN_ALWAYS);
    } else if (flags & DISKIMG_MNT_READONLY) {
        readonly = 1;
        fr = (flags & DISKIMG_MNT_QUIET)
            ? f_open(&slot->fp, filename, FA_READ | FA_OPEN_EXISTING)
            : ffw_open(&slot->fp, NULL, filename, FA_READ | FA_OPEN_EXISTING);
    } else {
        fr = f_open(&slot->fp, filename, FA_READ | FA_WRITE | FA_OPEN_EXISTING);
        if (fr == FR_DENIED) {
            fr = f_open(&slot->fp, filename, FA_READ | FA_OPEN_EXISTING);
            if (fr == FR_OK)
                readonly = 1;
        }
        if (fr != FR_OK && !(flags & DISKIMG_MNT_QUIET))
            printf_P(PSTR("error opening '%s': %S\n"), filename, ffw_error(fr));
    }
    if (fr != FR_OK)
        return 0;

    slot->mounted = 1;
    slot->readonly = readonly;
    slot->from_cfg = (flags & DISKIMG_MNT_FROM_CFG) ? 1 : 0;

    UINT br = 0;
    uint8_t buf[3] = { 0 };
    FRESULT read_fr = (flags & DISKIMG_MNT_QUIET)
        ? f_read(&slot->fp, buf, sizeof buf, &br)
        : ffw_read(&slot->fp, buf, sizeof buf, &br);

    FSIZE_t fsize = f_size(&slot->fp);
    uint8_t is_simh_hdr = (read_fr == FR_OK && br == sizeof buf &&
                           buf[0] == 0xE5 && buf[1] == 0xE5 && buf[2] == 0xE5);

    if (detect_floppy(fsize, slot))
        return 1;

    if (fsize >= DISKIMG_BLOCK_SIZE && (fsize % DISKIMG_BLOCK_SIZE) == 0 &&
        !((fsize % RAW137_TRACK_BYTES) == 0 && is_simh_hdr)) {
        uint32_t blocks = (uint32_t)(fsize / DISKIMG_BLOCK_SIZE);
        if (blocks > DISKIMG_MAX_BLOCKS)
            blocks = DISKIMG_MAX_BLOCKS;
        slot->format = DISKIMG_FMT_RAW512_HD;
        slot->media_id = DISKIMG_MID_HD;
        slot->dev_attr = (blocks > 16640UL) ? 0x20 : 0x00;
        slot->spt = 16;
        slot->blocks = blocks;
        return 1;
    }

    if (read_fr != FR_OK) {
        slot->format = DISKIMG_FMT_UNKNOWN;
        slot->bootstart = 0;
        slot->bootend = 0;
    } else if (is_simh_hdr) {
        slot->format = DISKIMG_FMT_SIMH;
        slot->bootstart = 8;
        slot->bootend = 0x5c00;
    } else {
        slot->format = DISKIMG_FMT_ALTAIR;
        slot->bootstart = 0;
        slot->bootend = buf[1] | ((uint16_t)buf[2] << 8);
    }
    return 1;
}

static FRESULT seek_image(FIL* fp, FSIZE_t offset)
{
    if (f_error(fp) == FR_DISK_ERR) {
        // FatFs can leave the cursor between clusters after an I/O error.
        // Rewind to retry from the first cluster of the same mounted image.
        fp->err = FR_OK;
        FRESULT fr = ffw_seek(fp, 0);
        if (fr != FR_OK) {
            fp->err = FR_DISK_ERR;
            return fr;
        }
    }

    FRESULT fr = ffw_seek(fp, offset);
    if (fr == FR_OK && f_tell(fp) != offset) {
        printf_P(PSTR("disk image seek did not reach requested sector\n"));
        return FR_DENIED;
    }
    return fr;
}

FRESULT diskimg_read_raw137(uint8_t unit, uint8_t track, uint8_t sector, uint8_t* buf, UINT* br)
{
    if (unit >= DISKIMG_NUM_DRIVES || !slots[unit].mounted)
        return FR_NOT_READY;
    FRESULT fr = seek_image(&slots[unit].fp, RAW137_OFFSET(track, sector));
    if (fr != FR_OK)
        return fr;
    return ffw_read(&slots[unit].fp, buf, DISKIMG_RAW137_SIZE, br);
}

FRESULT diskimg_write_raw137(uint8_t unit, uint8_t track, uint8_t sector, const uint8_t* buf, UINT* bw)
{
    if (unit >= DISKIMG_NUM_DRIVES || !slots[unit].mounted)
        return FR_NOT_READY;
    FRESULT fr = seek_image(&slots[unit].fp, RAW137_OFFSET(track, sector));
    if (fr != FR_OK)
        return fr;
    return ffw_write(&slots[unit].fp, buf, DISKIMG_RAW137_SIZE, bw);
}

static uint8_t prepare_block_io(uint8_t unit, uint32_t lba, uint8_t writing, diskimg_slot_t** out_slot)
{
    if (unit >= DISKIMG_NUM_DRIVES)
        return DISKIMG_ERR_NOMEDIA;
    diskimg_slot_t* slot = &slots[unit];
    if (!slot->mounted ||
        (slot->format != DISKIMG_FMT_RAW512_HD && slot->format != DISKIMG_FMT_RAW512_FD))
        return DISKIMG_ERR_NOMEDIA;
    if (writing && slot->readonly)
        return DISKIMG_ERR_RO;

    lba &= 0x7FFFFFFFUL;
    if (lba >= slot->blocks || lba >= DISKIMG_MAX_BLOCKS)
        return DISKIMG_ERR_RANGE;

    if (flush_hook && flush_hook(unit) != FR_OK)
        return DISKIMG_ERR_IO;
    if (f_lseek(&slot->fp, (FSIZE_t)lba * DISKIMG_BLOCK_SIZE) != FR_OK)
        return DISKIMG_ERR_IO;

    *out_slot = slot;
    return DISKIMG_OK;
}

uint8_t diskimg_read_block(uint8_t unit, uint32_t lba, uint8_t* buf)
{
    diskimg_slot_t* slot;
    uint8_t st = prepare_block_io(unit, lba, 0, &slot);
    if (st != DISKIMG_OK)
        return st;

    UINT br = 0;
    if (f_read(&slot->fp, buf, DISKIMG_BLOCK_SIZE, &br) != FR_OK || br != DISKIMG_BLOCK_SIZE)
        return DISKIMG_ERR_IO;
    return DISKIMG_OK;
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
    if (f_sync(&slot->fp) != FR_OK)
        return DISKIMG_ERR_IO;
    return DISKIMG_OK;
}
