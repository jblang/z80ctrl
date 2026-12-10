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
 * @brief Shared CP/M-on-FatFs filesystem engine for legacy BDOS and CP/NET.
 *
 * Both adapters share one cached file and one directory-search cursor.
 *
 * - The adapter resolves the drive root and enforces user and drive restrictions.
 * - The engine honors read-only opens and translates FCB operations into FAT I/O.
 * - Record transfers use 128-byte AVR buffers supplied by the adapter.
 * - A new search replaces the previous cursor. cpmfs_close_all() releases
 *   both file and search state.
 *
 * Operations report CP/M status to the guest. Optional FatFs results aid
 * diagnostics, but EOF and record-range outcomes can still report FR_OK.
 */

#ifndef EMULATION_CPMFS_H
/** @brief Include guard for the shared CP/M filesystem engine. */
#define EMULATION_CPMFS_H

#include <stdbool.h>
#include <stdint.h>

#include "ff.h"
#include "fcb.h"

/** @brief Capacity of the drive root path, including the terminating NUL. */
#define CPMFS_ROOT_MAX 40
/** @brief Capacity of a complete FAT path with an 8.3 filename appended. */
#define CPMFS_PATH_MAX (CPMFS_ROOT_MAX + 14)

/** @brief CP/M status codes returned by record and filesystem operations. */
enum {
    CPMFS_OK = 0, /**< Operation completed. */
    CPMFS_EOF = 1, /**< Read reached the end of file. */
    CPMFS_DISK_FULL = 2, /**< Sequential write exceeded the supported file range. */
    CPMFS_UNWRITTEN_EXTENT = 4, /**< Random read selected an extent beyond the last written extent. */
    CPMFS_RECORD_RANGE = 6, /**< Random record is outside the supported file range. */
    CPMFS_ERROR = 0xff /**< Generic operation error or no matching entry. */
};

/** @brief CP/M function numbers shared by the BDOS and CP/NET adapters. */
enum {
    P_TERMCPM    = 0, /**< Terminate the current program. */
    C_READ       = 1, /**< Read one console character. */
    C_WRITE      = 2, /**< Write one console character. */
    A_READ       = 3, /**< Read from the auxiliary device. */
    A_WRITE      = 4, /**< Write to the auxiliary device. */
    L_WRITE      = 5, /**< Write to the list device. */
    C_RAWIO      = 6, /**< Perform direct console I/O. */
    C_GETIOB     = 7, /**< Read the I/O byte. */
    C_SETIOB     = 8, /**< Set the I/O byte. */
    C_WRITESTR   = 9, /**< Write a CP/M console string. */
    C_READSTR    = 10, /**< Read a buffered console line. */
    C_STAT       = 11, /**< Query console input readiness. */
    S_BDOSVER    = 12, /**< Query the BDOS version. */
    DRV_ALLRESET = 13, /**< Reset disk state for all drives. */
    DRV_SET      = 14, /**< Select a logical drive. */
    F_OPEN       = 15, /**< Open the file described by an FCB. */
    F_CLOSE      = 16, /**< Close the file described by an FCB. */
    F_SFIRST     = 17, /**< Start a directory search. */
    F_SNEXT      = 18, /**< Continue a directory search. */
    F_DELETE     = 19, /**< Delete files matching an FCB pattern. */
    F_READ       = 20, /**< Read a sequential 128-byte record. */
    F_WRITE      = 21, /**< Write a sequential 128-byte record. */
    F_MAKE       = 22, /**< Create the file described by an FCB. */
    F_RENAME     = 23, /**< Rename a file using the destination encoded in the FCB. */
    DRV_LOGINVEC = 24, /**< Return the logged-in drive vector. */
    DRV_GET      = 25, /**< Return the current drive. */
    F_DMAOFF     = 26, /**< Set the guest DMA buffer address. */
    DRV_ALLOCVEC = 27, /**< Return the allocation vector. */
    DRV_SETRO    = 28, /**< Set the selected drive read-only. */
    DRV_ROVEC    = 29, /**< Return the read-only drive vector. */
    F_ATTRIB     = 30, /**< Set file attributes from the FCB. */
    DRV_DPB      = 31, /**< Return the disk parameter block. */
    F_USERNUM    = 32, /**< Read or change the current CP/M user. */
    F_READRAND   = 33, /**< Read a record by its random record number. */
    F_WRITERAND  = 34, /**< Write a record by its random record number. */
    F_SIZE       = 35, /**< Return file size as a record count in the random record fields. */
    F_RANDREC    = 36, /**< Copy the sequential position into the random record fields. */
    DRV_RESET    = 37, /**< Reset selected drives. */
    DRV_ACCESS   = 38, /**< Acknowledge the CP/M 3 drive access request. */
    DRV_FREE     = 39, /**< Acknowledge the CP/M 3 drive release request. */
    F_WRITEZF    = 40, /**< Write a random record with zero-filled gaps. */
    F_LOCK       = 42, /**< Acknowledge the CP/NET record lock request. */
    F_UNLOCK     = 43, /**< Acknowledge the CP/NET record unlock request. */
    DRV_SPACE    = 46, /**< Report free space in 128-byte records. */
    F_FLUSH      = 48, /**< Flush the cached file. */
    F_FREEBLK    = 98, /**< Release cached file state. */
    F_TRUNC      = 99, /**< Truncate at the FCB random record position. */
    F_DIRLBL     = 101, /**< Return directory label information supported by the server. */
    F_TIMEDATE   = 102, /**< Return file date and time information in the FCB. */
    S_GETTIME    = 105, /**< Return CP/M 3 server time. */
    F_SETDEFCON  = 106, /**< Acknowledge setting the default console. */
};

