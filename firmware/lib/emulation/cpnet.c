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
 * @file cpnet.c CP/NET 1.2 & 3.0 server protocol engine on FatFs
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ff.h"
#include "ffwrap.h"
#include "harvard.h"
#include "memory.h"
#ifdef USE_RTC
#include "rtc.h"
#endif

#include "cpmfs.h"
#include "cpnet.h"
#include "fcb.h"

/* CP/NET BDOS / network function numbers */
enum {
    CPNET_DRV_ALLRESET = 13,
    CPNET_DRV_SET      = 14,
    CPNET_F_OPEN       = 15,
    CPNET_F_CLOSE      = 16,
    CPNET_F_SFIRST     = 17,
    CPNET_F_SNEXT      = 18,
    CPNET_F_DELETE     = 19,
    CPNET_F_READ       = 20,
    CPNET_F_WRITE      = 21,
    CPNET_F_MAKE       = 22,
    CPNET_F_RENAME     = 23,
    CPNET_DRV_LOGINVEC = 24,
    CPNET_DRV_ALLOCVEC = 27,
    CPNET_DRV_SETRO    = 28,
    CPNET_DRV_ROVEC    = 29,
    CPNET_F_ATTRIB     = 30,
    CPNET_DRV_DPB      = 31,
    CPNET_F_READRAND   = 33,
    CPNET_F_WRITERAND  = 34,
    CPNET_F_SIZE       = 35,
    CPNET_F_RANDREC    = 36,
    CPNET_DRV_RESET    = 37,
    CPNET_DRV_ACCESS   = 38,
    CPNET_DRV_FREE     = 39,
    CPNET_F_WRITEZF    = 40,
    CPNET_F_LOCK       = 42,
    CPNET_F_UNLOCK     = 43,
    CPNET_DRV_SPACE    = 46,
    CPNET_F_FLUSH      = 48,
    CPNET_N_LOGIN      = 64,
    CPNET_N_LOGOFF     = 65,
    CPNET_N_SETCOMPAT  = 70,
    CPNET_N_GETSRVSTAT = 71,
    CPNET_F_FREEBLK    = 98,
    CPNET_F_TRUNC      = 99,
    CPNET_F_DIRLBL     = 101,
    CPNET_F_TIMEDATE   = 102,
    CPNET_S_GETTIME    = 105,
    CPNET_F_SETDEFCON  = 106,
    CPNET_NTWKDN       = 0xFE,
    CPNET_NTWKIN       = 0xFF,
};

/* 8 MiB virtual DPB matching cpmfs_geom_8k (8192B blocks, 128B ALV) */
static const uint8_t cpnet_dpb[16] PROGMEM = {
    0x40, 0x00, /* SPT = 64 (128-byte records/track) */
    0x06,       /* BSH = 6 */
    0x3F,       /* BLM = 63 */
    0x03,       /* EXM = 3 */
    0xFF, 0x03, /* DSM = 1023 (1024 blocks) */
    0xFF, 0x03, /* DRM = 1023 (1024 directory entries) */
    0xF0, 0x00, /* AL0 = 0xF0, AL1 = 0x00 (4 directory blocks) */
    0x00, 0x00, /* CKS = 0 */
    0x00, 0x00, /* OFF = 0 */
    0x00,       /* PSH = 0 (CP/NET 3 physical sector shift) */
};

uint8_t cpnet_debug = 0;

static uint8_t client_id = CPNET_DEFAULT_CLIENT_ID;
static bool logged_in = false;
static bool search_wildcard_user = false;
static cpnet_msg_t dma_pkt;
static bool dma_has_reply = false;

void cpnet_reset(void)
{
    cpmfs_close_all();
    client_id = CPNET_DEFAULT_CLIENT_ID;
    logged_in = false;
    search_wildcard_user = false;
    dma_has_reply = false;
}

static uint8_t reply_byte(cpnet_msg_t* pkt, uint8_t val)
{
    pkt->msg[0] = val;
    pkt->siz = 0;
    return val;
}

static void reply_word(cpnet_msg_t* pkt, uint16_t val)
{
    pkt->msg[0] = (uint8_t)(val & 0xff);
    pkt->msg[1] = (uint8_t)(val >> 8);
    pkt->siz = 1;
}

