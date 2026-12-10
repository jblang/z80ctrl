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
 * @file diskimg.h
 * @ingroup guest
 * @brief Mounted disk images shared by block DMA and the Altair controller.
 *
 * The table owns eight slots and their FatFs files. Block I/O transfers
 * 512 bytes on raw block images. The Altair controller uses 137-byte sectors.
 */

#ifndef EMULATION_DISKIMG_H
/** @brief Include guard for mounted image support. */
#define EMULATION_DISKIMG_H

#include <stdbool.h>
#include <stdint.h>

#include "ff.h"

/** @brief Shared image slots numbered 0 through 7. */
#define DISKIMG_NUM_DRIVES 8
/** @brief Bytes in one raw Altair or SIMH sector. */
#define DISKIMG_RAW137_SIZE 137u
/** @brief Sectors in one raw Altair or SIMH track. */
#define DISKIMG_RAW137_SPT 32u
/** @brief Maximum tracks addressable by the 88-DISK controller. */
#define DISKIMG_RAW137_TRACKS 254u
/** @brief Bytes in one raw block DMA transfer. */
#define DISKIMG_BLOCK_SIZE 512u
/** @brief Exclusive LBA ceiling for 512-byte offsets in the FAT file. */
#define DISKIMG_MAX_BLOCKS 0x00800000UL

/** @brief Image format unavailable after a probe error. */
#define DISKIMG_FMT_UNKNOWN 0
/** @brief Raw 137-byte sectors with the SIMH signature. */
#define DISKIMG_FMT_SIMH 1
/** @brief Raw 137-byte sectors without the SIMH signature. */
#define DISKIMG_FMT_ALTAIR 2
/** @brief Raw 512-byte hard disk image. */
#define DISKIMG_FMT_RAW512_HD 3
/** @brief Raw 512-byte image with a recognized floppy geometry. */
#define DISKIMG_FMT_RAW512_FD 4

/* RomWBW HBIOS media IDs (hbios.inc MID_*) */
/** @brief RomWBW media ID for absent or unavailable block media. */
#define DISKIMG_MID_NONE 0
/** @brief RomWBW media ID for a hard disk. */
#define DISKIMG_MID_HD 4
/** @brief RomWBW media ID for a 720 KiB floppy. */
#define DISKIMG_MID_FD720 5
/** @brief RomWBW media ID for a 1.44 MB floppy. */
#define DISKIMG_MID_FD144 6
/** @brief RomWBW media ID for a 360 KiB floppy. */
#define DISKIMG_MID_FD360 7
/** @brief RomWBW media ID for a 1.2 MB floppy. */
#define DISKIMG_MID_FD120 8
/** @brief RomWBW media ID for a 1.11 MB floppy. */
#define DISKIMG_MID_FD111 9

/* Mount flags */
/** @brief Open read/write and create an empty image if missing. Takes precedence over READONLY. */
#define DISKIMG_MNT_CREATE (1 << 0)
/** @brief Open an existing image for reads only. */
#define DISKIMG_MNT_READONLY (1 << 1)
/** @brief Mark the slot for replacement when configuration reloads. */
#define DISKIMG_MNT_FROM_CFG (1 << 2)
/** @brief Suppress diagnostics from the initial open and image probe where supported. */
#define DISKIMG_MNT_QUIET (1 << 3)

/* Unified status codes shared with port 0x07 DMA (dma.h DMA_ST_*) */
/** @brief Completed image operation. */
#define DISKIMG_OK 0
/** @brief Flush, seek, transfer, or sync failed. */
#define DISKIMG_ERR_IO 1
/** @brief Block address is outside the supported image range. */
#define DISKIMG_ERR_RANGE 2
/** @brief Write rejected because the image was opened read-only. */
#define DISKIMG_ERR_RO 3
/** @brief Missing slot, missing image, or incompatible block format. */
#define DISKIMG_ERR_NOMEDIA 4

/** @brief Live state for one image slot. The table owns the file handle. */
typedef struct {
    FIL fp; /**< FatFs object for the mounted image. */
    uint32_t blocks; /**< Usable 512-byte block count. */
    uint8_t mounted; /**< Whether the slot owns an open image. */
    uint8_t format; /**< Detected DISKIMG_FMT_* layout. */
    uint8_t media_id; /**< RomWBW media ID returned for block images. */
    uint8_t dev_attr; /**< RomWBW attributes for the block device. */
    uint8_t spt; /**< RomWBW sectors per track for the block geometry. */
    uint8_t readonly; /**< Whether the file was opened read-only. */
    uint8_t from_cfg; /**< Whether configuration reload owns this mount. */
} diskimg_slot_t;

/** @brief Flush or invalidate controller state before shared file access.
 * @param unit Mounted unit whose cache is being flushed.
 * @return FatFs status. An error prevents the caller from proceeding.
 */
