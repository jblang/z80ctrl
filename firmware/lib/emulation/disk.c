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
#include "simhboot.h"

#define DISK_FORMAT_UNKNOWN 0
#define DISK_FORMAT_SIMH 1
#define DISK_FORMAT_ALTAIR 2

typedef struct _drive {
    FIL fp;
    uint8_t status;
    uint8_t track;
    uint8_t sector;
    uint8_t format;
    uint16_t bootstart;
    uint16_t bootend;
} drive;

#define NUMTRACKS 254ul // Altair disk has 77 but SIMH allows disk images with more
#define NUMSECTORS 32ul
#define SECTORSIZE 137ul
#define TRACKSIZE NUMSECTORS* SECTORSIZE
#define DPBSIZE 17
#define SKEWSIZE 32

#define OFFSET(track, sector) (((track) * NUMSECTORS * SECTORSIZE) + ((sector) * SECTORSIZE))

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
#define NUMDRIVES 8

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

static FRESULT seek_sector(drive* disk, uint8_t track, uint8_t sector)
{
    FIL* fp = &disk->fp;
    if (f_error(fp) == FR_DISK_ERR) {
        // FatFs latches I/O errors and may leave the file cursor between clusters.
        // Rewind so the retry walks from the first cluster of the same open image.
        fp->err = FR_OK;
        FRESULT fr = ffw_seek(fp, 0);
        if (fr != FR_OK) {
            fp->err = FR_DISK_ERR;
            return fr;
        }
    }

    FSIZE_t offset = OFFSET(track, sector);
    FRESULT fr = ffw_seek(fp, offset);
    if (fr == FR_OK && f_tell(fp) != offset) {
        printf_P(PSTR("disk image seek did not reach requested sector\n"));
        return FR_DENIED;
    }
    return fr;
}

static FRESULT write_sector(void)
{
    if (!cache.dirty)
        return FR_OK;

    drive* disk = cache.owner;
    FRESULT fr = seek_sector(disk, cache.track, cache.sector);
    if (fr != FR_OK)
        return fr;

    UINT written;
    memset(sectorbuf + cache.length, 0, sizeof sectorbuf - cache.length);
    fr = ffw_write(&disk->fp, sectorbuf, sizeof sectorbuf, &written);
    if (fr != FR_OK)
        return fr;

    cache.dirty = 0;
    discard_sector(disk);
    return FR_OK;
}

static FRESULT unmount_image(drive* disk)
{
    if (!(disk->status & S_MOUNTED_BM))
        return FR_OK;

    if (cache.owner == disk) {
        FRESULT fr = write_sector();
        if (fr != FR_OK)
            return fr;
    }
    FRESULT fr = ffw_close(&disk->fp);
    if (fr != FR_OK)
        return fr;

    invalidate_sector(disk);
    disk->status &= ~S_MOUNTED_BM;
    return FR_OK;
}

/**
 * Unmount a disk image
 */
void drive_unmount(uint8_t drv)
{
    drive* disk = require_drive(drv);
    if (disk)
        unmount_image(disk);
}

/**
 * Mount a disk image
 */
uint8_t drive_mount(uint8_t drv, char* filename)
{
    drive* disk = require_drive(drv);
    if (!disk || unmount_image(disk) != FR_OK)
        return 0;
    if (ffw_open(&disk->fp, NULL, filename, FA_READ | FA_WRITE | FA_OPEN_ALWAYS) != FR_OK)
        return 0;

    disk->status |= S_MOUNTED_BM;
    UINT br;
    uint8_t buf[3] = { 0 };
    if (ffw_read(&disk->fp, buf, sizeof buf, &br) != FR_OK) {
        disk->format = DISK_FORMAT_UNKNOWN;
        disk->bootstart = 0;
        disk->bootend = 0;
    } else if (br == sizeof buf && buf[0] == 0xE5 && buf[1] == 0xE5 && buf[2] == 0xE5) {
        // SIMH disks
        disk->format = DISK_FORMAT_SIMH;
        disk->bootstart = 8;
        disk->bootend = 0x5c00;
    } else {
        // Altair disks
        disk->format = DISK_FORMAT_ALTAIR;
        disk->bootstart = 0;
        disk->bootend = buf[1] | ((uint16_t)buf[2] << 8);
    }
    return 1;
}

static uint8_t has_sector(const drive* disk)
{
    return (disk->status & S_MOUNTED_BM) && disk->sector < NUMSECTORS;
}

/**
 * Select the active drive
 */
void drive_select(uint8_t newdrv)
{
    if (write_sector() != FR_OK)
        return;
    if (selected) {
        invalidate_sector(selected);
        selected->status &= S_MOUNTED_BM;
    }
    if (newdrv >= NUMDRIVES) {
        selected = NULL;
    } else {
        selected = &drives[newdrv];
        if (selected->status & S_MOUNTED_BM) {
            selected->status |= S_HEADMOVE_BM | S_ENABLED_BM;
            if (selected->track == 0)
                selected->status |= S_TRACK0_BM;
        } else {
            selected->status &= S_MOUNTED_BM;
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
    return disk ? ~disk->status : 0xFF;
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
    if ((disk->status & (S_MOUNTED_BM | S_HEADLOAD_BM)) == (S_MOUNTED_BM | S_HEADLOAD_BM)) {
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
        if (seek_sector(disk, disk->track, disk->sector) != FR_OK)
            return 0xff;
        UINT br;
        if (ffw_read(&disk->fp, sectorbuf, sizeof sectorbuf, &br) != FR_OK)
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
    if (drives[0].status & S_MOUNTED_BM) {
        if (cache.owner == &drives[0] && write_sector() != FR_OK)
            return 0;
        // SIMH BIOS expects the bootloader to be there even though we don't use it
        if (drives[0].format == DISK_FORMAT_SIMH)
            mem_write_banked_P(0xff00, simhboot_bin, simhboot_bin_len);
        uint8_t track = 0;
        uint8_t sector = drives[0].bootstart;
        for (uint16_t addr = 0; addr < 0x5c00; addr += 0x80) {
            if (seek_sector(&drives[0], track, sector) != FR_OK)
                return 0;
            if (ffw_read(&drives[0].fp, buf, SECTORSIZE, &read) != FR_OK)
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
