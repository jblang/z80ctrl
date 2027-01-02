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
 * @brief SIMH image formats, mount lifetime and numbered RomWBW discovery.
 */

#include <stdio.h>
#include <string.h>
#include "image.h"
#include "internal.h"
#include "compiler.h"
#include "fat/fat.h"
#include "ffwrap.h"
#include "harvard.h"
#include "hdsk.h"

#if FEAT_SIMH_FLOPPY
#include "floppy.h"
#endif

#if FEAT_DISK_IMAGES
/** @brief Image slots and their FatFs objects, one per emulated unit. */
static simh_image_t slots[SIMH_IMAGE_COUNT];

#if FEAT_HARD_DISK
/** @brief Whether the active guest session prevents mount changes. */
static bool mounts_locked;

void simh_image_lock(bool locked)
{
    mounts_locked = locked;
}
#endif

simh_image_t* image_slot(uint8_t unit)
{
    return unit < SIMH_IMAGE_COUNT ? &slots[unit] : NULL;
}

const simh_image_t* simh_image_get(uint8_t unit)
{
    return image_slot(unit);
}

bool simh_image_has_file(const FIL* file)
{
    for (uint8_t i = 0; i < SIMH_IMAGE_COUNT; ++i)
        if (slots[i].open && ffw_same_file(&slots[i].fp, file))
            return true;
    return false;
}

FRESULT simh_image_unmount(uint8_t unit)
{
#if FEAT_HARD_DISK
    if (mounts_locked) {
        puts_P(PSTR("reset before changing RomWBW mounts"));
        return FR_LOCKED;
    }
#endif
    if (unit >= SIMH_IMAGE_COUNT)
        return FR_INVALID_PARAMETER;

    simh_image_t* slot = &slots[unit];
    if (!slot->open)
        return FR_OK;

    FRESULT fr;
#if FEAT_SIMH_FLOPPY
    fr = simh_floppy_flush(unit);
    if (fr != FR_OK)
        return fr;
#endif
    fr = ffw_close(&slot->fp);
    if (fr != FR_OK)
        return fr;

#if FEAT_SIMH_FLOPPY
    simh_floppy_closed(unit);
#endif
#if FEAT_SIMH_HDSK
    simh_hdsk_closed(unit);
#endif
    memset(slot, 0, sizeof *slot);
    return FR_OK;
}

void simh_image_sync_all(bool flush_floppy)
{
    for (uint8_t unit = 0; unit < SIMH_IMAGE_COUNT; ++unit) {
        simh_image_t* slot = &slots[unit];
        if (!slot->mounted || slot->readonly)
            continue;
        FRESULT fr = FR_OK;
#if FEAT_SIMH_FLOPPY
        if (flush_floppy)
            fr = simh_floppy_flush(unit);
#else
        (void)flush_floppy;
#endif
        if (fr == FR_OK)
            fr = f_sync(&slot->fp);
        if (fr != FR_OK)
            printf_P(PSTR("error syncing drive %c: %S\n"), 'A' + unit, ffw_error(fr));
    }
}

void simh_image_drop_all(void)
{
#if FEAT_HARD_DISK
    mounts_locked = false;
#endif
    for (uint8_t unit = 0; unit < SIMH_IMAGE_COUNT; ++unit) {
        if (!slots[unit].open)
            continue;
#if FEAT_SIMH_FLOPPY
        simh_floppy_closed(unit);
#endif
#if FEAT_SIMH_HDSK
        simh_hdsk_closed(unit);
#endif
        memset(&slots[unit], 0, sizeof slots[unit]);
    }
}

/** @brief Obtain exclusive access and open an existing image, falling back to read-only.
 * @param slot Empty slot that will own the file.
 * @param filename FAT image path.
 * @param automatic Suppress diagnostics during numbered discovery.
 * @return True when the slot owns an open file.
 */
static bool open_image(simh_image_t* slot, const char* filename, bool automatic)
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

#if FEAT_SIMH_FLOPPY
bool image_is_floppy(const simh_image_t* slot)
{
    return slot && slot->mounted &&
        (slot->format == SIMH_IMAGE_ALTAIRZ80 || slot->format == SIMH_IMAGE_ALTAIR);
}
#endif

#if FEAT_HARD_DISK
bool image_is_hdsk(const simh_image_t* slot)
{
    return slot && slot->mounted && slot->format == SIMH_IMAGE_HDSK;
}

/** @brief Exclude common 512-byte floppy sizes that would otherwise match HDSK.
 * @param blocks Image length in 512-byte blocks.
 * @return True for a recognized floppy length.
 */
static bool floppy_blocks(uint32_t blocks)
{
    static const uint16_t sizes[] PROGMEM = {
        720u, 1440u, 2310u, 2400u, 2880u
    };
    if (blocks > 2880u)
        return false;
    for (uint8_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++)
        if ((uint16_t)blocks == pgm_read_word(&sizes[i]))
            return true;
    return false;
}
#endif

/** @brief Identify media addressable by a controller in the selected slot.
 * @param slot Newly opened image with its cursor at the start.
 * @param unit Monitor drive number (0–7 for A–H, 8–11 for I–L).
 * @param mode Mount mode: zero to auto-detect, SIMH_MOUNT_128 for 128-byte
 * AltairZ80 HDSK, or SIMH_MOUNT_512 for raw 512-byte hard disk geometry,
 * optionally OR'd with SIMH_MOUNT_AUTO for quiet automatic discovery.
 * @return FatFs result. An unsupported layout leaves the format unknown.
 */