static const cpmfs_drive_t* lookup_fcb_drive(uint8_t user, uint8_t dr)
{
    if (user != 0 || dr < 1)
        return NULL;
    return cpmfs_get_drive((uint8_t)(dr - 1));
}

static bool extract_msg_fcb(const cpnet_msg_t* pkt, uint8_t req_siz, fcb_t* fcb, uint8_t* out_user)
{
    if (req_siz < sizeof(fcb_t))
        return false;
    *out_user = pkt->msg[0];
    memcpy(fcb, &pkt->msg[1], sizeof(fcb_t));
    return true;
}

static void store_msg_fcb(cpnet_msg_t* pkt, uint8_t ret, const fcb_t* fcb)
{
    pkt->msg[0] = ret;
    memcpy(&pkt->msg[1], fcb, sizeof(fcb_t));
    pkt->siz = sizeof(fcb_t);
}

static void handle_srvstat(cpnet_msg_t* pkt)
{
    memset(pkt->msg, 0, 23);
    pkt->msg[0] = CPNET_SERVER_ID;
    pkt->msg[1] = 0;
    pkt->msg[2] = 0; /* Temp drive A: */
    pkt->msg[3] = 1; /* Max requesters */
    if (logged_in) {
        pkt->msg[4] = 1;
        pkt->msg[5] = 1;
        pkt->msg[7] = client_id;
    }
    pkt->siz = 22;
}

static void handle_gettime(cpnet_msg_t* pkt)
{
    memset(pkt->msg, 0, 5);
#ifdef USE_RTC
    struct tm t;
    memset(&t, 0, sizeof t);
    rtc_get_date(&t);
    uint16_t days = fcb_cpm_days((uint16_t)(2000u + (uint8_t)t.tm_year),
                                 (uint8_t)t.tm_mon, (uint8_t)t.tm_mday);
    pkt->msg[0] = (uint8_t)(days & 0xff);
    pkt->msg[1] = (uint8_t)(days >> 8);
    pkt->msg[2] = fcb_to_bcd((uint8_t)t.tm_hour);
    pkt->msg[3] = fcb_to_bcd((uint8_t)t.tm_min);
    pkt->msg[4] = fcb_to_bcd((uint8_t)t.tm_sec);
#endif
    pkt->siz = 4;
}

static void handle_sfirst(cpnet_msg_t* pkt, uint8_t req_siz)
{
    if (req_siz < sizeof(fcb_t) + 1) {
        cpmfs_close_search();
        reply_byte(pkt, CPMFS_ERROR);
        return;
    }

    uint8_t user = pkt->msg[1];
    uint8_t dr = pkt->msg[2];
    bool wildcard_user = (dr & 0x7f) == '?';
    uint8_t drv = wildcard_user ? pkt->msg[0] : (dr >= 1 ? (uint8_t)(dr - 1) : 0xff);
    const cpmfs_drive_t* d = cpmfs_get_drive(drv);

    fcb_t fcb;
    memcpy(&fcb, &pkt->msg[2], sizeof(fcb_t));
    if (!d || (!wildcard_user && (user != 0 || (fcb.ex != '?' && fcb.ex >= EXTCNT)))) {
        cpmfs_close_search();
        reply_byte(pkt, CPMFS_ERROR);
        return;
    }

    search_wildcard_user = wildcard_user;
    dir_t entry;
    FRESULT fr = FR_OK;
    if (cpmfs_search_first(d->root, &cpmfs_geom_8k, &fcb, &entry, &fr) != CPMFS_OK) {
        cpmfs_close_search();
        reply_byte(pkt, CPMFS_ERROR);
        return;
    }

    pkt->msg[0] = 0x00;
    memcpy(&pkt->msg[1], &entry, sizeof(dir_t));
    pkt->siz = sizeof(dir_t);
}

