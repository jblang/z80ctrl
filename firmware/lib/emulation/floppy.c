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
 * @file
 * @ingroup guest
 * @brief MITS Altair 88-DISK controller emulation over mounted images.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ff.h"

#include "memory.h"

#include "ffwrap.h"
#include "harvard.h"

#include "floppy.h"
#include "diskimg.h"
#if FEAT_SIMH_FLOPPY
#include "memstream.h"

/** @brief Registers for one emulated 88-DISK drive. */
typedef struct _drive {
    uint8_t status; /**< Internal active-high conditions inverted for guest reads. */
    uint8_t track;  /**< Current zero-based track. */
    uint8_t sector; /**< Current zero-based sector, or FFh before selection. */
} drive;

/** @brief Controller track limit, including SIMH extensions beyond the original 77 tracks. */
#define NUMTRACKS DISKIMG_RAW137_TRACKS
/** @brief Sectors per raw track. */
#define NUMSECTORS DISKIMG_RAW137_SPT
/** @brief Bytes in each raw sector. */
#define SECTORSIZE DISKIMG_RAW137_SIZE
/** @brief Bytes in a complete track. */
#define TRACKSIZE NUMSECTORS* SECTORSIZE

// Disk status bitmasks
/** @brief Read-ready status condition while the head is loaded. */
#define S_READRDY_BM (1 << 7)
/** @brief Track-zero status condition. */
#define S_TRACK0_BM (1 << 6)
/** @brief 88-DISK interrupt-enabled status bit reserved by the controller model. */
#define S_INTENABLE_BM (1 << 5)
/** @brief Image mounted for the selected unit. */
#define S_MOUNTED_BM (1 << 4)
/** @brief Selected and enabled drive status condition. */
#define S_ENABLED_BM (1 << 3)
/** @brief Head-loaded status condition. */
#define S_HEADLOAD_BM (1 << 2)
/** @brief Head movement allowed status condition. */
#define S_HEADMOVE_BM (1 << 1)
/** @brief Guest can stage bytes for the prepared sector write. */
#define S_WRITERDY_BM (1 << 0)

// Disk command bitmasks
/** @brief Prepare a write to the current sector. */
#define C_WRITE_BM (1 << 7)
/** @brief Unload the selected head. */
#define C_UNLOAD_BM (1 << 3)
/** @brief Load the selected head. */
#define C_LOAD_BM (1 << 2)
/** @brief Step toward track zero. */
#define C_STEPOUT_BM (1 << 1)
/** @brief Step toward the highest track. */
#define C_STEPIN_BM (1 << 0)

// Number of emulated disk drives
/** @brief Number of controller drives backed by the shared image table. */
#define NUMDRIVES DISKIMG_NUM_DRIVES

/** @brief Per-drive controller registers in image-slot order. */
static drive drives[NUMDRIVES];
/** @brief Drive selected by the guest, or NULL. */
static drive* selected;

/** @brief Position and progress for the controller's shared sector buffer. */
typedef struct {
    drive* owner;      /**< Drive owning the cached bytes, or NULL for no owner. */
    uint8_t track;     /**< Track at the time the sector entered the cache. */
    uint8_t sector;    /**< Sector at the time the sector entered the cache. */
    uint8_t length;    /**< Bytes read from the image or staged by the guest. */
    uint8_t next_read; /**< Index of the next byte to return to the guest. */
    uint8_t dirty;     /**< Whether the staged write still needs flushing. */
} sector_cache;

/** @brief Ownership, position, and progress of the shared sector cache. */
static sector_cache cache;
/** @brief Staged write data or cached sector readback. */
static uint8_t sectorbuf[SECTORSIZE];

/** @brief Check whether the buffer belongs to the drive's current sector.
 * @param disk Drive with the requested coordinates.
 * @return One for a matching owner, track and sector, otherwise zero.
 */
static uint8_t cache_matches(const drive* disk)
{
    return cache.owner == disk && cache.track == disk->track && cache.sector == disk->sector;
}

/** @brief Drop a drive's cached data and clear write-ready.
 * @param disk Drive to invalidate. Flush a dirty sector first.
 */
static void discard_sector(drive* disk)
{
    // The cached owner has been flushed before invalidating its position.
    disk->status &= ~S_WRITERDY_BM;
    if (cache.owner == disk)
        cache.owner = NULL;
}

/** @brief Clear the drive's sector selection and discard its cache.
 * @param disk Drive whose position is no longer valid. Flush first.
 */
