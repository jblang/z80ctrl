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
#include "emulation_config.h"

/** @brief Shared image slots numbered 0 through 7. */
#define DISKIMG_NUM_DRIVES 8
/** @brief Bytes in one raw 137-byte floppy sector. */
#define DISKIMG_RAW137_SIZE 137u
/** @brief Sectors in one raw AltairZ80 or original Altair track. */
#define DISKIMG_RAW137_SPT 32u
/** @brief Maximum tracks addressable by the 88-DISK controller. */
#define DISKIMG_RAW137_TRACKS 254u
/** @brief Exact byte length of a 77-track raw 137-byte floppy image. */
#define DISKIMG_RAW137_77_BYTES (77UL * DISKIMG_RAW137_SPT * DISKIMG_RAW137_SIZE)
/** @brief Exact byte length of a 254-track raw 137-byte floppy image. */
#define DISKIMG_RAW137_254_BYTES ((uint32_t)DISKIMG_RAW137_TRACKS * DISKIMG_RAW137_SPT * DISKIMG_RAW137_SIZE)
/** @brief Bytes in one raw block DMA transfer. */
#define DISKIMG_BLOCK_SIZE 512u
/** @brief Exclusive LBA ceiling for 512-byte offsets in the FAT file. */
#define DISKIMG_MAX_BLOCKS 0x00800000UL

/** @brief No image format assigned. */
#define DISKIMG_FMT_UNKNOWN 0
/** @brief Raw 137-byte sectors with the AltairZ80 image signature. */
#define DISKIMG_FMT_SIMH 1
/** @brief Raw 137-byte sectors without the AltairZ80 image signature. */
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
/** @brief Discover a numbered block image quietly and refresh it at the next disk init. */
#define DISKIMG_MNT_AUTO (1 << 1)
#if FEAT_SIMH_HDSK_ALTAIR
/** @brief Select standard AltairZ80 128-byte HDSK geometry. */
#define DISKIMG_MNT_SIMH (1 << 2)
#endif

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
#if FEAT_ROMWBW
    uint32_t blocks; /**< Usable 512-byte block count. */
#endif
    uint8_t mounted; /**< Whether the slot owns an open image. */
    uint8_t format; /**< Detected DISKIMG_FMT_* layout. */
#if FEAT_ROMWBW
    uint8_t media_id; /**< RomWBW media ID returned for block images. */
    uint8_t dev_attr; /**< RomWBW attributes for the block device. */
    uint8_t spt; /**< RomWBW sectors per track for the block geometry. */
#endif
    uint8_t readonly; /**< Whether the file was opened read-only. */
#if FEAT_SIMH_HDSK_ALTAIR
    bool hdsk_simh; /**< Explicit AltairZ80 HDSK geometry. */
#endif
#if FEAT_ROMWBW
    uint8_t automatic; /**< Whether disk initialization refreshes this numbered image. */
#endif
} diskimg_slot_t;

/** @brief Test whether a mounted slot provides 512-byte blocks.
 * @param slot Slot returned by diskimg_get(), possibly NULL.
 * @return True for a mounted block hard disk or floppy.
 */
static inline bool diskimg_is_block(const diskimg_slot_t* slot)
{
    return slot && slot->mounted &&
        (slot->format == DISKIMG_FMT_RAW512_HD || slot->format == DISKIMG_FMT_RAW512_FD);
}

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
/** @brief Check whether an open file belongs to a mounted disk image.
 * @param file Open FAT handle to check.
 * @return True for a mounted image, including an image with no allocated cluster.
 */
bool diskimg_has_file(const FIL* file);

/** @brief Flush and close the image before clearing the slot.
 * @param unit Slot to unmount.
 * @return FR_OK for success or an empty slot, FR_INVALID_PARAMETER for an
 * invalid unit, or the flush/close error. Errors leave the slot registered.
 */
FRESULT diskimg_unmount(uint8_t unit);
/** @brief Flush pending floppy data (if requested) and sync modified writable images.
 * @param flush_floppy True to commit any pending partial Altair sector write
 * before syncing; false to preserve an in-progress sector write while syncing
 * already-written data.
 */
void diskimg_sync_all(bool flush_floppy);
/** @brief Replace a slot's image and detect its layout.
 * First unmounts the old image. A failed flush or close aborts replacement.
 * Opens existing images of recognized fixed sizes only and never creates files.
 * Rejects other image and native FAT handles and closes matching CP/M cache entries.
 * Access falls back to read-only if a read/write open is denied.
 * @param unit Slot number, 0 through 7.
 * @param filename Image path on FAT.
 * @param flags DISKIMG_MNT_* tracking options.
 * @return One for a mounted image, or zero on failure. With FEAT_SIMH_FLOPPY disabled,
 * only existing raw block images can be mounted.
 */
uint8_t diskimg_mount(uint8_t unit, const char* filename, uint8_t flags);
/** @brief Refresh /ROMWBW/HD0.IMG through HD7.IMG, preserving manual mounts.
 * @return Bit mask of mounted block images, with bit zero for unit zero.
 */
uint8_t diskimg_init(void);

#if FEAT_SIMH_FLOPPY
/** @brief Read up to 137 bytes from a raw sector.
 * @param unit Mounted raw-sector image.
 * @param track Zero-based track number.
 * @param sector Zero-based sector within the track.
 * @param[out] buf Destination for 137 bytes.
 * @param[out] br FatFs byte count on a read. A short read at EOF can return FR_OK.
 * @return FatFs seek or read result. At or beyond EOF, return FR_OK with
 * zero bytes without extending the image.
 */
FRESULT diskimg_read_raw137(uint8_t unit, uint8_t track, uint8_t sector, uint8_t* buf, UINT* br);
/** @brief Check write permission before accepting any bytes from the controller.
 * @param slot Mounted image.
 * @param track Zero-based track number.
 * @param sector Zero-based sector within the track.
 * @return True for writable media when the entire sector fits within the fixed image size.
 */
bool diskimg_can_write_raw137(const diskimg_slot_t* slot, uint8_t track, uint8_t sector);
/** @brief Write one raw sector through the open FatFs image without extending EOF.
 * @param unit Mounted writable raw-sector image.
 * @param track Zero-based track number.
 * @param sector Zero-based sector within the track.
 * @param buf Source containing 137 bytes.
 * @param[out] bw FatFs byte count if a write is attempted.
 * @return FatFs result, including FR_DENIED for a short write, read-only
 * medium, or a sector past EOF.
 */
FRESULT diskimg_write_raw137(uint8_t unit, uint8_t track, uint8_t sector, const uint8_t* buf, UINT* bw);
#endif

#if FEAT_SIMH_HDSK
/** @brief HDSK logical record and fixed raw image size. */
#define DISKIMG_HDSK_SIZE 128u
#define DISKIMG_HDSK_BYTES (8388608UL)
#define DISKIMG_HDSK_ROMWBW_TRACKS 8192u

/** @brief Check whether a mounted hard disk has an HDSK geometry. */
static inline bool diskimg_is_hdsk(const diskimg_slot_t* slot)
{
    return slot && slot->mounted && slot->format == DISKIMG_FMT_RAW512_HD;
}

#endif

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