static void handle_snext(cpnet_msg_t* pkt, uint8_t req_siz)
{
    uint8_t user = req_siz >= 1 ? pkt->msg[1] : 0;
    if (!search_wildcard_user && user != 0) {
        reply_byte(pkt, CPMFS_ERROR);
        return;
    }

    dir_t entry;
    FRESULT fr = FR_OK;
    if (cpmfs_search_next(&cpmfs_geom_8k, &entry, &fr) != CPMFS_OK) {
        reply_byte(pkt, CPMFS_ERROR);
        return;
    }

    pkt->msg[0] = 0x00;
    memcpy(&pkt->msg[1], &entry, sizeof(dir_t));
    pkt->siz = sizeof(dir_t);
}

static void handle_fcb_op(cpnet_msg_t* pkt, uint8_t req_fnc, uint8_t req_siz)
{
    fcb_t fcb;
    uint8_t user = 0;
    if (!extract_msg_fcb(pkt, req_siz, &fcb, &user)) {
        reply_byte(pkt, CPMFS_ERROR);
        return;
    }

    const cpmfs_drive_t* d = lookup_fcb_drive(user, fcb.dr);
    bool needs_write = (req_fnc == CPNET_F_MAKE || req_fnc == CPNET_F_WRITE ||
                        req_fnc == CPNET_F_WRITERAND || req_fnc == CPNET_F_WRITEZF ||
                        req_fnc == CPNET_F_DELETE || req_fnc == CPNET_F_RENAME ||
                        req_fnc == CPNET_F_ATTRIB || req_fnc == CPNET_F_TRUNC);
    bool writes_payload = (req_fnc == CPNET_F_WRITE || req_fnc == CPNET_F_WRITERAND ||
                           req_fnc == CPNET_F_WRITEZF);
    if (writes_payload && req_siz < sizeof(fcb_t) + RECSIZ) {
        store_msg_fcb(pkt, CPMFS_ERROR, &fcb);
        return;
    }
    if (!d || (needs_write && d->readonly)) {
        if (req_fnc == CPNET_F_DELETE || req_fnc == CPNET_F_RENAME)
            reply_byte(pkt, CPMFS_ERROR);
        else
            store_msg_fcb(pkt, CPMFS_ERROR, &fcb);
        return;
    }

    FRESULT fr = FR_OK;
    uint8_t st = CPMFS_ERROR;
    switch (req_fnc) {
    case CPNET_F_OPEN:
    case CPNET_F_MAKE:
        st = cpmfs_open(d->root, &cpmfs_geom_8k, &fcb, req_fnc == CPNET_F_MAKE, d->readonly, &fr);
        store_msg_fcb(pkt, st == CPMFS_OK ? 0x00 : 0xff, &fcb);
        break;
    case CPNET_F_CLOSE:
        st = cpmfs_close(d->root, &fcb, &fr);
        store_msg_fcb(pkt, st == CPMFS_OK ? 0x00 : 0xff, &fcb);
        break;
    case CPNET_F_DELETE:
        st = cpmfs_delete(d->root, &fcb, &fr);
        reply_byte(pkt, st == CPMFS_OK ? 0x00 : 0xff);
        break;
    case CPNET_F_RENAME:
        st = cpmfs_rename(d->root, &fcb, &fr);
        reply_byte(pkt, st == CPMFS_OK ? 0x00 : 0xff);
        break;
    case CPNET_F_ATTRIB:
        st = cpmfs_set_attrib(d->root, &fcb, &fr);
        store_msg_fcb(pkt, st == CPMFS_OK ? 0x00 : 0xff, &fcb);
        break;
    case CPNET_F_READ:
    case CPNET_F_READRAND:
        st = cpmfs_read(d->root, &cpmfs_geom_8k, &fcb, req_fnc == CPNET_F_READRAND,
                        &pkt->msg[1 + sizeof(fcb_t)], &fr);
        store_msg_fcb(pkt, st, &fcb);
        if (st == CPMFS_OK)
            pkt->siz = sizeof(fcb_t) + RECSIZ;
        break;
    case CPNET_F_WRITE:
    case CPNET_F_WRITERAND:
    case CPNET_F_WRITEZF:
        st = cpmfs_write(d->root, &cpmfs_geom_8k, &fcb, req_fnc != CPNET_F_WRITE,
                         &pkt->msg[1 + sizeof(fcb_t)], &fr);
        store_msg_fcb(pkt, st, &fcb);
        break;
    case CPNET_F_SIZE:
        st = cpmfs_file_size(d->root, &fcb, &fr);
        store_msg_fcb(pkt, st == CPMFS_OK ? 0x00 : 0xff, &fcb);
        break;
    case CPNET_F_RANDREC:
        cpmfs_rand_record(&fcb);
        store_msg_fcb(pkt, 0x00, &fcb);
        break;
    case CPNET_F_TRUNC:
        st = cpmfs_truncate(d->root, &cpmfs_geom_8k, &fcb, &fr);
        store_msg_fcb(pkt, st, &fcb);
        break;
    case CPNET_F_TIMEDATE: {
        cpm_stamp_t acc, upd;
        st = cpmfs_file_datetime(d->root, &fcb, &acc, &upd, &fr);
        if (st == CPMFS_OK) {
            memcpy(&fcb.al[8], &acc, sizeof acc);
            memcpy(&fcb.al[12], &upd, sizeof upd);
            fcb.cr = 0;
        }
        store_msg_fcb(pkt, st == CPMFS_OK ? 0x00 : 0xff, &fcb);
        break;
    }
    default:
        reply_byte(pkt, CPMFS_ERROR);
        break;
    }
}

