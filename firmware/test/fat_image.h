#pragma once

/* File-backed sector adapter shared by the image test and integration runner.
 * Include once in the test executable that owns the open image. */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>

#include "ff.h"
#include "diskio.h"

static FILE* image;
static FATFS fs;
static DWORD fat_time = (46UL << 25) | (12UL << 21) | (9UL << 16);
static bool fail_sync;
static bool fail_next_read;
static unsigned sync_requests;

DSTATUS disk_status(BYTE drive)
{
    return drive == 0 ? 0 : STA_NOINIT;
}

DSTATUS disk_initialize(BYTE drive)
{
    return disk_status(drive);
}

DRESULT disk_read(BYTE drive, BYTE* data, LBA_t lba, UINT count)
{
    if (fail_next_read) {
        fail_next_read = false;
        return RES_ERROR;
    }
    if (drive || fseek(image, (long)lba * 512, SEEK_SET) != 0)
        return RES_ERROR;
    return fread(data, 512, count, image) == count ? RES_OK : RES_ERROR;
}

DRESULT disk_write(BYTE drive, const BYTE* data, LBA_t lba, UINT count)
{
    if (drive || fseek(image, (long)lba * 512, SEEK_SET) != 0)
        return RES_ERROR;
    return fwrite(data, 512, count, image) == count ? RES_OK : RES_ERROR;
}

DRESULT disk_ioctl(BYTE drive, BYTE command, void* out)
{
    (void)out;
    if (drive != 0 || command != CTRL_SYNC)
        return RES_PARERR;
    sync_requests++;
    return fail_sync || fflush(image) != 0 ? RES_ERROR : RES_OK;
}

DRESULT disk_sync(BYTE drive)
{
    return disk_ioctl(drive, CTRL_SYNC, NULL);
}

DWORD get_fattime(void)
{
    return fat_time;
}

#ifndef FAT_IMAGE_STREAMS
/* The CP/NET image test uses FatFs directly. */
void fdev_setup_stream(FILE* stream, int (*put)(char, FILE*), int (*get)(FILE*), int mode)
{
    assert(0);
}
void fdev_set_udata(FILE* stream, void* data) { assert(0); }
void* fdev_get_udata(FILE* stream) { assert(0); return NULL; }
#endif
