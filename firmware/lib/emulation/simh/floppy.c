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

#include "compiler.h"
#include "harvard.h"

#include "floppy.h"
#include "internal.h"
#if FEAT_SIMH_FLOPPY
#include "memstream.h"

/** @brief Controller track limit, including AltairZ80 images beyond the original 77 tracks. */
#define NUMTRACKS SIMH_RAW137_TRACKS
/** @brief Sectors per raw track. */
#define NUMSECTORS SIMH_RAW137_SPT
/** @brief Bytes in each raw sector. */
#define SECTORSIZE SIMH_RAW137_SIZE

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

/** @brief Number of controller drives backed by the shared image table. */
#define NUMDRIVES SIMH_IMAGE_COUNT

/** @brief Only the track position survives a drive change. */
static uint8_t tracks[NUMDRIVES];

/** @brief The single buffer always belongs to the selected drive and position.
 * Flush before changing drive, track or sector. A failed flush leaves all
 * three unchanged so the same bytes can be retried at the same offset.
 */
typedef struct {
    uint8_t unit;      /**< Selected slot, or an out-of-range value for no drive. */
    uint8_t sector;    /**< Current sector, or FFh until the next sector pulse. */
    uint8_t status;    /**< Active-high head and write-ready flags. */
    uint8_t written;   /**< Pending write length, including padding on retry. */
    uint8_t next_read; /**< Read cursor, zero at the start of each transfer. */
} controller;

/** @brief Selection and transfer progress for the 88-DISK ports. */
static controller ctl = { .unit = NUMDRIVES, .sector = 0xff };
/** @brief Staged write data or cached sector readback. */
static uint8_t sectorbuf[SECTORSIZE];

/** @brief End a clean transfer without moving the head or changing sector. */
static void discard_sector(void)
{
    ctl.status &= ~S_WRITERDY_BM;
    ctl.next_read = 0;
}

/** @brief Require a fresh sector pulse after a step or head unload. */
static void invalidate_sector(void)
{
    ctl.sector = 0xff;
    discard_sector();
}

/** @brief Check drive selection on output. Port reads stay silent for SURVEY.
 * @param op Operation name in AVR flash for diagnostics.
 * @return True when a drive is selected.
 */
static bool require_selected(PGM_P op)
{
    if (ctl.unit < NUMDRIVES)
        return true;
    printf_P(PSTR("drive %S error: no drive selected\n"), op);
    return false;
}

/** @brief Commit a pending write, padding a partial sector with zeros.
 * @return FR_OK for a clean buffer or successful write, otherwise the image error.
 */
static FRESULT flush_sector(void)
{
    if (!ctl.written)
        return FR_OK;

    /* Freeze the padded bytes on failure. The guest checks write-ready
     * for completion, so leave it asserted until a retry succeeds. */
    memset(sectorbuf + ctl.written, 0, sizeof sectorbuf - ctl.written);
    ctl.written = sizeof sectorbuf;
    UINT written;
    FRESULT fr = sector_write_floppy(ctl.unit, tracks[ctl.unit], ctl.sector, sectorbuf, &written);
    if (fr == FR_OK) {
        ctl.written = 0;
        discard_sector();
    }
    return fr;
}

FRESULT simh_floppy_flush(uint8_t unit)
{
    if (unit != ctl.unit)
        return FR_OK;
    if (ctl.written)
        return flush_sector();
    discard_sector();
    return FR_OK;
}

void simh_floppy_closed(uint8_t unit)
{
    if (unit == ctl.unit)
        ctl = (controller){ .unit = unit, .sector = 0xff };
}

void simh_floppy_unmount(uint8_t drv)
{
    if (drv >= NUMDRIVES) {
        printf_P(PSTR("error: valid drive numbers are 0-%d\n"), NUMDRIVES - 1);
        return;
    }
    simh_image_unmount(drv);
}

uint8_t simh_floppy_mount(uint8_t drv, const char* filename)
{
    /* A direct swap keeps the head loaded but loses the old sector. */
    uint8_t head = ctl.status & (S_HEADLOAD_BM | S_READRDY_BM);
    if (!simh_image_mount(drv, filename, 0))
        return 0;
    if (drv == ctl.unit && image_is_floppy(simh_image_get(drv)))
        ctl.status = head;
    return 1;
}

void simh_floppy_select(uint8_t newdrv)
{
    if (flush_sector() == FR_OK)
        ctl = (controller){ .unit = newdrv, .sector = 0xff };
}

uint8_t simh_floppy_status(void)
{
    /* A loaded head implies mounted media because simh_floppy_closed() clears it.
     * Otherwise a monitor mount or RomWBW rescan can change media without a select. */
    if (!(ctl.status & S_HEADLOAD_BM)) {
        const simh_image_t* slot = simh_image_get(ctl.unit);
        if (!image_is_floppy(slot))
            return 0xff;
    }
    uint8_t status = ctl.status | S_MOUNTED_BM | S_HEADMOVE_BM | S_ENABLED_BM;
    if (tracks[ctl.unit] == 0)
        status |= S_TRACK0_BM;
    return ~status;
}

