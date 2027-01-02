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
 * @brief Mounted disk images shared by HDSK and the Altair controller.
 *
 * The table owns eight shared A–H slots (floppies or RomWBW 512-byte block
 * images) and four optional I–L slots for the SIMH FDh hard disk controller.
 * Block I/O transfers 512 bytes on raw block images. The Altair controller
 * uses 137-byte sectors.
 */

#ifndef SIMH_IMAGE_H
/** @brief Include guard for mounted image support. */
#define SIMH_IMAGE_H

#include <stdbool.h>
#include <stdint.h>

#include "ff.h"
#include "emulation_config.h"

/** @brief Shared A–H slots (0 through 7) for floppies or RomWBW block disks. */
#define SIMH_DRIVE_COUNT 8
/** @brief First SIMH FDh hard disk slot (I:, slot 8). */
#define SIMH_HDSK_FIRST SIMH_DRIVE_COUNT
/** @brief Number of SIMH FDh hard disk slots (I–L, slots 8 through 11). */
#define SIMH_HDSK_COUNT 4
#if FEAT_SIMH_HDSK
/** @brief Total image slots including I–L for SIMH FDh hard disks. */
#define SIMH_IMAGE_COUNT (SIMH_DRIVE_COUNT + SIMH_HDSK_COUNT)
#else
/** @brief Total image slots when SIMH FDh hard disks are disabled. */
#define SIMH_IMAGE_COUNT SIMH_DRIVE_COUNT
#endif
/** @brief Bytes in one raw 137-byte floppy sector. */
#define SIMH_RAW137_SIZE 137u
/** @brief Sectors in one raw AltairZ80 or original Altair track. */
#define SIMH_RAW137_SPT 32u
/** @brief Maximum tracks addressable by the 88-DISK controller. */
#define SIMH_RAW137_TRACKS 254u
/** @brief Exact byte length of a 77-track raw 137-byte floppy image. */
#define SIMH_RAW137_77_BYTES (77UL * SIMH_RAW137_SPT * SIMH_RAW137_SIZE)
/** @brief Exact byte length of a 254-track raw 137-byte floppy image. */
#define SIMH_RAW137_254_BYTES ((uint32_t)SIMH_RAW137_TRACKS * SIMH_RAW137_SPT * SIMH_RAW137_SIZE)
/** @brief Bytes in one raw block transfer. */
#define SIMH_BLOCK_SIZE 512u
/** @brief No image format assigned. */
#define SIMH_IMAGE_UNKNOWN 0
/** @brief Raw 137-byte sectors with the AltairZ80 image signature. */
#define SIMH_IMAGE_ALTAIRZ80 1
/** @brief Raw 137-byte sectors without the AltairZ80 image signature. */
#define SIMH_IMAGE_ALTAIR 2
/** @brief Raw 512-byte hard disk image. */
#define SIMH_IMAGE_HDSK 3

/** @brief Length of an AltairZ80 HDSK image. */
#define SIMH_HDSK_BYTES 8388608UL

/** @brief Mount as 128-byte AltairZ80 HDSK (slots I–L, exact 8 MiB). */
#define SIMH_MOUNT_128  1
/** @brief Mount as 512-byte raw hard disk (skips floppy and 128-byte auto-detection). */
#define SIMH_MOUNT_512  2
/** @brief Discover an image quietly and refresh it on the next launch (combinable with 128 or 512). */
#define SIMH_MOUNT_AUTO 4

/** @brief Live state for one image slot. The table owns the file handle. */
typedef struct {
    FIL fp; /**< FatFs object owned by the slot. */
    uint8_t format; /**< Detected SIMH_IMAGE_* layout. */
    bool open : 1; /**< Keep exclusive access until close succeeds, even after rejection. */
    bool mounted : 1; /**< Controllers may access the validated image. */
    bool readonly : 1; /**< Whether the file was opened read-only. */
#if FEAT_SIMH_HDSK
    bool hdsk_simh : 1; /**< AltairZ80 128-byte HDSK geometry on I–L (default for exact 8 MiB). */
#endif
#if FEAT_HARD_DISK
    bool automatic : 1; /**< Whether the next RomWBW or AltairZ80 boot refreshes this automatic image. */
#endif
} simh_image_t;