static void invalidate_sector(drive* disk)
{
    disk->sector = 0xff;
    discard_sector(disk);
}

/** @brief Report a control or data write with no selected drive.
 * Port reads use selected directly so probes such as SURVEY stay silent.
 * @param op Operation name in AVR flash for diagnostics.
 * @return Selected drive, or NULL.
 */
static drive* require_selected(PGM_P op)
{
    if (!selected)
        printf_P(PSTR("drive %S error: no drive selected\n"), op);
    return selected;
}

/** @brief Validate a drive number and return its controller state.
 * @param drv Drive number.
 * @return Drive state, or NULL for an invalid number.
 */
static drive* require_drive(uint8_t drv)
{
    if (drv >= NUMDRIVES) {
        printf_P(PSTR("error: valid drive numbers are 0-%d\n"), NUMDRIVES - 1);
        return NULL;
    }
    return &drives[drv];
}

/** @brief Translate a drive pointer to a shared image slot.
 * @param disk Entry in the drives array.
 * @return Zero-based slot number.
 */
static uint8_t drive_index(const drive* disk)
{
    return (uint8_t)(disk - drives);
}

/** @brief Check the image mount for an emulated drive.
 * @param disk Emulated drive state.
 * @return One if the shared slot is mounted, otherwise zero.
 */
static uint8_t is_mounted(const drive* disk)
{
    return diskimg_is_mounted(drive_index(disk));
}

/** Write the dirty sector to its cached drive, track and sector. The drive
 * registers may already describe a different position. Pad a partial sector
 * with zeros and retain the dirty cache on failure so a later flush can retry.
 * @return FR_OK if the cache is clean or the write succeeds, otherwise the
 * disk-image write error.
 */
static FRESULT write_sector(void)
{
    if (!cache.dirty)
        return FR_OK;

    /* Cached owner, actual bytes written, and flush result. The live head can have moved. */
    drive* disk = cache.owner;
    UINT written;
    memset(sectorbuf + cache.length, 0, sizeof sectorbuf - cache.length);
    /* A retry must send the same padded sector. Keep write-ready asserted
     * until success, but never append later guest data to a failed write. */
    cache.length = sizeof sectorbuf;
    FRESULT fr = diskimg_write_raw137(drive_index(disk), cache.track, cache.sector, sectorbuf, &written);
    if (fr != FR_OK)
        return fr;

    cache.dirty = 0;
    discard_sector(disk);
    return FR_OK;
}

/** @brief Flush or discard cached controller state before another client uses the image.
 * @param unit Block image slot or drive being unmounted.
 * @param closed True when the image has been successfully closed.
 * @return FR_OK or the sector write error, which leaves the dirty cache intact.
 */
static FRESULT flush_unit(uint8_t unit, bool closed)
{
    if (unit >= NUMDRIVES)
        return FR_OK;
    /* Drive whose slot is about to be accessed or closed. */
    drive* disk = &drives[unit];
    if (closed) {
        invalidate_sector(disk);
        disk->status = 0;
    } else if (cache.owner == disk) {
        if (cache.dirty)
            return write_sector();
        discard_sector(disk);
    }
    return FR_OK;
}

void floppy_unmount(uint8_t drv)
{
    /* Controller registers corresponding to the requested image slot. */
    drive* disk = require_drive(drv);
    if (!disk)
        return;
    diskimg_set_flush_hook(flush_unit);
    diskimg_unmount(drv);
}

uint8_t floppy_mount(uint8_t drv, char* filename)
{
    /* Controller registers corresponding to the requested image slot. */
    drive* disk = require_drive(drv);
    if (!disk)
        return 0;
    diskimg_set_flush_hook(flush_unit);
    /* A direct swap keeps the head loaded but loses the old sector. */
    uint8_t head = disk->status & (S_HEADLOAD_BM | S_READRDY_BM);
    if (!diskimg_mount(drv, filename, DISKIMG_MNT_CREATE))
        return 0;
    disk->status = head;
    return 1;
}

/** @brief Check for a selected sector on a mounted drive.
 * @param disk Drive to inspect.
 * @return One for a mounted image and a sector index in range.
 */
static uint8_t has_sector(const drive* disk)
{
    return is_mounted(disk) && disk->sector < NUMSECTORS;
}

void floppy_select(uint8_t newdrv)
{
    diskimg_set_flush_hook(flush_unit);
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
        selected->sector = 0xff;
    }
}

