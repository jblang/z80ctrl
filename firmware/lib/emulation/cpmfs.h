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
 * @file cpmfs.h Shared CP/M-on-FatFs filesystem engine for legacy BDOS and CP/NET
 */

#ifndef EMULATION_CPMFS_H
#define EMULATION_CPMFS_H

#include <stdbool.h>
#include <stdint.h>

#include "ff.h"
#include "fcb.h"

#define CPMFS_MAX_DRIVES 8
#define CPMFS_ROOT_MAX 40
#define CPMFS_PATH_MAX (CPMFS_ROOT_MAX + 14)

/* BDOS / CP/M return codes */
enum {
    CPMFS_OK = 0,
    CPMFS_EOF = 1,
    CPMFS_DISK_FULL = 2,
    CPMFS_UNWRITTEN_EXTENT = 4,
    CPMFS_RECORD_RANGE = 6,
    CPMFS_ERROR = 0xff
};

/* Logical geometry describing how FatFs files map to CP/M extents, ALV, and DPB. */
typedef struct {
    uint16_t block_size;      /* bytes per allocation block (2048, 4096, or 8192) */
    uint8_t  records_per_blk; /* block_size / 128 (16, 32, or 64) */
    uint16_t total_blocks;    /* DSM + 1 */
    uint16_t dir_blocks;      /* reserved directory blocks */
    uint16_t alv_bytes;       /* total_blocks / 8 */
} cpmfs_geom_t;

extern const cpmfs_geom_t cpmfs_geom_2k;
extern const cpmfs_geom_t cpmfs_geom_4k;
extern const cpmfs_geom_t cpmfs_geom_8k;

typedef struct {
    char root[CPMFS_ROOT_MAX];
    bool mounted;
    bool readonly;
} cpmfs_drive_t;

typedef bool (*cpmfs_cluster_guard_t)(DWORD sclust);
void cpmfs_set_cluster_guard(cpmfs_cluster_guard_t guard);

/* Mount table management (drives 0..CPMFS_MAX_DRIVES-1, i.e. A:..H:) */
bool cpmfs_normalize_root(char out[CPMFS_ROOT_MAX], const char* raw);
bool cpmfs_mount(uint8_t drive, const char* root, bool readonly);
void cpmfs_unmount(uint8_t drive);
void cpmfs_unmount_all(void);
const cpmfs_drive_t* cpmfs_get_drive(uint8_t drive);
uint16_t cpmfs_login_vector(void);
uint16_t cpmfs_ro_vector(void);
bool cpmfs_set_ro(uint8_t drive, bool readonly);
void cpmfs_reset_ro_all(void);

/* Path building helper (root "." keeps bare 8.3 filename without "./") */
bool cpmfs_build_path(char out[CPMFS_PATH_MAX], const char* root, const char* fatname);

/* Shared file cache & search lifecycle */
FRESULT cpmfs_close_cache(void);
FRESULT cpmfs_close_search(void);
FRESULT cpmfs_close_all(void);

/* Core BDOS filesystem operations parameterized by root directory & geometry */
uint8_t cpmfs_open(const char* root, const cpmfs_geom_t* geom, fcb_t* fcb,
                   bool make_new, bool drive_ro, FRESULT* out_fr);
uint8_t cpmfs_close(const char* root, const fcb_t* fcb, FRESULT* out_fr);
uint8_t cpmfs_search_first(const char* root, const cpmfs_geom_t* geom,
                           const fcb_t* fcb, dir_t* out_entry, FRESULT* out_fr);
uint8_t cpmfs_search_next(const cpmfs_geom_t* geom, dir_t* out_entry, FRESULT* out_fr);
uint8_t cpmfs_read(const char* root, const cpmfs_geom_t* geom, fcb_t* fcb,
                   bool random_io, uint8_t rec_buf[RECSIZ], FRESULT* out_fr);
uint8_t cpmfs_write(const char* root, const cpmfs_geom_t* geom, fcb_t* fcb,
                    bool random_io, const uint8_t rec_buf[RECSIZ], FRESULT* out_fr);
uint8_t cpmfs_delete(const char* root, const fcb_t* fcb, FRESULT* out_fr);
uint8_t cpmfs_rename(const char* root, const fcb_t* fcb, FRESULT* out_fr);
uint8_t cpmfs_set_attrib(const char* root, const fcb_t* fcb, FRESULT* out_fr);
uint8_t cpmfs_file_size(const char* root, fcb_t* fcb, FRESULT* out_fr);
void    cpmfs_rand_record(fcb_t* fcb);

/* Allocation vector & CP/M 3 helpers */
FRESULT cpmfs_count_used_blocks(const char* root, const cpmfs_geom_t* geom, uint16_t* out_used);
void    cpmfs_fill_alv_bytes(uint16_t* used_rem, uint8_t* buf, uint16_t len);
FRESULT cpmfs_alloc_vector(const char* root, const cpmfs_geom_t* geom,
                           uint8_t* alv_buf, uint16_t alv_len);
uint8_t cpmfs_truncate(const char* root, const cpmfs_geom_t* geom, fcb_t* fcb, FRESULT* out_fr);
FRESULT cpmfs_free_space(const char* root, const cpmfs_geom_t* geom, uint32_t* out_records);
FRESULT cpmfs_sync(const char* root);
uint8_t cpmfs_file_datetime(const char* root, const fcb_t* fcb,
                            cpm_stamp_t* out_access, cpm_stamp_t* out_update,
                            FRESULT* out_fr);

#endif