/* Fixed 8 MiB / 8 KiB block geometry (matching bdos.asm and CP/NET DPB) */
/** @brief Shift from block indices to byte offsets in the 8 KiB geometry. */
#define CPMFS_BLOCK_SHIFT     13u
/** @brief Bytes in a virtual CP/M allocation block. */
#define CPMFS_BLOCK_SIZE      (1u << CPMFS_BLOCK_SHIFT)
/** @brief Shift from block counts to 128-byte record counts. */
#define CPMFS_REC_SHIFT       6u
/** @brief CP/M records per allocation block. */
#define CPMFS_RECORDS_PER_BLK (1u << CPMFS_REC_SHIFT)
/** @brief Total virtual allocation blocks, including the directory. */
#define CPMFS_TOTAL_BLOCKS    1024u
/** @brief Blocks reserved for the virtual directory. */
#define CPMFS_DIR_BLOCKS      4u
/** @brief Size in bytes of the synthesized allocation vector. */
#define CPMFS_ALV_BYTES       (CPMFS_TOTAL_BLOCKS / 8u)

/* Shared file cache & search lifecycle */
/** @brief Close the cached FatFs file.
 * A successful close or an invalid FatFs object invalidates the cache. Other close errors
 * retain it for a retry.
 * @return FatFs result, or FR_OK with no cached file.
 */
FRESULT cpmfs_close_cache(void);
/** @brief End the shared search and close its directory cursor.
 * @return FatFs close status, or FR_OK when no search is open.
 */
FRESULT cpmfs_close_search(void);
/** @brief Attempt to close both the cached file and the directory search.
 * @return The first error, or FR_OK.
 */
FRESULT cpmfs_close_all(void);

/* Core BDOS filesystem operations parameterized by root directory */
/** @brief Execute an FCB operation against the selected drive's FAT directory.
 * Follow the adapter responsibilities in the file overview.
 * @param op CP/M file function number.
 * @param root FAT drive root. NULL, empty, or a dot selects the current directory.
 * @param[in,out] fcb File name, positions, and results for the requested operation.
 * @param drive_ro Effective write protection, used when opening an existing file.
 * @param rec_buf AVR buffer of at least 128 bytes for a record read or write. Other
 * operations ignore it.
 * @param[out] out_fr Optional FatFs result for diagnostics.
 * @return CP/M result code. EOF and record-range outcomes may leave the FatFs result at
 * FR_OK.
 */
uint8_t cpmfs_fcb_op(uint8_t op, const char* root, fcb_t* fcb, bool drive_ro,
                     uint8_t* rec_buf, FRESULT* out_fr);
/** @brief Replace the active directory search and return its first extent.
 * @param root FAT directory to search, or NULL for the current directory.
 * @param fcb File pattern and extent selector. A question mark as the drive selects all
 * files and extents.
 * @param[out] out_entry First matching directory entry.
 * @param[out] out_fr Optional FatFs result. FR_NO_FILE indicates exhaustion.
 * @return CPMFS_OK for a match, otherwise CPMFS_ERROR.
 */
uint8_t cpmfs_search_first(const char* root, const fcb_t* fcb, dir_t* out_entry,
                           FRESULT* out_fr);
/** @brief Return the next extent from the shared search.
 * @param[out] out_entry Next matching directory entry.
 * @param[out] out_fr Optional FatFs result. FR_NO_FILE indicates exhaustion.
 * @return CPMFS_OK for a match, otherwise CPMFS_ERROR.
 */
uint8_t cpmfs_search_next(dir_t* out_entry, FRESULT* out_fr);

/* Allocation vector & CP/M 3 helpers */
/** @brief Count allocated virtual blocks, including the directory reservation.
 * @param root FAT directory representing the drive.
 * @param[out] out_used Used blocks, capped at the virtual capacity. An error reports the
 * drive full.
 * @return FatFs result from syncing the relevant file and scanning the directory.
 */
FRESULT cpmfs_count_used_blocks(const char* root, uint16_t* out_used);
/** @brief Generate part of the virtual allocation vector in drive block order.
 * @param[in,out] used_rem Remaining used blocks. Decremented as bits are emitted.
 * @param[out] buf Destination for len bytes of the vector.
 * @param len Number of bytes to generate.
 */
void    cpmfs_fill_alv_bytes(uint16_t* used_rem, uint8_t* buf, uint16_t len);
/** @brief Report free capacity in 128-byte records.
 * @param root FAT directory representing the drive.
 * @param[out] out_records Virtual free records, limited by available FAT space when known.
 * @return FatFs result of the virtual block count.
 */
FRESULT cpmfs_free_space(const char* root, uint32_t* out_records);
/** @brief Sync the cached file if its path belongs to the requested drive.
 * @param root Drive root to match, or NULL to sync any current file.
 * @return FatFs result, or FR_OK if there is no matching cached file.
 */
FRESULT cpmfs_sync(const char* root);

#endif
