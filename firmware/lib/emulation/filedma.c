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
 * @file filedma.c FatFS File DMA interface
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ffwrap.h"

#include "bus.h"
#include "io.h"
#include "memory.h"

#include "strutil.h"

#include "filedma.h"

typedef enum {
    F_OPEN,
    F_CLOSE,
    F_READ,
    F_WRITE,
    F_LSEEK,
    F_TRUNCATE,
    F_SYNC,
    F_FORWARD,
    F_EXPAND,
    F_GETS,
    F_PUTC,
    F_PUTS,
    F_PRINTF,
    F_TELL,
    F_EOF,
    F_SIZE,
    F_ERROR,

    F_OPENDIR,
    F_CLOSEDIR,
    F_READDIR,
    F_FINDFIRST,
    F_FINDNEXT,

    F_STAT,
    F_UNLINK,
    F_RENAME,
    F_CHMOD,
    F_UTIME,
    F_MKDIR,
    F_CHDIR,
    F_CHDRIVE,
    F_GETCWD,

    F_MOUNT,
    F_MKFS,
    F_FDISK,
    F_GETFREE,
    F_GETLABEL,
    F_SETLABEL,
    F_SETCP,

    F_DISK_STATUS,
    F_DISK_INITIALIZE,
    F_DISK_READ,
    F_DISK_WRITE,
    F_DISK_IOCTL,

    F_GET_FATTIME,

    F_GET_CLIBUF = 64
} dma_command_t;

static uint16_t dma_mailbox = 0;
static uint8_t dma_command = 0;
static dma_status_t dma_status = DMA_MAILBOX_UNSET;

typedef struct __attribute__((packed)) {
    uint16_t fpaddr;
    uint16_t inaddr;
    uint16_t outaddr;
    uint16_t maxlen;
    uint16_t retlen;
    uint32_t ofs;
    uint8_t mode;
    uint8_t mask;
    uint8_t fr;
} dma_mailbox_t;

_Static_assert(sizeof(dma_mailbox_t) == 17, "File DMA mailbox layout");

/**
 * Reset the DMA parameter address
 */
uint8_t file_dma_reset(void)
{
    dma_status = DMA_MAILBOX_UNSET;
    dma_mailbox = 0;
    dma_function = NULL;
    return 0xff;
}

#define BUFSIZE 512
FRESULT file_to_mem(FIL* fp, uint16_t base, UINT btr, UINT* br)
{
    uint8_t buf[BUFSIZE];
    FRESULT fr;
    UINT btr1, br1;

    *br = 0;
    if (btr == 0)
        return FR_OK;
    do {
        btr1 = btr < BUFSIZE ? btr : BUFSIZE;
        if ((fr = f_read(fp, buf, btr1, &br1)) != FR_OK || br1 == 0)
            break;
        mem_write(base, buf, br1);
        *br += br1;
        btr -= br1;
        base += br1;
    } while (btr > 0 && br1 == btr1);
    return fr;
}

FRESULT mem_to_file(FIL* fp, uint16_t base, UINT btw, UINT* bw)
{
    uint8_t buf[BUFSIZE];
    FRESULT fr;
    UINT btw1, bw1;

    *bw = 0;
    if (btw == 0)
        return FR_OK;
    do {
        btw1 = btw < BUFSIZE ? btw : BUFSIZE;
        mem_read(base, buf, btw1);
        fr = ffw_write_exact(fp, buf, btw1, &bw1);
        *bw += bw1;
        if (fr != FR_OK)
            break;
        btw -= bw1;
        base += bw1;
    } while (btw > 0);
    return fr;
}

static uint8_t input_strings(void)
{
    switch (dma_command) {
    case F_OPEN: case F_OPENDIR: case F_STAT: case F_UNLINK: case F_MKDIR:
    case F_CHMOD: case F_UTIME: case F_CHDIR: case F_CHDRIVE:
        return 1;
    case F_RENAME: case F_FINDFIRST:
        return 2;
    default:
        return 0;
    }
}

