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
 * @file fat.h Handle-based native FatFs DMA interface on port 0x07
 */

#ifndef EMULATION_FAT_H
#define EMULATION_FAT_H

#include <stdbool.h>
#include <stdint.h>

#include "ff.h"

#define FAT_MAX_FILES 4
#define FAT_MAX_DIRS  2
#define FAT_PATH_MAX  64

enum {
    FAT_CMD_OPEN     = 0x30,
    FAT_CMD_CLOSE    = 0x31,
    FAT_CMD_READ     = 0x32,
    FAT_CMD_WRITE    = 0x33,
    FAT_CMD_SEEK     = 0x34,
    FAT_CMD_TRUNC    = 0x35,
    FAT_CMD_SYNC     = 0x36,
    FAT_CMD_STAT     = 0x37,
    FAT_CMD_OPENDIR  = 0x38,
    FAT_CMD_READDIR  = 0x39,
    FAT_CMD_CLOSEDIR = 0x3A,
    FAT_CMD_MKDIR    = 0x3B,
    FAT_CMD_UNLINK   = 0x3C,
    FAT_CMD_RENAME   = 0x3D,
    FAT_CMD_CHDIR    = 0x3E,
    FAT_CMD_GETCWD   = 0x3F,
    FAT_CMD_CHMOD    = 0x40,
    FAT_CMD_GETFREE  = 0x41,
};

typedef struct __attribute__((packed)) {
    uint8_t status;       /* +0: out: FRESULT (0 = FR_OK) */
    uint8_t handle;       /* +1: file/dir handle (0xFF = close all on CLOSE), or attr (CHMOD) */
    uint8_t flags;        /* +2: FA_* open mode (OPEN), attr mask (CHMOD), out fattrib (STAT/READDIR) */
    uint8_t reserved;     /* +3: 0 */
    uint16_t buf1;        /* +4..5: Z80 addr: path / data buffer / fat_stat_t / old_path */
    uint16_t buf2;        /* +6..7: byte count (READ/WRITE/GETCWD), stat_t addr (STAT), new_path (RENAME), out csize (GETFREE) */
    uint32_t ofs;         /* +8..11: byte offset (SEEK), out fptr/fsize/free KiB */
} fat_mailbox_t;

_Static_assert(sizeof(fat_mailbox_t) == 12, "fat_mailbox_t must be 12 bytes");

typedef struct __attribute__((packed)) {
    uint32_t fsize;       /* +0..3: file size in bytes */
    uint16_t fdate;       /* +4..5: FAT modified date */
    uint16_t ftime;       /* +6..7: FAT modified time */
    uint8_t fattrib;      /* +8: FAT attribute bits (AM_*) */
    char fname[13];       /* +9..21: NUL-terminated 8.3 name ("" at end of directory) */
} fat_stat_t;

_Static_assert(sizeof(fat_stat_t) == 22, "fat_stat_t must be 22 bytes");

void fat_close_all(void);
void fat_execute(uint16_t mb_addr, uint8_t cmd);

uint8_t fat_chan_status(uint8_t handle);
uint8_t fat_chan_read(uint8_t handle);
void fat_chan_write(uint8_t handle, uint8_t data);
void fat_chan_control(uint8_t handle, uint8_t data);

#endif
