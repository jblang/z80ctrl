/**
 * @file
 * @ingroup guest
 * @brief Internal BDOS launch, drive and file request interfaces.
 */
#pragma once

#include "bdos.h"
#include "fcb.h"

#if FEAT_CPM_FAT
/** @brief Capacity of the drive root path, including the terminating NUL. */
#define BDOS_ROOT_MAX 40
/** @brief Largest supported user number accepted by standalone ZSDOS. */
#define BDOS_MAX_USER 31
/** @brief Capacity of a complete FAT path with an 8.3 filename appended. */
#define BDOS_PATH_MAX (BDOS_ROOT_MAX + sizeof "/12345678.123" - 1)

/** @brief CP/M status codes returned by record and filesystem operations. */
enum {
    BDOS_OK = 0, /**< Operation completed. */
    BDOS_EOF = 1, /**< Read reached the end of file. */
    BDOS_DISK_FULL = 2, /**< A write exhausted FAT space or a sequential write exceeded the file range. */
    BDOS_UNWRITTEN_EXTENT = 4, /**< Random read selected an extent beyond the last written extent. */
    BDOS_RECORD_RANGE = 6, /**< Random record is outside the supported file range. */
    BDOS_ERROR = 0xff /**< Generic operation error or no matching entry. */
};

/** @brief Record direction and positioning bits shared with the BDOS decoder. */
enum {
    BDOS_SEQ_READ = 0, /**< Read and advance sequentially. */
    BDOS_SEQ_WRITE = 1, /**< Write and advance sequentially. */
    BDOS_RANDOM_READ = 2, /**< Read at the random record number. */
    BDOS_RANDOM_WRITE = BDOS_RANDOM_READ | BDOS_SEQ_WRITE /**< Write at the random record number. */
};

/** @brief Flags describing guest memory access and drive validation for a BDOS opcode. */
enum {
    BDOS_F_FCB = 1 << 4, /**< Read an FCB at the guest DE address before dispatch. */
    BDOS_F_WRITE = 1 << 2, /**< Reject the operation on a read-only drive. */
    BDOS_F_RAND = BDOS_RANDOM_READ, /**< Read all three random record bytes along with the sequential prefix. */
    BDOS_F_READ_RECORD = 1 << 3, /**< Copy a record to guest memory. */
    BDOS_F_WRITE_RECORD = BDOS_SEQ_WRITE, /**< Copy a record from guest memory. */
    BDOS_F_BOUND = 1 << 5 /**< Continue using the user area in an opened FCB. */
};

/** @brief Logical drive and FAT directory selected for a file request. */
typedef struct {
    const char* root; /**< Selected drive or read-only utility directory. */
    uint8_t number; /**< Zero-based guest drive. */
    bool readonly; /**< Effective protection for this request. */
} drive_t;

/* Launch and exported directories. */
bool launch_standalone(void);
const char* launch_root(void);
const char* share_drive_root(uint8_t drive);
uint8_t share_readonly_drives(void);

/* Drive selection, login and reset. */
void drive_init(void);
bool drive_select(drive_t* drive, bdos_mailbox_t* mb, const fcb_t* fcb, uint8_t flags);
uint16_t drive_request(const bdos_mailbox_t* mb);

/* Diagnostics and status translation. */
#if FEAT_DEBUG_BDOS
void error_log(const char* message, const bdos_mailbox_t* mb, const fcb_t* fcb);
#endif
uint8_t error_result(const bdos_mailbox_t* mb, const fcb_t* fcb, FRESULT fr);
uint16_t error_file(const char* root, const bdos_mailbox_t* mb, const fcb_t* fcb,
                    uint8_t flags, uint8_t st, FRESULT fr);

/* File metadata and directory changes. */
uint16_t metadata_request(const char* root, bool drive_ro, const bdos_mailbox_t* mb,
                          fcb_t* fcb, uint8_t flags);
FRESULT metadata_open(const char* root, uint8_t user, fcb_t* fcb, bool drive_ro,
                      uint8_t* byte_count);