static char* read_dma_string(char* buf, uint16_t addr, uint16_t len)
{
    if (len == 0)
        return NULL;
    mem_read(addr, buf, len);
    return memchr(buf, '\0', len);
}

#if FF_USE_FIND && FF_FS_MINIMIZE <= 1
// FatFs uses fn for path lookup. Directory iteration leaves it unused, so its
// last byte can carry the validated pattern length in the existing DIR layout.
#define PATTERN_LENGTH(dir) ((dir).fn[sizeof (dir).fn - 1])
#endif

/*
 * Execute queued DMA command
 */
void file_dma_execute(void)
{
    dma_mailbox_t params;
    FILINFO fno = {0};
    union {
        FIL fp;
        DIR dp;
    } obj;
    char buf[256];
    char* second = NULL;
    char* second_end = NULL;
    // FatFs uses UINT, while the guest mailbox stores a 16-bit count.
    UINT transferred;

    mem_read(dma_mailbox, &params, sizeof params);
    uint16_t buflen = params.maxlen < sizeof buf ? params.maxlen : sizeof buf;
    uint8_t strings = input_strings();
    if (strings != 0) {
        char* end = read_dma_string(buf, params.inaddr, buflen);
        if (!end)
            goto invalid;
        if (strings == 2) {
            second = end + 1;
            second_end = memchr(second, '\0', buflen - (second - buf));
            if (!second_end)
                goto invalid;
        }
    }

    bool uses_object = dma_command <= F_ERROR || (dma_command >= F_OPENDIR && dma_command <= F_FINDNEXT);
    if (uses_object)
        mem_read(params.fpaddr, &obj, sizeof obj);

    switch (dma_command) {
    case F_OPEN:
        params.fr = f_open(&obj.fp, buf, params.mode);
        break;
    case F_CLOSE:
        params.fr = f_close(&obj.fp);
        break;
    case F_READ:
        params.fr = file_to_mem(&obj.fp, params.outaddr, params.maxlen, &transferred);
        params.retlen = transferred;
        break;
    case F_WRITE:
        params.fr = mem_to_file(&obj.fp, params.inaddr, params.maxlen, &transferred);
        params.retlen = transferred;
        break;
    case F_LSEEK:
        params.fr = f_lseek(&obj.fp, params.ofs);
        break;
    case F_TRUNCATE:
        params.fr = f_truncate(&obj.fp);
        break;
    case F_SYNC:
        params.fr = f_sync(&obj.fp);
        break;
#if FF_USE_EXPAND && !FF_FS_READONLY
    case F_EXPAND:
        params.fr = f_expand(&obj.fp, params.ofs, params.mode);
        break;
#endif
    case F_TELL:
        params.ofs = f_tell(&obj.fp);
        params.fr = FR_OK;
        break;
    case F_EOF:
        params.fr = f_eof(&obj.fp);
        break;
    case F_SIZE:
        params.ofs = f_size(&obj.fp);
        params.fr = FR_OK;
        break;
    case F_ERROR:
        params.fr = f_error(&obj.fp);
        break;
#if FF_FS_MINIMIZE <= 1
    case F_OPENDIR:
        params.fr = f_opendir(&obj.dp, buf);
#if FF_USE_FIND
        obj.dp.pat = NULL;
        PATTERN_LENGTH(obj.dp) = 0;
#endif
        break;
    case F_CLOSEDIR:
        params.fr = f_closedir(&obj.dp);
        break;
    case F_READDIR:
        if ((params.fr = f_readdir(&obj.dp, &fno)) == FR_OK)
            mem_write(params.outaddr, &fno, sizeof fno);
        break;
#if FF_USE_FIND
    case F_FINDFIRST:
        if ((params.fr = f_findfirst(&obj.dp, &fno, buf, second)) == FR_OK)
            mem_write(params.outaddr, &fno, sizeof fno);
        // Store the guest address so FINDNEXT can re-read this pattern on demand.
        obj.dp.pat = (const char*)(uintptr_t)(uint16_t)(params.inaddr + (second - buf));
        PATTERN_LENGTH(obj.dp) = second_end - second + 1;
        break;
    case F_FINDNEXT: {
        const char* guest_pattern = obj.dp.pat;
        if (!read_dma_string(buf, (uint16_t)(uintptr_t)guest_pattern, PATTERN_LENGTH(obj.dp)))
            goto invalid;
        obj.dp.pat = buf;
        if ((params.fr = f_findnext(&obj.dp, &fno)) == FR_OK)
            mem_write(params.outaddr, &fno, sizeof fno);
        obj.dp.pat = guest_pattern;
        break;
    }
#endif
#endif
#if FF_FS_MINIMIZE == 0
    case F_STAT:
        if ((params.fr = f_stat(buf, &fno)) == FR_OK)
            mem_write(params.outaddr, &fno, sizeof fno);
        break;
#if !FF_FS_READONLY
    case F_UNLINK:
        params.fr = f_unlink(buf);
        break;
    case F_RENAME:
        params.fr = f_rename(buf, second);
        break;
    case F_MKDIR:
        params.fr = f_mkdir(buf);
        break;
#endif
#endif
#if FF_USE_CHMOD && !FF_FS_READONLY
    case F_CHMOD:
        params.fr = f_chmod(buf, params.mode, params.mask);
        break;
    case F_UTIME:
        // The secondary buffer supplies the FILINFO fields f_utime consumes.
        mem_read(params.outaddr, &fno, sizeof fno);
        params.fr = f_utime(buf, &fno);
        break;
#endif
#if FF_FS_RPATH >= 1
    case F_CHDIR:
        params.fr = f_chdir(buf);
        break;
#if FF_VOLUMES >= 2
    case F_CHDRIVE:
        params.fr = f_chdrive(buf);
        break;
#endif
#endif
#if FF_FS_RPATH >= 2
    case F_GETCWD:
        if (buflen < 2)
            goto invalid;
        // FatFs can consume its entire length for the path before adding the NUL.
        if ((params.fr = f_getcwd(buf, buflen - 1)) == FR_OK) {
            size_t used = strlen(buf) + 1;
            memset(buf + used, 0, buflen - used);
            mem_write(params.outaddr, buf, buflen);
        }
        break;
#endif
    case F_GET_CLIBUF:
        mem_write(params.outaddr, clibuf, buflen);
        params.fr = FR_OK;
        break;
    default:
        goto invalid;
    }
    mem_write(dma_mailbox, &params, sizeof params);
    if (uses_object)
        mem_write(params.fpaddr, &obj, sizeof obj);
    return;

invalid:
    params.fr = FR_INVALID_PARAMETER;
    mem_write(dma_mailbox + offsetof(dma_mailbox_t, fr), &params.fr, sizeof params.fr);
}