uint8_t floppy_status(void)
{
    /* Drive that received the guest port operation. */
    drive* disk = selected;
    if (!disk || !is_mounted(disk))
        return 0xFF;
    /* A monitor mount or RomWBW rescan can change media without a select. */
    uint8_t status = disk->status | S_MOUNTED_BM | S_HEADMOVE_BM | S_ENABLED_BM;
    if (disk->track == 0)
        status |= S_TRACK0_BM;
    return ~status;
}

void floppy_control(uint8_t cmd)
{
    /* Drive that received the guest port operation. */
    drive* disk = require_selected(PSTR("control"));
    if (!disk)
        return;
    const diskimg_slot_t* slot = diskimg_get(drive_index(disk));
    if (!slot->mounted || write_sector() != FR_OK)
        return;

    if (cmd & C_STEPIN_BM) {
        if (disk->track < NUMTRACKS - 1)
            disk->track++;
        invalidate_sector(disk);
    }

    if (cmd & C_STEPOUT_BM) {
        if (disk->track > 0)
            disk->track--;
        invalidate_sector(disk);
    }

    if (cmd & C_LOAD_BM)
        disk->status |= S_HEADLOAD_BM | S_READRDY_BM;

    if (cmd & C_UNLOAD_BM) {
        disk->status &= ~(S_HEADLOAD_BM | S_READRDY_BM);
        invalidate_sector(disk);
    }

    if ((cmd & C_WRITE_BM) && disk->sector < NUMSECTORS && !slot->readonly) {
        cache = (sector_cache){ .owner = disk, .track = disk->track, .sector = disk->sector };
        disk->status |= S_WRITERDY_BM;
    }
}

uint8_t floppy_sector(void)
{
    /* Drive that received the guest port operation. */
    drive* disk = selected;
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

void floppy_write(uint8_t data)
{
    /* Drive that received the guest port operation. */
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

uint8_t floppy_read(void)
{
    /* Drive that received the guest port operation. */
    drive* disk = selected;
    if (!disk)
        return 0;

    if (!has_sector(disk))
        return 0xff;
    if (cache.dirty && (cache.next_read || write_sector() != FR_OK)) {
        /* The failed write still owns the buffer. Finish the failed read
         * with FFh without retrying the flush in the middle of the transfer. */
        if (++cache.next_read == sizeof sectorbuf)
            cache.next_read = 0;
        return 0xff;
    }

    if ((disk->status & S_WRITERDY_BM) || !cache_matches(disk) ||
        cache.next_read >= sizeof sectorbuf) {
        discard_sector(disk);
        /* Actual sector bytes available. Missing tail bytes read as zero. */
        UINT br;
        if (diskimg_read_raw137(drive_index(disk), disk->track, disk->sector, sectorbuf, &br) != FR_OK) {
            /* A retry on the next IN would shift the remaining bytes of an INIR. */
            memset(sectorbuf, 0xff, sizeof sectorbuf);
            br = sizeof sectorbuf;
        }
        cache = (sector_cache){
            .owner = disk, .track = disk->track, .sector = disk->sector, .length = br
        };
    }
    /* Return index for this byte, before advancing the cursor. */
    uint8_t i = cache.next_read++;
    return i < cache.length ? sectorbuf[i] : 0;
}

int floppy_bootload(void)
{
    /* Actual byte count from the image. buf stages one raw sector for the loader. */
    UINT read;
    uint8_t buf[SECTORSIZE + 1];
    /* Image metadata for the fixed boot drive. */
    const diskimg_slot_t* slot = diskimg_get(0);
    if (slot && slot->mounted) {
        if (slot->format != DISKIMG_FMT_SIMH && slot->format != DISKIMG_FMT_ALTAIR) {
            printf_P(PSTR("boot error: expected an Altair or SIMH image\n"));
            return 0;
        }
        if (cache.owner == &drives[0] && write_sector() != FR_OK)
            return 0;
        // SIMH BIOS expects the bootloader to be there even though we don't use it
        if (slot->format == DISKIMG_FMT_SIMH &&
            !mem_load_asset(PSTR("/SIMHBOOT.BIN"), mem_write_banked, 0xff00, 256))
            return 0;
        /* Track and sector cursors for the boot layout. addr is the banked RAM destination. */
        uint8_t track = 0;
        uint8_t sector = slot->format == DISKIMG_FMT_SIMH ? 8 : 0;
        for (uint16_t addr = 0; addr < 0x5c00; addr += 0x80) {
            if (diskimg_read_raw137(0, track, sector, buf, &read) != FR_OK || read < 3 + 0x80)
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
#endif
