/*
   z80ctrl (https://github.com/jblang/z80ctrl)
   Copyright (c) 2018-2023, J.B. Langston
   Copyright (c) 2002-2014, Peter Schorn
   Copyright (c) 1997-2010, Charles E. Owen

   Permission is hereby granted, free of charge, to any person obtaining a
   copy of this software and associated documentation files (the "Software"),
   to deal in the Software without restriction, including without limitation
   the rights to use, copy, modify, merge, publish, distribute, sublicense,
   and/or sell copies of the Software, and to permit persons to whom the
   Software is furnished to do so, subject to the following conditions:

   The above copyright notice and this permission notice shall be included in
   all copies or substantial portions of the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
   ROBERT M SUPNIK BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
   IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
   CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

   Except as contained in this notice, the names of the authors shall not be
   used in advertising or otherwise to promote the sale, use or other dealings
   in this Software without prior written authorization from the authors.
*/

/**
 *  @file disk.c MITS Altair 88-DISK Simulator
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ff.h"

#include "memory.h"

#include "ffwrap.h"
#include "harvard.h"

#include "disk.h"
#include "diskimg.h"
#include "simhboot.h"

typedef struct _drive {
    uint8_t status;
    uint8_t track;
    uint8_t sector;
} drive;

#define NUMTRACKS DISKIMG_RAW137_TRACKS // Altair disk has 77 but SIMH allows disk images with more
#define NUMSECTORS DISKIMG_RAW137_SPT
#define SECTORSIZE DISKIMG_RAW137_SIZE
#define TRACKSIZE NUMSECTORS* SECTORSIZE
#define DPBSIZE 17
#define SKEWSIZE 32

// Drive deselect bit
#define DESELECT 7

// Disk status bitmasks
#define S_READRDY_BM (1 << 7)
#define S_TRACK0_BM (1 << 6)
#define S_INTENABLE_BM (1 << 5)
#define S_MOUNTED_BM (1 << 4)
#define S_ENABLED_BM (1 << 3)
#define S_HEADLOAD_BM (1 << 2)
#define S_HEADMOVE_BM (1 << 1)
#define S_WRITERDY_BM (1 << 0)

// Disk command bitmasks
#define C_WRITE_BM (1 << 7)
#define C_UNLOAD_BM (1 << 3)
#define C_LOAD_BM (1 << 2)
#define C_STEPOUT_BM (1 << 1)
#define C_STEPIN_BM (1 << 0)

// Number of emulated disk drives
#define NUMDRIVES DISKIMG_NUM_DRIVES

static drive drives[NUMDRIVES];
static drive* selected;

typedef struct {
    drive* owner;
    uint8_t track;
    uint8_t sector;
    uint8_t length;
    uint8_t next_read;
    uint8_t dirty;
} sector_cache;

static sector_cache cache;
static uint8_t sectorbuf[SECTORSIZE];

static uint8_t cache_matches(const drive* disk)
{
    return cache.owner == disk && cache.track == disk->track && cache.sector == disk->sector;
}

static void discard_sector(drive* disk)
{
    // The cached owner has been flushed before invalidating its position.
    disk->status &= ~S_WRITERDY_BM;
    if (cache.owner == disk)
        cache.owner = NULL;
}

static void invalidate_sector(drive* disk)
{
    disk->sector = 0xff;
    discard_sector(disk);
}

static drive* require_selected(PGM_P op)
{
    if (!selected)
        printf_P(PSTR("drive %S error: no drive selected\n"), op);
    return selected;
}

static drive* require_drive(uint8_t drv)
{
    if (drv >= NUMDRIVES) {
        printf_P(PSTR("error: valid drive numbers are 0-%d\n"), NUMDRIVES - 1);
        return NULL;
    }
    return &drives[drv];
}

static uint8_t drive_index(const drive* disk)
{
    return (uint8_t)(disk - drives);
}

static uint8_t is_mounted(const drive* disk)
{
    return diskimg_is_mounted(drive_index(disk));
}

static FRESULT write_sector(void)
{
    if (!cache.dirty)
        return FR_OK;

    drive* disk = cache.owner;
    UINT written;
    memset(sectorbuf + cache.length, 0, sizeof sectorbuf - cache.length);
    FRESULT fr = diskimg_write_raw137(drive_index(disk), cache.track, cache.sector, sectorbuf, &written);
    if (fr != FR_OK)
        return fr;

    cache.dirty = 0;
    discard_sector(disk);
    return FR_OK;
}

static FRESULT disk_flush_unit(uint8_t unit)
{
    if (unit >= NUMDRIVES)
        return FR_OK;
    drive* disk = &drives[unit];
    if (cache.owner == disk) {
        if (cache.dirty)
            return write_sector();
        discard_sector(disk);
    }
    return FR_OK;
}

/**
 * Unmount a disk image
 */
void drive_unmount(uint8_t drv)
{
    drive* disk = require_drive(drv);
    if (!disk)
        return;
    diskimg_set_flush_hook(disk_flush_unit);
    if (diskimg_unmount(drv) == FR_OK)
        invalidate_sector(disk);
}

/**
 * Mount a disk image
 */
uint8_t drive_mount(uint8_t drv, char* filename)
{
    drive* disk = require_drive(drv);
    if (!disk)
        return 0;
    diskimg_set_flush_hook(disk_flush_unit);
    if (!diskimg_mount(drv, filename, DISKIMG_MNT_CREATE))
        return 0;
    invalidate_sector(disk);
    return 1;
}