typedef FRESULT (*diskimg_flush_hook_t)(uint8_t unit);

/** Register the controller callback that writes a unit's dirty sector.
 * Unmount and block I/O call it before closing or seeking the shared file.
 * A flush error aborts the operation so the controller can retry.
 * @param hook Callback receiving a unit number, or NULL to clear the hook.
 */
void diskimg_set_flush_hook(diskimg_flush_hook_t hook);
/** @brief Borrow read-only metadata for an image slot.
 * @param unit Slot number, 0 through 7.
 * @return Table entry even if unmounted, or NULL for an invalid unit.
 */
const diskimg_slot_t* diskimg_get(uint8_t unit);
/** @brief Check whether a slot owns an open image.
 * @param unit Slot number.
 * @return One for a mounted slot, otherwise zero.
 */
uint8_t diskimg_is_mounted(uint8_t unit);
/** @brief Check whether a FatFs starting cluster belongs to a mounted image.
 * @param sclust Starting cluster. Zero indicates no cluster.
 * @return True if any mounted slot has that starting cluster.
 */
bool diskimg_is_cluster_mounted(DWORD sclust);
/** Check a path against mounted images by its FatFs starting cluster.
 * @param path File to probe.
 * @param out_sclust Optional result for the starting cluster, zero if unavailable.
 * @return FR_DENIED for a mounted image, FR_OK for an unmounted or missing
 * file, or the FatFs error from opening the path.
 */
FRESULT diskimg_probe_cluster(const char* path, DWORD* out_sclust);

/** @brief Flush and close the image before clearing the slot.
 * @param unit Slot to unmount.
 * @return FR_OK for success or an empty slot, FR_INVALID_PARAMETER for an
 * invalid unit, or the flush/close error. Errors leave the slot registered.
 */
FRESULT diskimg_unmount(uint8_t unit);
/** @brief Attempt to close every configuration-managed mount.
 * A slot whose flush or close fails remains mounted.
 */
void diskimg_unmount_cfg(void);
/** @brief Replace a slot's image and detect its layout.
 * First unmounts the old image. A failed flush or close aborts replacement.
 * With neither create nor read-only specified, access falls back to read-only
 * if the read/write open is denied.
 * @param unit Slot number, 0 through 7.
 * @param filename Image path on FAT.
 * @param flags DISKIMG_MNT_* open and tracking options.
 * @return One if an image was opened, even if its format is unknown, or zero on failure.
 */
uint8_t diskimg_mount(uint8_t unit, const char* filename, uint8_t flags);
/** @brief Reload /ROMWBW/DISKS.CFG while preserving manual mounts.
 * When the config file cannot be opened, try HD0.IMG through HD3.IMG in /ROMWBW for free slots.
 * @return Bit mask of mounted block images, with bit zero for unit zero.
 */
uint8_t diskimg_load_config(void);

/** @brief Read up to 137 bytes from a raw sector.
 * @param unit Mounted raw-sector image.
 * @param track Zero-based track number.
 * @param sector Zero-based sector within the track.
 * @param[out] buf Destination for 137 bytes.
 * @param[out] br FatFs byte count on a read. A short read at EOF can return FR_OK.
 * @return FatFs seek or read result.
 */
FRESULT diskimg_read_raw137(uint8_t unit, uint8_t track, uint8_t sector, uint8_t* buf, UINT* br);
/** @brief Write one raw sector through the open FatFs image.
 * @param unit Mounted writable raw-sector image.
 * @param track Zero-based track number.
 * @param sector Zero-based sector within the track.
 * @param buf Source containing 137 bytes.
 * @param[out] bw FatFs byte count if a write is attempted.
 * @return FatFs seek or write result, including FR_DENIED for a short write.
 */
FRESULT diskimg_write_raw137(uint8_t unit, uint8_t track, uint8_t sector, const uint8_t* buf, UINT* bw);

/** @brief Flush competing cached I/O and read a full 512-byte block.
 * @param unit Mounted raw block image.
 * @param lba Zero-based logical block address. Bit 31 is ignored.
 * @param[out] buf Destination for 512 bytes. An I/O error can leave a partial block.
 * @return DISKIMG_OK or a DISKIMG_ERR_* value.
 */
uint8_t diskimg_read_block(uint8_t unit, uint32_t lba, uint8_t* buf);
/** @brief Flush competing cached I/O, write a 512-byte block, and sync.
 * @param unit Mounted writable raw block image.
 * @param lba Zero-based logical block address. Bit 31 is ignored.
 * @param buf Source containing 512 bytes.
 * @return DISKIMG_OK or a DISKIMG_ERR_* value.
 */
uint8_t diskimg_write_block(uint8_t unit, uint32_t lba, const uint8_t* buf);

#endif
