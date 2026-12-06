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
 * @file z8cfat.h Handle-based native FatFs DMA interface on port 0x07
 */

#ifndef EMULATION_Z8CFAT_H
#define EMULATION_Z8CFAT_H

#include <stdbool.h>
#include <stdint.h>

#include "ff.h"

#define Z8CFAT_MAX_FILES 4
#define Z8CFAT_MAX_DIRS  2
#define Z8CFAT_PATH_MAX  64

enum {
    Z8C_CMD_FAT_OPEN     = 0x30,
    Z8C_CMD_FAT_CLOSE    = 0x31,
    Z8C_CMD_FAT_READ     = 0x32,
    Z8C_CMD_FAT_WRITE    = 0x33,
    Z8C_CMD_FAT_SEEK     = 0x34,
    Z8C_CMD_FAT_TRUNC    = 0x35,
    Z8C_CMD_FAT_SYNC     = 0x36,
    Z8C_CMD_FAT_STAT     = 0x37,
    Z8C_CMD_FAT_OPENDIR  = 0x38,
    Z8C_CMD_FAT_READDIR  = 0x39,
    Z8C_CMD_FAT_CLOSEDIR = 0x3A,
    Z8C_CMD_FAT_MKDIR    = 0x3B,
    Z8C_CMD_FAT_UNLINK   = 0x3C,
    Z8C_CMD_FAT_RENAME   = 0x3D,
    Z8C_CMD_FAT_CHDIR    = 0x3E,
    Z8C_CMD_FAT_GETCWD   = 0x3F,
    Z8C_CMD_FAT_CHMOD    = 0x40,
    Z8C_CMD_FAT_GETFREE  = 0x41,
};

typedef struct __attribute__((packed)) {
    uint8_t status;       /* +0: out: FRESULT (0 = FR_OK) */
    uint8_t handle;       /* +1: file/dir handle (0xFF = close all on CLOSE), or attr (CHMOD) */
    uint8_t flags;        /* +2: FA_* open mode (OPEN), attr mask (CHMOD), out fattrib (STAT/READDIR) */
    uint8_t reserved;     /* +3: 0 */
    uint16_t buf1;        /* +4..5: Z80 addr: path / data buffer / z8c_fat_stat_t / old_path */
    uint16_t buf2;        /* +6..7: byte count (READ/WRITE/GETCWD), stat_t addr (STAT), new_path (RENAME), out csize (GETFREE) */
    uint32_t ofs;         /* +8..11: byte offset (SEEK), out fptr/fsize/free KiB */
} z8c_fat_mailbox_t;

_Static_assert(sizeof(z8c_fat_mailbox_t) == 12, "z8c_fat_mailbox_t must be 12 bytes");

typedef struct __attribute__((packed)) {
    uint32_t fsize;       /* +0..3: file size in bytes */
    uint16_t fdate;       /* +4..5: FAT modified date */
    uint16_t ftime;       /* +6..7: FAT modified time */
    uint8_t fattrib;      /* +8: FAT attribute bits (AM_*) */
    char fname[13];       /* +9..21: NUL-terminated 8.3 name ("" at end of directory) */
} z8c_fat_stat_t;

_Static_assert(sizeof(z8c_fat_stat_t) == 22, "z8c_fat_stat_t must be 22 bytes");

void z8cfat_close_all(void);
void z8cfat_execute(uint16_t mb_addr, uint8_t cmd);

#endif