bool cpnet_dispatch(cpnet_msg_t* pkt)
{
    uint8_t req_sid = pkt->sid;
    uint8_t req_fnc = pkt->fnc;
    uint8_t req_siz = pkt->siz;

    if (cpnet_debug)
        printf_P(PSTR("cpnet req: sid=%02x did=%02x fnc=%u siz=%u\n"),
                 req_sid, pkt->did, req_fnc, req_siz);

    pkt->fmt = CPNET_FMT_RSP;
    pkt->did = req_sid;
    pkt->sid = CPNET_SERVER_ID;
    pkt->fnc = req_fnc;

    switch (req_fnc) {
    case CPNET_NTWKIN:
        client_id = (req_sid == 0xff || req_sid == 0x00) ? CPNET_DEFAULT_CLIENT_ID : req_sid;
        pkt->did = client_id;
        reply_byte(pkt, 0x00);
        break;
    case CPNET_NTWKDN:
        cpmfs_close_all();
        logged_in = false;
        search_wildcard_user = false;
        return false;
    case CPNET_N_LOGIN:
        logged_in = true;
        if (req_sid != 0x00 && req_sid != 0xff)
            client_id = req_sid;
        reply_byte(pkt, 0x00);
        break;
    case CPNET_N_LOGOFF:
        cpmfs_close_all();
        logged_in = false;
        search_wildcard_user = false;
        reply_byte(pkt, 0x00);
        break;
    case CPNET_N_SETCOMPAT:
        reply_byte(pkt, 0x00);
        break;
    case CPNET_N_GETSRVSTAT:
        handle_srvstat(pkt);
        break;
    case CPNET_DRV_ALLRESET:
        cpmfs_reset_ro_all();
        cpmfs_close_all();
        search_wildcard_user = false;
        reply_byte(pkt, 0x00);
        break;
    case CPNET_DRV_SET:
        reply_byte(pkt, cpmfs_get_drive(pkt->msg[0]) ? 0x00 : 0xff);
        break;
    case CPNET_DRV_LOGINVEC:
        reply_word(pkt, cpmfs_login_vector());
        break;
    case CPNET_DRV_ALLOCVEC: {
        const cpmfs_drive_t* d = cpmfs_get_drive(pkt->msg[0]);
        if (!d) {
            reply_byte(pkt, 0xff);
        } else {
            cpmfs_alloc_vector(d->root, &cpmfs_geom_8k, pkt->msg, cpmfs_geom_8k.alv_bytes);
            pkt->siz = (uint8_t)(cpmfs_geom_8k.alv_bytes - 1);
        }
        break;
    }
    case CPNET_DRV_SETRO:
        reply_byte(pkt, cpmfs_set_ro(pkt->msg[0], true) ? 0x00 : 0xff);
        break;
    case CPNET_DRV_ROVEC:
        reply_word(pkt, cpmfs_ro_vector());
        break;
    case CPNET_DRV_DPB: {
        const cpmfs_drive_t* d = cpmfs_get_drive(pkt->msg[0]);
        if (!d) {
            reply_byte(pkt, 0xff);
        } else {
            memcpy_P(pkt->msg, cpnet_dpb, sizeof cpnet_dpb);
            pkt->siz = (uint8_t)(sizeof cpnet_dpb - 1);
        }
        break;
    }
    case CPNET_DRV_RESET: {
        uint16_t mask = req_siz >= 1
            ? (uint16_t)(pkt->msg[0] | ((uint16_t)pkt->msg[1] << 8))
            : (uint16_t)pkt->msg[0];
        for (uint8_t i = 0; i < CPMFS_MAX_DRIVES; i++) {
            if (mask & (1U << i))
                cpmfs_set_ro(i, false);
        }
        cpmfs_close_all();
        search_wildcard_user = false;
        reply_byte(pkt, 0x00);
        break;
    }
    case CPNET_DRV_ACCESS:
    case CPNET_DRV_FREE:
    case CPNET_F_SETDEFCON:
        reply_byte(pkt, 0x00);
        break;
    case CPNET_F_LOCK:
    case CPNET_F_UNLOCK:
        if (req_siz < sizeof(fcb_t)) {
            reply_byte(pkt, 0xff);
        } else {
            pkt->msg[0] = 0x00;
            pkt->siz = sizeof(fcb_t);
        }
        break;
    case CPNET_DRV_SPACE: {
        const cpmfs_drive_t* d = cpmfs_get_drive(pkt->msg[0]);
        uint32_t recs = 0;
        if (!d || cpmfs_free_space(d->root, &cpmfs_geom_8k, &recs) != FR_OK) {
            reply_byte(pkt, 0xff);
        } else {
            pkt->msg[0] = (uint8_t)(recs & 0xff);
            pkt->msg[1] = (uint8_t)((recs >> 8) & 0xff);
            pkt->msg[2] = (uint8_t)((recs >> 16) & 0xff);
            pkt->siz = 2;
        }
        break;
    }
    case CPNET_F_FLUSH:
        reply_byte(pkt, cpmfs_sync(NULL) == FR_OK ? 0x00 : 0xff);
        break;
    case CPNET_F_FREEBLK:
        cpmfs_close_cache();
        reply_byte(pkt, 0x00);
        break;
    case CPNET_F_DIRLBL:
        reply_byte(pkt, cpmfs_get_drive(pkt->msg[0]) ? 0x21 : 0x00);
        break;
    case CPNET_S_GETTIME:
        handle_gettime(pkt);
        break;
    case CPNET_F_SFIRST:
        handle_sfirst(pkt, req_siz);
        break;
    case CPNET_F_SNEXT:
        handle_snext(pkt, req_siz);
        break;
    case CPNET_F_OPEN:
    case CPNET_F_CLOSE:
    case CPNET_F_DELETE:
    case CPNET_F_READ:
    case CPNET_F_WRITE:
    case CPNET_F_MAKE:
    case CPNET_F_RENAME:
    case CPNET_F_ATTRIB:
    case CPNET_F_READRAND:
    case CPNET_F_WRITERAND:
    case CPNET_F_SIZE:
    case CPNET_F_RANDREC:
    case CPNET_F_WRITEZF:
    case CPNET_F_TRUNC:
    case CPNET_F_TIMEDATE:
        handle_fcb_op(pkt, req_fnc, req_siz);
        break;
    default:
        reply_byte(pkt, CPMFS_ERROR);
        break;
    }

    if (cpnet_debug)
        printf_P(PSTR("cpnet rsp: did=%02x fnc=%u siz=%u st=%02x\n"),
                 pkt->did, pkt->fnc, pkt->siz, pkt->msg[0]);
    return true;
}