static NOINLINE FRESULT detect_format(simh_image_t* slot, uint8_t unit, uint8_t mode)
{
    uint8_t geom = mode & ~SIMH_MOUNT_AUTO;
    FSIZE_t size = f_size(&slot->fp);
    if (unit < SIMH_DRIVE_COUNT) {
#if FEAT_SIMH_FLOPPY
        if (!mode && (size == SIMH_RAW137_77_BYTES || size == SIMH_RAW137_254_BYTES)) {
            uint8_t header[3];
            UINT read;
            FRESULT fr = f_read(&slot->fp, header, sizeof header, &read);
            if (fr != FR_OK)
                return fr;
            if (read != sizeof header)
                return FR_DISK_ERR;
            slot->format = (header[0] == 0xe5 && header[1] == 0xe5 && header[2] == 0xe5)
                ? SIMH_IMAGE_ALTAIRZ80 : SIMH_IMAGE_ALTAIR;
            return FR_OK;
        }
#endif
#if FEAT_BLOCK_DISK
        if (geom != SIMH_MOUNT_128 && size && size % SIMH_BLOCK_SIZE == 0 && !floppy_blocks(size / SIMH_BLOCK_SIZE))
            slot->format = SIMH_IMAGE_HDSK;
#endif
#if !FEAT_SIMH_FLOPPY && !FEAT_BLOCK_DISK
        (void)mode;
        (void)geom;
#endif
    } else {
#if FEAT_SIMH_HDSK
        if (size && size % SIMH_BLOCK_SIZE == 0 && !floppy_blocks(size / SIMH_BLOCK_SIZE)) {
            if (geom == SIMH_MOUNT_128 && size != SIMH_HDSK_BYTES)
                return FR_OK;
            slot->format = SIMH_IMAGE_HDSK;
            slot->hdsk_simh = geom == SIMH_MOUNT_128 || (!mode && size == SIMH_HDSK_BYTES);
        }
#else
        (void)mode;
        (void)geom;
#endif
    }
    return FR_OK;
}

void simh_invalid_drive_error(uint8_t max_drive)
{
    printf_P(PSTR("error: valid drive numbers are 0-%d\n"), max_drive);
}

bool simh_image_mount(uint8_t unit, const char* filename, uint8_t mode)
{
    bool automatic = FEAT_HARD_DISK && (mode & SIMH_MOUNT_AUTO);
    if (unit >= SIMH_IMAGE_COUNT) {
        if (!automatic)
            simh_invalid_drive_error(SIMH_IMAGE_COUNT - 1);
        return false;
    }
    if (simh_image_unmount(unit) != FR_OK)
        return false;

    simh_image_t* slot = &slots[unit];
    if (!open_image(slot, filename, automatic))
        return false;
    slot->open = true;

    FRESULT fr = detect_format(slot, unit, mode);
    bool supported = slot->format != SIMH_IMAGE_UNKNOWN;
#if FF_USE_FASTSEEK
    if (fr == FR_OK && supported) {
        /* Two extent pairs plus the size and terminator. FatFs replaces
         * the capacity with the used or required length on every build. */
        static DWORD maps[SIMH_IMAGE_COUNT][6];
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
#if FEAT_HARD_DISK
        slot->automatic = automatic;
#endif
        slot->mounted = true;
        return true;
    } else if (!automatic) {
        printf_P(PSTR("unsupported disk image: %s\n"), filename);
    }
    simh_image_unmount(unit);
    return false;
}

#if FEAT_HARD_DISK
NOINLINE void simh_image_discover(uint8_t mode)
{
    uint8_t first = 0, count = SIMH_DRIVE_COUNT;
    PGM_P tmpl = PSTR("/ROMWBW/HD0.IMG");
    uint8_t pos = sizeof "/ROMWBW/HD" - 1;
    char base = '0';
    uint8_t mount_mode = SIMH_MOUNT_AUTO;
#if FEAT_SIMH_HDSK
    if (mode == SIMH_DISCOVER_ROMWBW_SIMH) {
        first = SIMH_HDSK_FIRST;
        count = 2; /* RomWBW hdsk.asm defines HDSK0 and HDSK1 (I: and J:). */
    } else if (mode == SIMH_DISCOVER_ALTAIR) {
        first = SIMH_HDSK_FIRST;
        count = SIMH_HDSK_COUNT;
        tmpl = PSTR("/SIMH/I.DSK");
        pos = sizeof "/SIMH/" - 1;
        base = 'I';
        mount_mode = SIMH_MOUNT_AUTO | SIMH_MOUNT_128;
    }
    /* Release automatic mounts from other modes so automatic images can move. */
    for (uint8_t unit = 0; unit < SIMH_IMAGE_COUNT; ++unit)
        if ((unit < first || unit >= first + count) && slots[unit].mounted && slots[unit].automatic)
            simh_image_unmount(unit);
#else
    (void)mode;
#endif
    char path[sizeof "/ROMWBW/HD0.IMG"];
    strcpy_P(path, tmpl);
    for (uint8_t i = 0; i < count; ++i) {
        const simh_image_t* slot = &slots[first + i];
        if (!slot->mounted || slot->automatic) {
            path[pos] = base + i;
            simh_image_mount(first + i, path, mount_mode);
        }
    }
}
#endif
#else
void simh_image_sync_all(bool flush_floppy)
{
    (void)flush_floppy;
}

void simh_image_drop_all(void)
{
}

bool simh_image_has_file(const FIL* file)
{
    (void)file;
    return false;
}
#endif /* FEAT_DISK_IMAGES */