uint8_t metadata_apply(uint8_t op, const char* root, uint8_t user, fcb_t* fcb,
                       FRESULT* out_fr);
FRESULT mutate_set_mtime(const char* root, uint8_t user, const uint8_t* name,
                         uint16_t date, uint16_t time);
FRESULT mutate_files(const char* root, uint8_t op, const fcb_t* fcb);

/* Record transfers and length changes. */
uint16_t record_request(const char* root, const bdos_mailbox_t* mb, fcb_t* fcb, uint8_t flags);
uint8_t record_transfer(const char* root, uint8_t user, fcb_t* fcb, uint8_t mode,
                        uint8_t buffer[RECSIZ], FRESULT* out_fr);
#if FEAT_CPNET_FAT
uint8_t record_truncate(const char* root, fcb_t* fcb, FRESULT* fr);
FRESULT record_set_byte_count(const char* root, uint8_t user, const uint8_t* name,
                              uint8_t count);
#endif

/* Directory searches. */
uint16_t search_request(const drive_t* drive, bdos_mailbox_t* mb, const fcb_t* fcb);
void search_forget_drive(void);
void search_drop(void);
FRESULT search_close_drive(uint8_t drive);
FRESULT search_close_root(const char* root);
FRESULT search_close_path(const char* path);
FRESULT search_close(void);
FRESULT search_begin(const char* root, uint8_t user, bool stamped,
                     const fcb_t* fcb);
FRESULT search_next(uint8_t user);
uint8_t search_result(const dir_t** data, uint8_t* bytes);

/* File cache. */
/** @brief File object and the context needed to reuse its path safely. */
typedef struct {
    FIL file; /**< Cached FatFs object. */
    DWORD cdir; /**< FAT working directory cluster at open time. */
    uint8_t fn[11]; /**< Canonical uppercase 7-bit CP/M filename. */
    uint8_t dir_len; /**< Directory prefix length in path, or zero for the current directory. */
    bool valid; /**< Whether the slot owns an open object. */
    BYTE attr; /**< Cached FAT directory attributes (with AM_ARC set after writes). */
    char path[BDOS_PATH_MAX]; /**< Qualified path used to open the file. */
} file_slot_t;

FRESULT cache_open(const char* path, uint8_t mode, bool fallback_ro, file_slot_t** out);
FRESULT cache_open_record(const char* root, const fcb_t* fcb, bool writing, file_slot_t** slot);
FRESULT cache_find_alias(const char* path, file_slot_t** out);
FRESULT cache_close_slot(file_slot_t* slot);
FRESULT cache_close_root(const char* root);
FRESULT cache_sync(const char* root);

/* Path validation and lookup in path.c. */
const char* path_root(const char* root);
size_t path_root_length(const char* root);
bool path_join(char* out, size_t capacity, const char* dir, const char* name);
bool path_in_drive(const char* path, const char* root);
bool path_valid_root_user(const char* root, uint8_t user);
FRESULT path_exact(const char* root, const uint8_t* name,
                   char path[BDOS_PATH_MAX]);
FRESULT path_resolve(const char* root, uint8_t user, const uint8_t* name,
                     char out[BDOS_PATH_MAX]);
bool path_wildcard(const uint8_t* name);
void path_too_long_error(const char* name);
bool path_representable(const FILINFO* info);
FRESULT path_next_exposed(DIR* dir, FILINFO* info, uint8_t name[11]);
FRESULT path_next_match(DIR* dir, const uint8_t* mask, FILINFO* info,
                        uint8_t name[11]);
FRESULT path_stat_file(const char* path, FILINFO* info);
FRESULT path_lookup_pattern(const char* root, const uint8_t* mask, FILINFO* info,
                            char path[BDOS_PATH_MAX]);
FRESULT path_find(const char* root, uint8_t user, const uint8_t* name,
                  char out[BDOS_PATH_MAX], FILINFO* info);
#endif