void cpnet_dma_reset(void)
{
    dma_has_reply = false;
}

void cpnet_dma_send(uint16_t addr)
{
    dma_has_reply = false;
    if (addr > 0xFFFAu)
        return;

    mem_read(addr, &dma_pkt, 5);
    uint16_t payload = (uint16_t)dma_pkt.siz + 1u;
    if ((uint32_t)addr + 5u + payload > 0x10000UL)
        return;

    mem_read((uint32_t)addr + 5u, dma_pkt.msg, payload);
    dma_has_reply = cpnet_dispatch(&dma_pkt);
}

void cpnet_dma_recv(uint16_t addr)
{
    if (!dma_has_reply)
        return;

    uint16_t total = (uint16_t)5u + (uint16_t)dma_pkt.siz + 1u;
    if ((uint32_t)addr + total > 0x10000UL) {
        dma_has_reply = false;
        return;
    }

    mem_write(addr, &dma_pkt, total);
    dma_has_reply = false;
}

static bool resolve_mount_path(const char* raw, char out[CPMFS_ROOT_MAX])
{
    if (raw == NULL || raw[0] == '\0' || strcmp(raw, ".") == 0 || raw[0] != '/') {
        char cwd[CPMFS_ROOT_MAX];
        if (f_getcwd(cwd, sizeof cwd) != FR_OK) {
            printf_P(PSTR("error reading current directory\n"));
            return false;
        }
        if (!cpmfs_normalize_root(out, cwd)) {
            printf_P(PSTR("error: path too long\n"));
            return false;
        }
        if (raw == NULL || raw[0] == '\0' || strcmp(raw, ".") == 0)
            return true;

        const char* rel = raw;
        if (rel[0] == '.' && rel[1] == '/')
            rel += 2;
        char joined[CPMFS_ROOT_MAX + 2];
        size_t clen = strlen(out);
        size_t rlen = strlen(rel);
        size_t sep = (clen == 1 && out[0] == '/') ? 0 : 1;
        if (clen + sep + rlen >= CPMFS_ROOT_MAX) {
            printf_P(PSTR("error: path too long\n"));
            return false;
        }
        memcpy(joined, out, clen);
        if (sep)
            joined[clen] = '/';
        memcpy(joined + clen + sep, rel, rlen + 1);
        return cpmfs_normalize_root(out, joined);
    }

    if (!cpmfs_normalize_root(out, raw)) {
        printf_P(PSTR("error: path too long\n"));
        return false;
    }
    return true;
}

