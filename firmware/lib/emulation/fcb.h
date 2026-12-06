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
 * @file fcb.h CP/M FCB and directory entry structures and helpers
 */

#ifndef EMULATION_FCB_H
#define EMULATION_FCB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// CP/M constants
#define RECSIZ 128L // # of bytes in a record (rc)
#define RECCNT 128L // Max # of records in an extent
#define EXTSIZ (RECSIZ * RECCNT) // # of bytes in an extent (ex)
#define EXTCNT 32L // Max # of extents in a module
#define MODSIZ (EXTSIZ * EXTCNT) // # of bytes in a module (s2)
#define MODCNT 16L // Max # of modules in a file
#define FILE_LIMIT (MODSIZ * MODCNT)
#define ALLOC_BLOCK_SIZE (16 * RECSIZ) // The guest DPB uses 2 KiB blocks.
#define DIRECTORY_BLOCKS 16
#define ALLOC_BLOCKS (FILE_LIMIT / ALLOC_BLOCK_SIZE)
#define ALLOC_VECTOR_BYTES (ALLOC_BLOCKS / 8)
#define FCB_SEQ_SIZE offsetof(fcb_t, r0)

// FCB layout
typedef struct {
    uint8_t dr;
    uint8_t fn[11];
    uint8_t ex;
    uint8_t s1;
    uint8_t s2;
    uint8_t rc;
    uint8_t al[16];
    uint8_t cr;
    uint8_t r0, r1, r2;
} fcb_t;

typedef struct {
    uint8_t uu;
    uint8_t fn[11];
    uint8_t ex;
    uint8_t s1;
    uint8_t s2;
    uint8_t rc;
    uint16_t al[8];
} dir_t;

typedef struct __attribute__((packed)) {
    uint16_t days; // 1 = 1978-01-01
    uint8_t hour;  // BCD 00..23
    uint8_t min;   // BCD 00..59
} cpm_stamp_t;

_Static_assert(sizeof(fcb_t) == 36 && sizeof(dir_t) == 32, "CP/M FCB and directory layouts");
_Static_assert(sizeof(cpm_stamp_t) == 4, "CP/M 3 timestamp layout");

bool fcb_fatname(char* fatname, const uint8_t* fcbname);
void fcb_setname(uint8_t* fcbname, const char* fatname);
void fcb_setdrivename(uint8_t* drive, uint8_t* filename, char* arg);
uint8_t fcb_match(const uint8_t* mask, const uint8_t* fcbname);
uint8_t fcb_to_bcd(uint8_t val);
uint16_t fcb_cpm_days(uint16_t year, uint8_t month, uint8_t day);
void fcb_fat_to_cpm_stamp(uint16_t fdate, uint16_t ftime, cpm_stamp_t* stamp);
void fcb_dump(const fcb_t* f);
void dir_dump(const dir_t* d);

static inline uint32_t fcb_randoffset(const fcb_t* f)
{
    return (((uint32_t)f->r2 << 16) | ((uint32_t)f->r1 << 8) | f->r0) * RECSIZ;
}

static inline uint32_t fcb_seqoffset(const fcb_t* f)
{
    return (f->s2 & 0x3f) * MODSIZ + (f->ex & 0x1f) * EXTSIZ + f->cr * RECSIZ;
}

static inline void fcb_setseq(fcb_t* f, uint32_t offset)
{
    f->cr = (offset / RECSIZ) % RECCNT;
    f->ex = (offset / EXTSIZ) % EXTCNT;
    f->s2 = offset / MODSIZ;
}

static inline void fcb_setrand(fcb_t* f, uint32_t record)
{
    f->r0 = record & 0xff;
    f->r1 = (record >> 8) & 0xff;
    f->r2 = (record >> 16) & 0xff;
}

static inline uint32_t record_count(uint32_t bytes)
{
    return bytes / RECSIZ + (bytes % RECSIZ != 0);
}

#endif
