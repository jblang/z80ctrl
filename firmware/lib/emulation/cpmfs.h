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
 * Both clients share the file cache and directory cursor.
 *
 * - The adapter resolves the drive root and enforces user and drive restrictions.
 * - The engine honors read-only opens and translates FCB operations into FAT I/O.
 * - Record transfers use 128-byte AVR buffers supplied by the adapter.
 * - Starting a search replaces the previous cursor. cpmfs_close_all() releases
 *   cached files and the cursor.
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

#include "emulation_config.h"

/** @brief Capacity of the drive root path, including the terminating NUL. */
#define CPMFS_ROOT_MAX 40
/** @brief Largest supported user number accepted by standalone ZSDOS. */
#define CPMFS_MAX_USER 31
/** @brief Capacity of a complete FAT path with an 8.3 filename appended. */
#define CPMFS_PATH_MAX (CPMFS_ROOT_MAX + sizeof "/12345678.123" - 1)

/** @brief CP/M status codes returned by record and filesystem operations. */
enum {
    CPMFS_OK = 0, /**< Operation completed. */
    CPMFS_EOF = 1, /**< Read reached the end of file. */
    CPMFS_DISK_FULL = 2, /**< A write exhausted FAT space or a sequential write exceeded the file range. */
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
    F_TIMEDATE   = 102, /**< CP/M 3 file timestamp request (unsupported on FAT exports). */
    S_GETTIME    = 105, /**< Return CP/M 3 server time. */
};

/* Fixed 8 MiB / 8 KiB block geometry (matching zsdos.asm and CP/NET DPB) */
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
/** @brief Fixed first allocation-vector byte, reserving the four directory blocks. */
#define CPMFS_ALV_FIRST_BYTE (0xffu << (8u - CPMFS_DIR_BLOCKS) & 0xffu)
/** @brief Fixed function 46 reply in 128-byte records. */
#define CPMFS_FREE_RECORDS ((uint32_t)(CPMFS_TOTAL_BLOCKS - CPMFS_DIR_BLOCKS) << CPMFS_REC_SHIFT)
/** @brief Logical extents represented by each physical directory entry. */
#define CPMFS_EXTENTS_PER_ENTRY 4u
/** @brief Number of available physical directory entries. */
#define CPMFS_DIR_ENTRIES 1024u
/** @brief File slots visible in CP/M 3 directory sectors after the label. */
#define CPMFS_FILE_ENTRIES (CPMFS_DIR_ENTRIES - 1u)
/** @brief Size in bytes of the synthesized allocation vector. */
#define CPMFS_ALV_BYTES       (CPMFS_TOTAL_BLOCKS / 8u)

/* Shared file cache & search lifecycle */
/** @brief Close the cached FatFs files.
 * A successful close or an invalid FatFs object invalidates the cache. Other close errors
 * retain it for a retry.
 * @return FatFs result, or FR_OK with no cached file.
 */
FRESULT cpmfs_close_cache(void);
/** @brief Close cached files and an active directory search in a drive directory.
 * @param root Drive root to match, or NULL to close all cached files.
 * @return First FatFs close error, or FR_OK.
 */
FRESULT cpmfs_close_root(const char* root);
/** @brief Close a cached file by FAT identity.
 * @param file Open FatFs object used to identify the file.
 * @param writers_only True to close only a slot with write access.
 * @return FatFs close result, or FR_OK if no eligible slot exists.
 */
FRESULT cpmfs_close_file(const FIL* file, bool writers_only);
/** @brief Invalidate buffered directory entries after external changes. */
void cpmfs_invalidate(void);
/** @brief End the current search and discard its buffered matches.
 * @return FatFs close status, or FR_OK when no search is open.
 */
FRESULT cpmfs_close_search(void);
/** @brief Attempt to close all cached files and the directory cursor.
 * @return The first error, or FR_OK.
 */
FRESULT cpmfs_close_all(void);

/* Core BDOS filesystem operations parameterized by root directory */
/** @brief Record direction and positioning bits shared with the BDOS decoder. */
enum {
    CPMFS_SEQ_READ = 0, /**< Read and advance sequentially. */
    CPMFS_SEQ_WRITE = 1, /**< Write and advance sequentially. */
    CPMFS_RANDOM_READ = 2, /**< Read at the random record number. */
    CPMFS_RANDOM_WRITE = CPMFS_RANDOM_READ | CPMFS_SEQ_WRITE /**< Write at the random record number. */
};
/** @brief Transfer a single record on a resolved drive with the requested access.
 * @param root Drive directory, or NULL for the current directory.
 * @param user CP/M user number.
 * @param fcb File name, extent and record position.
 * @param mode Sequential or random read or write. The caller enforces drive protection.
 * @param buffer Source or destination for 128 bytes.
 * @param[out] out_fr Optional FatFs result, FR_OK for logical EOF or range errors.
 * @return CP/M record status.
 */
