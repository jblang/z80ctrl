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
 * @file hdisk.c RomWBW block-disk DMA emulation
 */

#include <ctype.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "ff.h"

#include "io.h"
#include "memory.h"

#include "diskimg.h"
#include "hdisk.h"

#define HDISK_CFG_PATH "/ROMWBW/DISKS.CFG"
#define HDISK_CFG_DIR "/ROMWBW/"

static dma_mailbox_state_t dma_state;

static uint8_t eq_ci(const char* a, const char* b)
{
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int read_cfg_line(FIL* fp, uint8_t* rbuf, UINT* rpos, UINT* rlen, char* line, size_t cap)
{
    size_t len = 0;
    uint8_t in_comment = 0;
    uint8_t overflow = 0;

    for (;;) {
        if (*rpos >= *rlen) {
            *rpos = 0;
            *rlen = 0;
            if (f_read(fp, rbuf, 64, rlen) != FR_OK || *rlen == 0) {
                line[len] = '\0';
                return len > 0 ? (overflow ? 2 : 1) : 0;
            }
        }
        uint8_t c = rbuf[(*rpos)++];
        if (c == '\n') {
            line[len] = '\0';
            return overflow ? 2 : 1;
        }
        if (c == '#' || c == ';')
            in_comment = 1;
        if (!in_comment) {
            if (len + 1 < cap)
                line[len++] = (char)c;
            else
                overflow = 1;
        }
    }
}

static void parse_cfg_line(char* line, uint8_t* next_unit)
{
    char* tok[6];
    uint8_t ntok = 0;
    char* p = line;

    while (*p && ntok < 6) {
        while (*p == ' ' || *p == '\t' || *p == '\r')
            p++;
        if (*p == '\0')
            break;
        tok[ntok++] = p;
        while (*p && *p != ' ' && *p != '\t' && *p != '\r')
            p++;
        if (*p)
            *p++ = '\0';
    }
    if (ntok == 0)
        return;

    uint8_t unit;
    const char* path;
    uint8_t opt_idx;
    if (ntok >= 2 && tok[0][0] >= '0' && tok[0][0] < '0' + DISKIMG_NUM_DRIVES && tok[0][1] == '\0') {
        unit = (uint8_t)(tok[0][0] - '0');
        path = tok[1];
        opt_idx = 2;
    } else {
        while (*next_unit < DISKIMG_NUM_DRIVES && diskimg_is_mounted(*next_unit))
            (*next_unit)++;
        if (*next_unit >= DISKIMG_NUM_DRIVES)
            return;
        unit = (*next_unit)++;
        path = tok[0];
        opt_idx = 1;
    }

    if (diskimg_is_mounted(unit))
        return;

    uint8_t flags = DISKIMG_MNT_FROM_CFG | DISKIMG_MNT_QUIET;
    for (uint8_t i = opt_idx; i < ntok; i++) {
        if (eq_ci(tok[i], "ro"))
            flags |= DISKIMG_MNT_READONLY;
    }

    char fullpath[96];
    size_t plen = strlen(path);
    if (path[0] == '/') {
        if (plen >= sizeof fullpath)
            return;
        memcpy(fullpath, path, plen + 1);
    } else {
        size_t dlen = sizeof HDISK_CFG_DIR - 1;
        if (dlen + plen >= sizeof fullpath)
            return;
        memcpy(fullpath, HDISK_CFG_DIR, dlen);
        memcpy(fullpath + dlen, path, plen + 1);
    }

    diskimg_mount(unit, fullpath, flags);
}

static void hdisk_load_config(void)
{
    diskimg_unmount_cfg();

    FIL cfg;
    if (f_open(&cfg, HDISK_CFG_PATH, FA_READ) == FR_OK) {
        uint8_t rbuf[64];
        UINT rpos = 0, rlen = 0;
        char line[128];
        uint8_t next_unit = 0;
        int rc;
        while ((rc = read_cfg_line(&cfg, rbuf, &rpos, &rlen, line, sizeof line)) != 0) {
            if (rc == 1)
                parse_cfg_line(line, &next_unit);
        }
        f_close(&cfg);
        return;
    }

    char fallback[] = "/ROMWBW/HD0.IMG";
    for (uint8_t u = 0; u < 4; u++) {
        if (!diskimg_is_mounted(u)) {
            fallback[10] = (char)('0' + u);
            diskimg_mount(u, fallback, DISKIMG_MNT_FROM_CFG | DISKIMG_MNT_QUIET);
        }
    }
}

static void hdisk_dma_execute(void)
{
    switch (dma_state.command) {
    case Z8C_CMD_SYS_INFO: {
        z8c_sys_mailbox_t mb = { 0 };
        z8csys_get_info(&mb);
        mem_write(dma_state.addr, &mb, sizeof mb);
        return;
    }
    case Z8C_CMD_SYS_SET_CLKDIV: {
        z8c_sys_mailbox_t mb;
        mem_read(dma_state.addr, &mb, sizeof mb);
        z8csys_set_clkdiv(&mb);
        mem_write(dma_state.addr, &mb, sizeof mb);
        return;
    }
    case Z8C_CMD_SYS_SET_BAUD: {
        z8c_baud_mailbox_t mb;
        mem_read(dma_state.addr, &mb, sizeof mb);
        z8csys_set_baud(&mb);
        mem_write(dma_state.addr, &mb, sizeof mb);
        return;
    }
    case Z8C_CMD_RTC_GET_TIME: {
        z8c_rtc_mailbox_t mb = { 0 };
        z8cwrtc_get_time(&mb);
        mem_write(dma_state.addr, &mb, sizeof mb);
        return;
    }
    case Z8C_CMD_RTC_SET_TIME: {
        z8c_rtc_mailbox_t mb;
        mem_read(dma_state.addr, &mb, sizeof mb);
        z8cwrtc_set_time(&mb);
        mem_write(dma_state.addr, &mb, sizeof mb);
        return;
    }
    case Z8C_CMD_RTC_NVRAM_READ: {
        z8c_nvram_mailbox_t mb;
        mem_read(dma_state.addr, &mb, sizeof mb);
        z8cwrtc_nvram_read(&mb);
        mem_write(dma_state.addr, &mb, sizeof mb);
        return;
    }
    case Z8C_CMD_RTC_NVRAM_WRITE: {
        z8c_nvram_mailbox_t mb;
        mem_read(dma_state.addr, &mb, sizeof mb);
        z8cwrtc_nvram_write(&mb);
        mem_write(dma_state.addr, &mb, sizeof mb);
        return;
    }
    default:
        break;
    }

    hdisk_mailbox_t mb;
    mem_read(dma_state.addr, &mb, sizeof mb);

    switch (dma_state.command) {
    case HDISK_CMD_INIT: {
        hdisk_load_config();
        uint8_t mask = 0;
        for (uint8_t u = 0; u < DISKIMG_NUM_DRIVES; u++) {
            const diskimg_slot_t* s = diskimg_get(u);
            if (s && s->mounted &&
                (s->format == DISKIMG_FMT_RAW512_HD || s->format == DISKIMG_FMT_RAW512_FD))
                mask |= (uint8_t)(1u << u);
        }
        mb.flags = mask;
        mb.status = HDISK_ST_OK;
        break;
    }
    case HDISK_CMD_INFO: {
        const diskimg_slot_t* s = diskimg_get(mb.unit);
        if (!s || !s->mounted ||
            (s->format != DISKIMG_FMT_RAW512_HD && s->format != DISKIMG_FMT_RAW512_FD)) {
            mb.lba = 0;
            mb.media_id = DISKIMG_MID_NONE;
            mb.dev_attr = 0;
            mb.spt = 0;
            mb.flags = 0;
            mb.status = HDISK_ST_NOMEDIA;
        } else {
            mb.lba = s->blocks;
            mb.media_id = s->media_id;
            mb.dev_attr = s->dev_attr;
            mb.spt = s->spt;
            mb.flags = (s->readonly ? HDISK_FLAG_RO : 0) |
                       (s->from_cfg ? HDISK_FLAG_FROM_CFG : 0);
            mb.status = HDISK_ST_OK;
        }
        break;
    }
    case HDISK_CMD_READ:
        if (mb.bufaddr > 0xFE00u) {
            mb.status = HDISK_ST_RANGE;
        } else {
            uint8_t secbuf[DISKIMG_BLOCK_SIZE];
            mb.status = diskimg_read_block(mb.unit, mb.lba, secbuf);
            if (mb.status == HDISK_ST_OK)
                mem_write(mb.bufaddr, secbuf, sizeof secbuf);
        }
        break;
    case HDISK_CMD_WRITE:
        if (mb.bufaddr > 0xFE00u) {
            mb.status = HDISK_ST_RANGE;
        } else {
            uint8_t secbuf[DISKIMG_BLOCK_SIZE];
            mem_read(mb.bufaddr, secbuf, sizeof secbuf);
            mb.status = diskimg_write_block(mb.unit, mb.lba, secbuf);
        }
        break;
    default:
        mb.status = HDISK_ST_IO;
        break;
    }

    mem_write(dma_state.addr, &mb, sizeof mb);
}

uint8_t hdisk_dma_reset(void)
{
    dma_mailbox_reset(&dma_state);
    return HDISK_MAGIC;
}

void hdisk_dma_command(uint8_t data)
{
    dma_mailbox_command(&dma_state, data, hdisk_dma_execute);
}