static uint8_t has_sector(const drive* disk)
{
    return is_mounted(disk) && disk->sector < NUMSECTORS;
}

/**
 * Select the active drive
 */
void drive_select(uint8_t newdrv)
{
    diskimg_set_flush_hook(disk_flush_unit);
    if (write_sector() != FR_OK)
        return;
    if (selected) {
        invalidate_sector(selected);
        selected->status = 0;
    }
    if (newdrv >= NUMDRIVES) {
        selected = NULL;
    } else {
        selected = &drives[newdrv];
        if (is_mounted(selected)) {
            selected->status = S_HEADMOVE_BM | S_ENABLED_BM;
            if (selected->track == 0)
                selected->status |= S_TRACK0_BM;
        } else {
            selected->status = 0;
        }
        selected->sector = 0xff;
    }
}

/**
 * Get the current drive's status
 */
uint8_t drive_status(void)
{
    drive* disk = require_selected(PSTR("status"));
    if (!disk)
        return 0xFF;
    uint8_t status = disk->status & ~S_MOUNTED_BM;
    if (is_mounted(disk))
        status |= S_MOUNTED_BM;
    return ~status;
}

/**
 * Update the current drive's control register
 */
void drive_control(uint8_t cmd)
{
    drive* disk = require_selected(PSTR("control"));
    if (!disk || write_sector() != FR_OK)
        return;

    if (cmd & C_STEPIN_BM) {
        if (disk->track < NUMTRACKS - 1)
            disk->track++;
        disk->status &= ~S_TRACK0_BM;
        invalidate_sector(disk);
    }

    if (cmd & C_STEPOUT_BM) {
        if (disk->track > 0)
            disk->track--;
        if (disk->track == 0)
            disk->status |= S_TRACK0_BM;
        invalidate_sector(disk);
    }

    if (cmd & C_LOAD_BM)
        disk->status |= S_HEADLOAD_BM | S_READRDY_BM;

    if (cmd & C_UNLOAD_BM) {
        disk->status &= ~(S_HEADLOAD_BM | S_READRDY_BM);
        invalidate_sector(disk);
    }

    if ((cmd & C_WRITE_BM) && has_sector(disk)) {
        cache = (sector_cache){ .owner = disk, .track = disk->track, .sector = disk->sector };
        disk->status |= S_WRITERDY_BM;
    }
}

/**
 * Get the current drive's active sector
 */
uint8_t drive_sector(void)
{
    drive* disk = require_selected(PSTR("sector"));
    if (!disk)
        return 0;
    if (write_sector() != FR_OK)
        return 0xff;
    if (is_mounted(disk) && (disk->status & S_HEADLOAD_BM)) {
        discard_sector(disk);
        disk->sector = disk->sector >= NUMSECTORS - 1 ? 0 : disk->sector + 1;
        return disk->sector << 1;
    }
    return 0;
}

/**
 * Write a byte to the current drive
 */
void drive_write(uint8_t data)
{
    drive* disk = require_selected(PSTR("write"));
    if (!disk || !(disk->status & S_WRITERDY_BM) || !cache_matches(disk))
        return;

    if (cache.length < sizeof sectorbuf) {
        sectorbuf[cache.length++] = data;
        cache.dirty = 1;
    } else {
        // The guest sends one extra byte to finish the sector write.
        write_sector();
    }
}

/**
 * Read a byte from the current drive
 */
uint8_t drive_read(void)
{
    drive* disk = require_selected(PSTR("read"));
    if (!disk)
        return 0;

    if (!has_sector(disk) || (cache.dirty && write_sector() != FR_OK))
        return 0xff;

    if ((disk->status & S_WRITERDY_BM) || !cache_matches(disk) ||
        cache.next_read >= sizeof sectorbuf) {
        discard_sector(disk);
        UINT br;
        if (diskimg_read_raw137(drive_index(disk), disk->track, disk->sector, sectorbuf, &br) != FR_OK)
            return 0xff;
        cache = (sector_cache){
            .owner = disk, .track = disk->track, .sector = disk->sector, .length = br
        };
    }
    uint8_t i = cache.next_read++;
    return i < cache.length ? sectorbuf[i] : 0;
}

/**
 * Load a CPM boot sector directly from disk image mounted on drive 0
 */
int drive_bootload()
{
    UINT read;
    uint8_t buf[SECTORSIZE + 1];
    const diskimg_slot_t* slot = diskimg_get(0);
    if (slot && slot->mounted) {
        if (cache.owner == &drives[0] && write_sector() != FR_OK)
            return 0;
        // SIMH BIOS expects the bootloader to be there even though we don't use it
        if (slot->format == DISKIMG_FMT_SIMH)
            mem_write_banked_P(0xff00, simhboot_bin, simhboot_bin_len);
        uint8_t track = 0;
        uint8_t sector = (uint8_t)slot->bootstart;
        for (uint16_t addr = 0; addr < 0x5c00; addr += 0x80) {
            if (diskimg_read_raw137(0, track, sector, buf, &read) != FR_OK)
                return 0;
            mem_write_banked(addr, buf + 3, 0x80);
            sector += 2;
            if (sector == NUMSECTORS)
                sector = 1;
            else if (sector > NUMSECTORS) {
                sector = 0;
                track++;
            }
        }
    } else {
        printf_P(PSTR("boot error: drive 0 not mounted\n"));
        return 0;
    }
    return 1;
}