bool cpnet_mount(uint8_t drive, const char* path)
{
    if (drive >= CPMFS_MAX_DRIVES) {
        printf_P(PSTR("error: valid CP/NET drives are A-H (0-%d)\n"), CPMFS_MAX_DRIVES - 1);
        return false;
    }

    char resolved[CPMFS_ROOT_MAX];
    if (!resolve_mount_path(path, resolved))
        return false;

    if (strcmp(resolved, "/") != 0 && strcmp(resolved, ".") != 0) {
        FILINFO info;
        FRESULT fr = f_stat(resolved, &info);
        if (fr != FR_OK) {
            printf_P(PSTR("error opening '%s': %S\n"), resolved, ffw_error(fr));
            return false;
        }
        if (!(info.fattrib & AM_DIR)) {
            printf_P(PSTR("error: '%s' is not a directory\n"), resolved);
            return false;
        }
    }

    if (!cpmfs_mount(drive, resolved, false)) {
        printf_P(PSTR("error mounting %c: -> %s\n"), 'A' + drive, resolved);
        return false;
    }
    printf_P(PSTR("mounted %c: -> %s\n"), 'A' + drive, resolved);
    return true;
}

void cpnet_unmount(uint8_t drive)
{
    if (drive >= CPMFS_MAX_DRIVES) {
        printf_P(PSTR("error: valid CP/NET drives are A-H (0-%d)\n"), CPMFS_MAX_DRIVES - 1);
        return;
    }
    cpmfs_unmount(drive);
    printf_P(PSTR("unmounted %c:\n"), 'A' + drive);
}

void cpnet_unmount_all(void)
{
    cpmfs_unmount_all();
    printf_P(PSTR("unmounted all CP/NET drives\n"));
}

void cpnet_list_mounts(void)
{
    bool any = false;
    for (uint8_t i = 0; i < CPMFS_MAX_DRIVES; i++) {
        const cpmfs_drive_t* d = cpmfs_get_drive(i);
        if (d) {
            printf_P(PSTR("%c: %s (%S)\n"), 'A' + i, d->root, d->readonly ? PSTR("R/O") : PSTR("R/W"));
            any = true;
        }
    }
    if (!any)
        printf_P(PSTR("no network drives mounted\n"));
}