void simh_floppy_control(uint8_t cmd)
{
    if (!require_selected(PSTR("control")))
        return;
    const simh_image_t* slot = simh_image_get(ctl.unit);
    if (!image_is_floppy(slot) || flush_sector() != FR_OK)
        return;

    if (cmd & C_STEPIN_BM) {
        if (tracks[ctl.unit] < NUMTRACKS - 1)
            tracks[ctl.unit]++;
        invalidate_sector();
    }

    if (cmd & C_STEPOUT_BM) {
        if (tracks[ctl.unit] > 0)
            tracks[ctl.unit]--;
        invalidate_sector();
    }

    if (cmd & C_LOAD_BM)
        ctl.status |= S_HEADLOAD_BM | S_READRDY_BM;

    if (cmd & C_UNLOAD_BM) {
        ctl.status &= ~(S_HEADLOAD_BM | S_READRDY_BM);
        invalidate_sector();
    }

    if ((cmd & C_WRITE_BM) && ctl.sector < NUMSECTORS &&
        sector_can_write_floppy(slot, tracks[ctl.unit], ctl.sector)) {
        ctl.next_read = 0;
        ctl.status |= S_WRITERDY_BM;
    }
}

uint8_t simh_floppy_sector(void)
{
    /* Skip the flush call frame on clean sector polls. */
    if (ctl.written && flush_sector() != FR_OK)
        return 0xff;
    if (!(ctl.status & S_HEADLOAD_BM))
        return 0;
    discard_sector();
    ctl.sector = (ctl.sector + 1) % NUMSECTORS;
    return ctl.sector << 1;
}

void simh_floppy_write(uint8_t data)
{
    if (!require_selected(PSTR("write")) || !(ctl.status & S_WRITERDY_BM))
        return;

    if (ctl.written < sizeof sectorbuf)
        sectorbuf[ctl.written++] = data;
    else
        flush_sector();  /* The extra byte commits the sector. */
}

/** @brief Fill one complete transfer, including padding for a short sector.
 * Keep the FatFs call frame off the per-byte read path.
 */
static NOINLINE void load_sector(void)
{
    UINT read;
    discard_sector();
    if (sector_read_floppy(ctl.unit, tracks[ctl.unit], ctl.sector, sectorbuf, &read) != FR_OK) {
        /* Retrying on the next IN would shift the remaining bytes of an INIR. */
        memset(sectorbuf, 0xff, sizeof sectorbuf);
    } else if (read < sizeof sectorbuf) {
        memset(sectorbuf + read, 0, sizeof sectorbuf - read);
    }
}

uint8_t simh_floppy_read(void)
{
    if (!ctl.next_read) {
        if (ctl.unit >= NUMDRIVES)
            return 0;
        if (ctl.sector >= NUMSECTORS)
            return 0xff;
        if (flush_sector() == FR_OK)
            load_sector();
    }

    /* A failed flush still owns the buffer. Return FFh for this whole
     * transfer before trying again at the next sector boundary. */
    uint8_t data = ctl.written ? 0xff : sectorbuf[ctl.next_read];
    if (++ctl.next_read == sizeof sectorbuf)
        ctl.next_read = 0;
    return data;
}

int simh_floppy_bootload(void)
{
    enum { HEADER_SIZE = 3, RECORD_SIZE = 128, BOOT_END = 0x5c00 };
    const simh_image_t* slot = simh_image_get(0);
    if (!slot || !slot->mounted) {
        puts_P(PSTR("boot error: drive 0 not mounted"));
        return 0;
    }
    bool simh = slot->format == SIMH_IMAGE_ALTAIRZ80;
    if (!image_is_floppy(slot)) {
        puts_P(PSTR("boot error: expected an Altair or SIMH image"));
        return 0;
    }
    if (ctl.unit == 0 && flush_sector() != FR_OK)
        return 0;

    /* The SIMH BIOS expects the bootstrap at FF00h even on a direct boot. */
    if (simh && !mem_load_asset(PSTR("/SIMHBOOT.BIN"), mem_write_banked, 0xff00, 256))
        return 0;

    /* Each track stores consecutive records in even sectors, then odd ones.
     * SIMH skips the first four records on track zero. */
    uint8_t buf[SECTORSIZE];
    uint8_t track = 0;
    uint8_t sector = simh ? 8 : 0;
    for (uint16_t addr = 0; addr < BOOT_END; addr += RECORD_SIZE) {
        UINT read;
        if (sector_read_floppy(0, track, sector, buf, &read) != FR_OK || read < HEADER_SIZE + RECORD_SIZE)
            return 0;
        mem_write_banked(addr, buf + HEADER_SIZE, RECORD_SIZE);
        sector += 2;
        if (sector == NUMSECTORS)
            sector = 1;
        else if (sector > NUMSECTORS) {
            sector = 0;
            track++;
        }
    }
    return 1;
}
#endif