uint8_t cpmfs_transfer_record(const char* root, uint8_t user, fcb_t* fcb, uint8_t mode,
                              uint8_t buffer[RECSIZ], FRESULT* out_fr);
/** @brief Create, close, delete, rename, set attributes, size, or truncate a file.
 * The mailbox checks drive write protection before dispatching mutations.
 * @param op CP/M file function number.
 * @param root FAT drive directory, or NULL for the current directory.
 * @param user CP/M user number.
 * @param fcb File name and operation-specific parameters and result fields.
 * @param[out] out_fr Optional FatFs result.
 * @return CP/M status for the selected operation.
 */
uint8_t cpmfs_metadata(uint8_t op, const char* root, uint8_t user, fcb_t* fcb,
                       FRESULT* out_fr);
/** @brief Open a file and optionally return its last-record byte count.
 * @param root FAT drive root. NULL, empty, or a dot selects the current directory.
 * @param user Requested user number from zero through CPMFS_MAX_USER.
 * @param[in,out] fcb Exact name or wildcard selector, updated with file attributes and extent.
 * @param drive_ro True to open the file read-only.
 * @param[out] byte_count Optional file length modulo 128, written on success.
 * @return FR_OK or a validation or FatFs error.
 */
FRESULT cpmfs_user_open(const char* root, uint8_t user, fcb_t* fcb, bool drive_ro,
                        uint8_t* byte_count);
#if FEAT_CPNET_FAT_CPM3
/** @brief Adjust the CP/M 3 last record without changing the record count.
 * @param root FAT drive root. NULL, empty, or a dot selects the current directory.
 * @param user Requested user number from zero through CPMFS_MAX_USER.
 * @param name Eleven-byte exact FCB filename.
 * @param count Bytes in the last partial record, with zero indicating a full or empty record.
 * @return FR_OK or a validation, write, truncate, or sync error.
 */
FRESULT cpmfs_set_byte_count(const char* root, uint8_t user, const uint8_t* name,
                            uint8_t count);
#endif
/** @brief Set the FAT modification timestamp of a writable file.
 * @param root FAT drive root. NULL, empty, or a dot selects the current directory.
 * @param user Requested user number from zero through CPMFS_MAX_USER.
 * @param name Eleven-byte exact FCB filename.
 * @param date Packed FAT modification date.
 * @param time Packed FAT modification time.
 * @return FR_OK or a validation, conflict, close, or FatFs error.
 */
FRESULT cpmfs_set_mtime(const char* root, uint8_t user, const uint8_t* name,
                        uint16_t date, uint16_t time);
/** @brief Find an exact name or the first wildcard match in the drive directory.
 * @param root FAT drive root. NULL, empty, or a dot selects the current directory.
 * @param user Requested user number from zero through CPMFS_MAX_USER.
 * @param name Eleven-byte FCB filename or wildcard pattern.
 * @param[out] out Qualified FAT path of the match.
 * @param[out] info FAT directory metadata of the match.
 * @return FR_OK for a match, FR_NO_FILE if no entry matches, or a validation or FatFs error.
 */
FRESULT cpmfs_find_file(const char* root, uint8_t user, const uint8_t* name,
                       char out[CPMFS_PATH_MAX], FILINFO* info);
/** @brief Start a directory search and return its first match.
 * @param root FAT directory to search.
 * @param user CP/M user number, 0–31 for standalone or 0–15 for exports.
 * @param stamped Use the standalone directory format with a timestamp in slot three.
 * @param fcb Filename and extent selector.
 * @param[out] entry Optional copy of the matched entry.
 * @return FR_OK for a result, FR_NO_FILE at exhaustion, or a FatFs error.
 */
FRESULT cpmfs_search_begin(const char* root, uint8_t user, bool stamped,
                           const fcb_t* fcb, dir_t* entry);
/** @brief Continue a search, checking the user on single-user exports.
 * @param user Current CP/M user.
 * @param[out] entry Optional copy of the matched entry.
 * @return FR_OK for a result, FR_NO_FILE at exhaustion, or a FatFs error.
 */
FRESULT cpmfs_search_next(uint8_t user, dir_t* entry);
/** @brief Get the guest directory reply after a successful search.
 * @param[out] data Borrowed entry or sector, valid until the next search operation.
 * @param[out] bytes DMA length, zero when CP/M 3 already has this sector.
 * @return Guest slot number within the returned entry or sector.
 */
uint8_t cpmfs_search_result(const dir_t** data, uint8_t* bytes);
/** @brief Test for a dollar-prefixed submit file in the drive directory.
 * @param root FAT drive directory, or NULL for the current directory.
 * @param[out] present Whether a matching file exists, valid on success.
 * @return FR_OK or a FatFs directory error.
 */
FRESULT cpmfs_submit_present(const char* root, bool* present);
/** @brief Sync cached files whose paths belong to the requested drive.
 * @param root Drive root to match, or NULL to sync all cached files.
 * @return First FatFs sync error, or FR_OK.
 */
FRESULT cpmfs_sync(const char* root);

#endif