/** @brief Borrow read-only metadata for an image slot.
 * @param unit Slot number, 0 through SIMH_IMAGE_COUNT - 1.
 * @return Table entry even if unmounted, or NULL for an invalid unit.
 */
const simh_image_t* simh_image_get(uint8_t unit);
/** @brief Check whether an image slot owns the file.
 * @param file Open FAT handle to check.
 * @return True for an open image, including one awaiting a close retry.
 */
bool simh_image_has_file(const FIL* file);

/** @brief Flush and close the image before clearing the slot.
 * @param unit Slot to unmount.
 * @return FR_OK for success or an empty slot, FR_INVALID_PARAMETER for an
 * invalid unit, or the flush/close error. Errors leave the slot registered.
 */
FRESULT simh_image_unmount(uint8_t unit);
/** @brief Flush pending floppy data (if requested) and sync modified writable images.
 * @param flush_floppy True to commit any pending partial Altair sector write
 * before syncing. False preserves a partial sector while syncing completed writes.
 */
void simh_image_sync_all(bool flush_floppy);
/** @brief Discard mounted image handles and controller state without flushing.
 * Use after media removal or an unrecoverable disk error.
 */
void simh_image_drop_all(void);
/** @brief Report an out-of-range monitor drive number.
 * @param max_drive Largest valid zero-based drive number.
 */
void simh_invalid_drive_error(uint8_t max_drive);
/** @brief Replace a slot's image and detect its layout from drive letter, size, and mode.
 * First unmounts the old image. A failed flush or close aborts replacement.
 * Slots A–H (0–7) accept 77- or 254-track 137-byte floppies or raw 512-byte
 * block images (excluding common floppy sizes). Slots I–L (8–11) accept raw
 * 512-byte hard disk images (8 MiB defaults to AltairZ80 128-byte HDSK geometry;
 * other sizes default to 512-byte FDh geometry; SIMH_MOUNT_128 and SIMH_MOUNT_512
 * override the default).
 * Opens existing files only. Checks for conflicting handles and closes
 * matching CP/M cache entries before opening the image.
 * Access falls back to read-only if a read/write open is denied.
 * @param unit Slot number, 0 through SIMH_IMAGE_COUNT - 1.
 * @param filename Image path on FAT.
 * @param mode Zero to auto-detect, SIMH_MOUNT_128 for 128-byte AltairZ80 HDSK,
 * or SIMH_MOUNT_512 for 512-byte raw hard disk geometry. May be OR'd with
 * SIMH_MOUNT_AUTO for quiet automatic discovery.
 * @return True when a controller can use the mounted image.
 */
bool simh_image_mount(uint8_t unit, const char* filename, uint8_t mode);
#if FEAT_HARD_DISK
/** @brief Discover native RomWBW hard disks (/ROMWBW/HD0.IMG–HD7.IMG in A–H). */
#define SIMH_DISCOVER_ROMWBW      0
/** @brief Discover SIMH RomWBW hard disks (/ROMWBW/HD0.IMG–HD1.IMG in I–J, 512-byte). */
#define SIMH_DISCOVER_ROMWBW_SIMH 1
/** @brief Discover AltairZ80 hard disks (/SIMH/I.DSK–L.DSK in I–L, 128-byte). */
#define SIMH_DISCOVER_ALTAIR      2

/** @brief Refresh automatic hard disk images, preserving manual mounts.
 * SIMH_DISCOVER_ROMWBW refreshes /ROMWBW/HD0.IMG through HD7.IMG in slots A–H.
 * SIMH_DISCOVER_ROMWBW_SIMH refreshes /ROMWBW/HD0.IMG through HD1.IMG in slots
 * I–J as 512-byte hard disks. SIMH_DISCOVER_ALTAIR refreshes /SIMH/I.DSK
 * through L.DSK in slots I–L as 128-byte AltairZ80 hard disks. Automatic
 * mounts from other modes are unmounted.
 * @param mode One of SIMH_DISCOVER_ROMWBW, SIMH_DISCOVER_ROMWBW_SIMH, or
 * SIMH_DISCOVER_ALTAIR.
 */
void simh_image_discover(uint8_t mode);
/** @brief Control mount changes during a RomWBW session.
 * @param locked True to freeze mounts while the guest runs or is paused.
 */
void simh_image_lock(bool locked);
#endif
#endif