/**
 * Queue a DMA command for execution
 */
void file_dma_command(uint8_t data)
{
    switch (dma_status) {
    case DMA_MAILBOX_UNSET:
        dma_mailbox = data;
        dma_status = DMA_MAILBOX_HALFSET;
        break;
    case DMA_MAILBOX_HALFSET:
        dma_mailbox |= (uint16_t)data << 8;
        dma_status = DMA_MAILBOX_SET;
        // printf("mailbox base set to %04x\n", dma_mailbox);
        break;
    case DMA_MAILBOX_SET:
        dma_command = data;
        dma_function = file_dma_execute;
        // printf("received dma request on mailbox %02x\n", dma_command);
        break;
    default:
        dma_function = NULL;
    }
}

uint8_t clibuf[256];

uint8_t file_dma_save_cli(int argc, char* argv[])
{
    if (argc < 0 || argc > UINT8_MAX)
        return 0;

    size_t used = 1; // Reserve the argument count.
    for (int i = 0; i < argc; i++) {
        size_t len = strlen(argv[i]);
        if (len >= sizeof clibuf - used)
            return 0;
        used += len + 1;
    }

    clibuf[0] = argc;
    char* next = (char*)clibuf + 1;
    for (int i = 0; i < argc; i++) {
        size_t len = strlen(argv[i]) + 1;
        memcpy(next, argv[i], len);
        next += len;
    }
    memset(next, 0, sizeof clibuf - used);
    return 1;
}
