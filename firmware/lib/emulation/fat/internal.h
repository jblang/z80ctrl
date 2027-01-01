/**
 * @file
 * @ingroup guest
 * @brief Native FAT request handlers and access checks.
 */
#pragma once

#include "fat.h"

/** @brief Close cached CP/M files and the directory cursor before a native change.
 * @return FR_OK when all handles were released, or the first failure.
 */
FRESULT fat_close_bdos(void);
/** @brief Check native access and invalidate cached CP/M state before a mutation.
 * @param path Target FAT path.
 * @param mode Guest open flags, or FA_WRITE for a path change.
 * @return FR_OK on success, otherwise a conflict or filesystem error.
 */
FRESULT fat_check_access(const char* path, uint8_t mode);

/** @brief Open a native file in the first free slot.
 * @param[in,out] mb Open flags on entry, handle and byte length on success.
 * @param path Guest filename copied into AVR memory.
 * @return FatFs status, including conflicts with other file users.
 */
FRESULT file_open(fat_mailbox_t* mb, const char* path);
/** @brief Apply a command to an open file and return its new position or size.
 * @param[in,out] mb File handle, command arguments and reply fields.
 * @param cmd Native file opcode from CLOSE through SYNC.
 * @return FatFs status, or FR_INVALID_OBJECT for an unused handle.
 */
FRESULT file_request(fat_mailbox_t* mb, uint8_t cmd);
/** @brief Release all native file handles.
 * @return First close error, or FR_OK.
 */
FRESULT file_close_all(void);
/** @brief Sync all open writable native file handles.
 * @return First sync error, or FR_OK.
 */
FRESULT file_sync_all(void);
/** @brief Discard all native file handles without flushing or closing. */
void file_drop_all(void);

/** @brief Start a directory scan in the first free slot.
 * @param[out] mb Receives the handle on success.
 * @param path Guest path, or an empty string for the current directory.
 * @return FatFs status or FR_TOO_MANY_OPEN_FILES when all slots are busy.
 */
FRESULT directory_open(fat_mailbox_t* mb, const char* path);
/** @brief Read the next directory entry or close a guest cursor.
 * @param[in,out] mb Directory handle, destination address and metadata reply.
 * @param cmd READDIR or CLOSEDIR.
 * @return FatFs status or a guest handle or buffer error.
 */
FRESULT directory_request(fat_mailbox_t* mb, uint8_t cmd);
/** @brief Fill native metadata fields and optionally copy the packed directory entry.
 * @param dst Guest destination address, or zero to omit the packed result.
 * @param fno FatFs information to encode.
 * @param[in,out] mb Mailbox receiving file size and attributes.
 * @return FR_OK or FR_INVALID_PARAMETER for a result that would wrap.
 */
FRESULT directory_write_stat(uint16_t dst, const FILINFO* fno, fat_mailbox_t* mb);
/** @brief Release every native directory handle at guest cleanup.
 * @return First close error, or FR_OK.
 */
FRESULT directory_close_all(void);
/** @brief Discard all native directory handles without closing. */
void directory_drop_all(void);

/** @brief Allocate scratch buffers for dispatch() so its frame stays compact.
 * @param[in,out] mb Guest path address and command fields, with result fields updated.
 * @param cmd Path-based FAT opcode.
 * @return FatFs result or a parameter error.
 */
FRESULT path_request(fat_mailbox_t* mb, uint8_t cmd);
