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

/* Shared CP/M BDOS function numbers used by bdos.c, cpmfs.c, and cpnet.c */
enum {
    P_TERMCPM    = 0,
    C_READ       = 1,
    C_WRITE      = 2,
    A_READ       = 3,
    A_WRITE      = 4,
    L_WRITE      = 5,
    C_RAWIO      = 6,
    C_GETIOB     = 7,
    C_SETIOB     = 8,
    C_WRITESTR   = 9,
    C_READSTR    = 10,
    C_STAT       = 11,
    S_BDOSVER    = 12,
    DRV_ALLRESET = 13,
    DRV_SET      = 14,
    F_OPEN       = 15,
    F_CLOSE      = 16,
    F_SFIRST     = 17,
    F_SNEXT      = 18,
    F_DELETE     = 19,
    F_READ       = 20,
    F_WRITE      = 21,
    F_MAKE       = 22,
    F_RENAME     = 23,
    DRV_LOGINVEC = 24,
    DRV_GET      = 25,
    F_DMAOFF     = 26,
    DRV_ALLOCVEC = 27,
    DRV_SETRO    = 28,
    DRV_ROVEC    = 29,
    F_ATTRIB     = 30,
    DRV_DPB      = 31,
    F_USERNUM    = 32,
    F_READRAND   = 33,
    F_WRITERAND  = 34,
    F_SIZE       = 35,
    F_RANDREC    = 36,
    DRV_RESET    = 37,
    DRV_ACCESS   = 38,
    DRV_FREE     = 39,
    F_WRITEZF    = 40,
    F_LOCK       = 42,
    F_UNLOCK     = 43,
    DRV_SPACE    = 46,
    F_FLUSH      = 48,
    F_FREEBLK    = 98,
    F_TRUNC      = 99,
    F_DIRLBL     = 101,
    F_TIMEDATE   = 102,
    S_GETTIME    = 105,
    F_SETDEFCON  = 106,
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

/* Shared file cache & search lifecycle */
FRESULT cpmfs_close_cache(void);
FRESULT cpmfs_close_search(void);
FRESULT cpmfs_close_all(void);

/* Core BDOS filesystem operations parameterized by root directory & geometry */
uint8_t cpmfs_fcb_op(uint8_t op, const char* root, const cpmfs_geom_t* geom,
                     fcb_t* fcb, bool drive_ro, uint8_t* rec_buf, FRESULT* out_fr);
uint8_t cpmfs_search_first(const char* root, const cpmfs_geom_t* geom,
                           const fcb_t* fcb, dir_t* out_entry, FRESULT* out_fr);
uint8_t cpmfs_search_next(const cpmfs_geom_t* geom, dir_t* out_entry, FRESULT* out_fr);

/* Allocation vector & CP/M 3 helpers */
FRESULT cpmfs_count_used_blocks(const char* root, const cpmfs_geom_t* geom, uint16_t* out_used);
void    cpmfs_fill_alv_bytes(uint16_t* used_rem, uint8_t* buf, uint16_t len);
FRESULT cpmfs_free_space(const char* root, const cpmfs_geom_t* geom, uint32_t* out_records);
FRESULT cpmfs_sync(const char* root);

#endif
