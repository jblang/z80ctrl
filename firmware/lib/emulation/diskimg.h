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
 * @file diskimg.h Shared disk image table, DISKS.CFG loader, and block/sector access
 */

#ifndef EMULATION_DISKIMG_H
#define EMULATION_DISKIMG_H

#include <stdbool.h>
#include <stdint.h>

#include "ff.h"

#define DISKIMG_NUM_DRIVES 8
#define DISKIMG_RAW137_SIZE 137u
#define DISKIMG_RAW137_SPT 32u
#define DISKIMG_RAW137_TRACKS 254u
#define DISKIMG_BLOCK_SIZE 512u
#define DISKIMG_MAX_BLOCKS 0x00800000UL

#define DISKIMG_FMT_UNKNOWN 0
#define DISKIMG_FMT_SIMH 1
#define DISKIMG_FMT_ALTAIR 2
#define DISKIMG_FMT_RAW512_HD 3
#define DISKIMG_FMT_RAW512_FD 4

/* RomWBW HBIOS media IDs (hbios.inc MID_*) */
#define DISKIMG_MID_NONE 0
#define DISKIMG_MID_HD 4
#define DISKIMG_MID_FD720 5
#define DISKIMG_MID_FD144 6
#define DISKIMG_MID_FD360 7
#define DISKIMG_MID_FD120 8
#define DISKIMG_MID_FD111 9

/* Mount flags */
#define DISKIMG_MNT_CREATE (1 << 0)
#define DISKIMG_MNT_READONLY (1 << 1)
#define DISKIMG_MNT_FROM_CFG (1 << 2)
#define DISKIMG_MNT_QUIET (1 << 3)

/* Unified status codes shared with port 0x07 DMA (z8cdma.h Z8C_ST_*) */
#define DISKIMG_OK 0
#define DISKIMG_ERR_IO 1
#define DISKIMG_ERR_RANGE 2
#define DISKIMG_ERR_RO 3
#define DISKIMG_ERR_NOMEDIA 4

typedef struct {
    FIL fp;
    uint32_t blocks;
    uint8_t mounted;
    uint8_t format;
    uint8_t media_id;
    uint8_t dev_attr;
    uint8_t spt;
    uint8_t readonly;
    uint8_t from_cfg;
} diskimg_slot_t;

typedef FRESULT (*diskimg_flush_hook_t)(uint8_t unit);

void diskimg_set_flush_hook(diskimg_flush_hook_t hook);
const diskimg_slot_t* diskimg_get(uint8_t unit);
uint8_t diskimg_is_mounted(uint8_t unit);
bool diskimg_is_cluster_mounted(DWORD sclust);
FRESULT diskimg_probe_cluster(const char* path, DWORD* out_sclust);

FRESULT diskimg_unmount(uint8_t unit);
void diskimg_unmount_cfg(void);
uint8_t diskimg_mount(uint8_t unit, const char* filename, uint8_t flags);
uint8_t diskimg_load_config(void);

FRESULT diskimg_read_raw137(uint8_t unit, uint8_t track, uint8_t sector, uint8_t* buf, UINT* br);
FRESULT diskimg_write_raw137(uint8_t unit, uint8_t track, uint8_t sector, const uint8_t* buf, UINT* bw);

uint8_t diskimg_read_block(uint8_t unit, uint32_t lba, uint8_t* buf);
uint8_t diskimg_write_block(uint8_t unit, uint32_t lba, const uint8_t* buf);

#endif
