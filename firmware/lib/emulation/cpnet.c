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
 * @file
 * @ingroup guest
 * @brief CP/NET 1.2 & 3.0 server protocol engine on FatFs.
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
#include "memstream.h"
#ifdef USE_RTC
#include "rtc.h"
#include "rtc_bcd.h"
#endif

#include "cpnet.h"
#include "fcb.h"

/** @brief Network-specific CP/NET function numbers. */
enum {
    CPNET_N_LOGIN      = 64, /**< Record the active requester. */
    CPNET_N_LOGOFF     = 65, /**< Close the requester filesystem state and clear login. */
    CPNET_N_SETCOMPAT  = 70, /**< Acknowledge the compatibility request. */
    CPNET_N_GETSRVSTAT = 71, /**< Return the server status and requester table. */
    CPNET_NTWKDN       = 0xFE, /**< Shut down requester state without sending a reply. */
    CPNET_NTWKIN       = 0xFF, /**< Initialize the client node identity. */
};

/** @brief Read-only disk parameter block for the synthesized 8 MiB drive geometry. */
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

/** @brief Mounted export table, indexed by the zero-based network drive. */
static cpnet_drive_t drives[CPNET_MAX_DRIVES];
/** @brief Requester ID used in the server status response. */
static uint8_t client_id = CPNET_DEFAULT_CLIENT_ID;
/** @brief Whether server status reports a logged-in requester. */
static bool logged_in = false;
/** @brief Whether Search Next continues a search started with a wildcard drive. */
static bool search_wildcard_user = false;
/** @brief The one firmware packet buffer shared by requests and replies. */
static cpnet_msg_t dma_pkt;
/** @brief Whether the buffer holds a response that RECV can consume. */
static bool dma_has_reply = false;

const cpnet_drive_t* cpnet_get_drive(uint8_t drive)
{
    return (drive < CPNET_MAX_DRIVES && drives[drive].mounted) ? &drives[drive] : NULL;
}

/** @brief Encode mounted drives as a bit vector.
 * @param ro_only Include only read-only mounts when true.
 * @return Drive mask, with bit zero for A:.
 */
static uint16_t drive_vector(bool ro_only)
{
    /* Bit mask returned to the guest. i selects each exported drive. */
    uint16_t vec = 0;
    /* i selects the export slot for this scan. */
    for (uint8_t i = 0; i < CPNET_MAX_DRIVES; i++) {
        if (drives[i].mounted && (!ro_only || drives[i].readonly))
            vec |= (uint16_t)(1U << i);
    }
    return vec;
}

/** @brief Close shared filesystem state and clear a known-valid export.
 * @param drive Zero-based drive slot, already within range.
 */
static void unmount_drive(uint8_t drive)
{
    cpmfs_close_all();
    memset(&drives[drive], 0, sizeof drives[drive]);
}

/** @brief Replace the payload with a single byte.
 * @param pkt Mutable reply packet.
 * @param val Byte to return.
 * @return The supplied response byte.
 */
static uint8_t reply_byte(cpnet_msg_t* pkt, uint8_t val)
{
    pkt->msg[0] = val;
    pkt->siz = 0;
    return val;
}

/** @brief Replace the payload with a little-endian word.
 * @param pkt Mutable reply packet.
 * @param val Word to return.
 */
static void reply_word(cpnet_msg_t* pkt, uint16_t val)
{
    pkt->msg[0] = (uint8_t)(val & 0xff);
    pkt->msg[1] = (uint8_t)(val >> 8);
    pkt->siz = 1;
}

/** @brief Return a successful directory entry response.
 * @param pkt Mutable reply packet.
 * @param entry Directory extent to append after the success byte.
 */
static void reply_dir_entry(cpnet_msg_t* pkt, const dir_t* entry)
{
    pkt->msg[0] = 0x00;
    memcpy(&pkt->msg[1], entry, sizeof(dir_t));
    pkt->siz = sizeof(dir_t);
}

/** @brief Return a status byte and the resulting FCB.
 * @param pkt Mutable reply packet.
 * @param ret CP/M operation status.
 * @param fcb FCB to return after the status.
 */
static void store_msg_fcb(cpnet_msg_t* pkt, uint8_t ret, const fcb_t* fcb)
{
    pkt->msg[0] = ret;
    memcpy(&pkt->msg[1], fcb, sizeof(fcb_t));
    pkt->siz = sizeof(fcb_t);
}

/** @brief Build the fixed-size server status response.
 * @param pkt Reply, including the current client only if logged in.
 */
static void handle_srvstat(cpnet_msg_t* pkt)
{
    memset(pkt->msg, 0, 23);
    pkt->msg[0] = CPNET_SERVER_ID;
    pkt->msg[2] = 0; /* Temp drive A: */
    pkt->msg[3] = 1; /* Max requesters */
    if (logged_in) {
        pkt->msg[4] = 1;
        pkt->msg[5] = 1;
        pkt->msg[7] = client_id;
    }
    pkt->siz = 22;
}

/** @brief Return the CP/M day count and BCD time.
 * Without RTC support the time payload is zero.
 * @param pkt Reply receiving five payload bytes.
 */
static void handle_gettime(cpnet_msg_t* pkt)
{
    memset(pkt->msg, 0, 5);
#ifdef USE_RTC
    /* Decoded RTC fields used to form the response when USE_RTC is enabled. */
    struct tm t = { 0 };
    rtc_get_date(&t);
    /* CP/M day count split into two little-endian bytes. */
    uint16_t days = fcb_cpm_days((uint16_t)(2000u + (uint8_t)t.tm_year),
                                 (uint8_t)t.tm_mon, (uint8_t)t.tm_mday);
    pkt->msg[0] = (uint8_t)(days & 0xff);
    pkt->msg[1] = (uint8_t)(days >> 8);
    pkt->msg[2] = rtc_to_bcd((uint8_t)t.tm_hour);
    pkt->msg[3] = rtc_to_bcd((uint8_t)t.tm_min);
    pkt->msg[4] = rtc_to_bcd((uint8_t)t.tm_sec);
#endif
    pkt->siz = 4;
}

/** @brief Start a search for the requested exported drive and user.
 * @param pkt Search First request and resulting directory entry or error.
 * @param req_siz Original payload length minus one.
 */
static void handle_sfirst(cpnet_msg_t* pkt, uint8_t req_siz)
{
    if (req_siz < sizeof(fcb_t) + 1) {
        cpmfs_close_search();
        reply_byte(pkt, CPMFS_ERROR);
        return;
    }

    /* User number supplied in the request. */
    uint8_t user = pkt->msg[1];
    /* Drive field. wildcard_user selects whole-directory search and d identifies the export. */
    uint8_t dr = pkt->msg[2];
    bool wildcard_user = (dr & 0x7f) == '?';
    const cpnet_drive_t* d = cpnet_get_drive(wildcard_user ? pkt->msg[0] : (uint8_t)(dr - 1));

    /* Aligned AVR copy of the wire FCB. */
    fcb_t fcb;
    memcpy(&fcb, &pkt->msg[2], sizeof(fcb_t));
    if (!d || (!wildcard_user && (user != 0 || (fcb.ex != '?' && fcb.ex >= EXTCNT)))) {
        cpmfs_close_search();
        reply_byte(pkt, CPMFS_ERROR);
        return;
    }

    search_wildcard_user = wildcard_user;
    /* Synthesized result appended to the response. */
    dir_t entry;
    if (cpmfs_search_first(d->root, &fcb, &entry, NULL) != CPMFS_OK) {
        cpmfs_close_search();
        reply_byte(pkt, CPMFS_ERROR);
        return;
    }
    reply_dir_entry(pkt, &entry);
}

/** @brief Continue a search using its saved user-matching rule.
 * @param pkt Search Next request and result.
 * @param req_siz Original payload length minus one.
 */
static void handle_snext(cpnet_msg_t* pkt, uint8_t req_siz)
{
    /* User number supplied in the request. */
    uint8_t user = req_siz >= 1 ? pkt->msg[1] : 0;
    /* Synthesized result appended to the response. */
    dir_t entry;
    if ((!search_wildcard_user && user != 0) ||
        cpmfs_search_next(&entry, NULL) != CPMFS_OK) {
        reply_byte(pkt, CPMFS_ERROR);
        return;
    }
    reply_dir_entry(pkt, &entry);
}

/** @brief Validate and execute an FCB request against a FAT export.
 * @param pkt Request and response buffer, including any record payload.
 * @param req_fnc Original file operation number.
 * @param req_siz Original payload length minus one.
 */
static void handle_fcb_op(cpnet_msg_t* pkt, uint8_t req_fnc, uint8_t req_siz)
{
    if (req_siz < sizeof(fcb_t)) {
        reply_byte(pkt, CPMFS_ERROR);
        return;
    }
    /* User number supplied in the request. */
    uint8_t user = pkt->msg[0];
    /* Aligned AVR copy of the wire FCB. */
    fcb_t fcb;
    memcpy(&fcb, &pkt->msg[1], sizeof(fcb_t));

    /* Export selected by the FCB for user zero. */
    const cpnet_drive_t* d = (user == 0 && fcb.dr >= 1) ? cpnet_get_drive((uint8_t)(fcb.dr - 1)) : NULL;
    /* Operations requiring a writable export. writes_payload also requires 128 request data bytes. */
    bool needs_write = (req_fnc == F_MAKE || req_fnc == F_WRITE ||
                        req_fnc == F_WRITERAND || req_fnc == F_WRITEZF ||
                        req_fnc == F_DELETE || req_fnc == F_RENAME ||
                        req_fnc == F_ATTRIB || req_fnc == F_TRUNC);
    bool writes_payload = (req_fnc == F_WRITE || req_fnc == F_WRITERAND || req_fnc == F_WRITEZF);
    if (writes_payload && req_siz < sizeof(fcb_t) + RECSIZ) {
        store_msg_fcb(pkt, CPMFS_ERROR, &fcb);
        return;
    }
    if (!d || (needs_write && d->readonly)) {
        if (req_fnc == F_DELETE || req_fnc == F_RENAME)
            reply_byte(pkt, CPMFS_ERROR);
        else
            store_msg_fcb(pkt, CPMFS_ERROR, &fcb);
        return;
    }

    /* CP/M status paired with the updated FCB and optional record. */
    uint8_t st = cpmfs_fcb_op(req_fnc, d->root, &fcb,
                              d->readonly, &pkt->msg[1 + sizeof(fcb_t)], NULL);
    if (req_fnc == F_DELETE || req_fnc == F_RENAME) {
        reply_byte(pkt, st);
    } else {
        store_msg_fcb(pkt, st, &fcb);
        if (st == CPMFS_OK && (req_fnc == F_READ || req_fnc == F_READRAND))
            pkt->siz = sizeof(fcb_t) + RECSIZ;
    }
}

bool cpnet_dispatch(cpnet_msg_t* pkt)
{
    /* Original source, function and size saved before rewriting the header. */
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
    case DRV_ACCESS:
    case DRV_FREE:
    case F_SETDEFCON:
        reply_byte(pkt, 0x00);
        break;
    case CPNET_N_GETSRVSTAT:
        handle_srvstat(pkt);
        break;
    case DRV_ALLRESET:
        /* i selects the export slot for this scan. */
        for (uint8_t i = 0; i < CPNET_MAX_DRIVES; i++) {
            if (drives[i].mounted)
                drives[i].readonly = false;
        }
        cpmfs_close_all();
        search_wildcard_user = false;
        reply_byte(pkt, 0x00);
        break;
    case DRV_SET:
        reply_byte(pkt, cpnet_get_drive(pkt->msg[0]) ? 0x00 : 0xff);
        break;
    case DRV_LOGINVEC:
        reply_word(pkt, drive_vector(false));
        break;
    case DRV_ROVEC:
        reply_word(pkt, drive_vector(true));
        break;
    case DRV_SETRO:
        if (pkt->msg[0] < CPNET_MAX_DRIVES && drives[pkt->msg[0]].mounted) {
            drives[pkt->msg[0]].readonly = true;
            reply_byte(pkt, 0x00);
        } else {
            reply_byte(pkt, 0xff);
        }
        break;
    case DRV_ALLOCVEC: {
        /* Export for the requested drive, or NULL. */
        const cpnet_drive_t* d = cpnet_get_drive(pkt->msg[0]);
        if (!d) {
            reply_byte(pkt, 0xff);
        } else {
            /* Remaining blocks to mark allocated in the reply, initially all blocks. */
            uint16_t used = CPMFS_TOTAL_BLOCKS;
            cpmfs_count_used_blocks(d->root, &used);
            cpmfs_fill_alv_bytes(&used, pkt->msg, CPMFS_ALV_BYTES);
            pkt->siz = (uint8_t)(CPMFS_ALV_BYTES - 1);
        }
        break;
    }
    case DRV_DPB:
        if (!cpnet_get_drive(pkt->msg[0])) {
            reply_byte(pkt, 0xff);
        } else {
            memcpy_P(pkt->msg, cpnet_dpb, sizeof cpnet_dpb);
            pkt->siz = (uint8_t)(sizeof cpnet_dpb - 1);
        }
        break;
    case DRV_RESET: {
        /* Drive mask from the one- or two-byte reset request. */
        uint16_t mask = req_siz >= 1
            ? (uint16_t)(pkt->msg[0] | ((uint16_t)pkt->msg[1] << 8))
            : (uint16_t)pkt->msg[0];
        /* i selects the export slot for this scan. */
        for (uint8_t i = 0; i < CPNET_MAX_DRIVES; i++) {
            if ((mask & (1U << i)) && drives[i].mounted)
                drives[i].readonly = false;
        }
        cpmfs_close_all();
        search_wildcard_user = false;
        reply_byte(pkt, 0x00);
        break;
    }
    case F_LOCK:
    case F_UNLOCK:
        if (req_siz < sizeof(fcb_t)) {
            reply_byte(pkt, 0xff);
        } else {
            pkt->msg[0] = 0x00;
            pkt->siz = sizeof(fcb_t);
        }
        break;
    case DRV_SPACE: {
        /* Export for the requested drive, or NULL. */
        const cpnet_drive_t* d = cpnet_get_drive(pkt->msg[0]);
        /* Available logical records encoded in the three-byte response. */
        uint32_t recs = 0;
        if (!d || cpmfs_free_space(d->root, &recs) != FR_OK) {
            reply_byte(pkt, 0xff);
        } else {
            pkt->msg[0] = (uint8_t)(recs & 0xff);
            pkt->msg[1] = (uint8_t)((recs >> 8) & 0xff);
            pkt->msg[2] = (uint8_t)((recs >> 16) & 0xff);
            pkt->siz = 2;
        }
        break;
    }
    case F_FLUSH:
        reply_byte(pkt, cpmfs_sync(NULL) == FR_OK ? 0x00 : 0xff);
        break;
    case F_FREEBLK:
        cpmfs_close_cache();
        reply_byte(pkt, 0x00);
        break;
    case F_DIRLBL:
        reply_byte(pkt, cpnet_get_drive(pkt->msg[0]) ? 0x21 : 0x00);
        break;
    case S_GETTIME:
        handle_gettime(pkt);
        break;
    case F_SFIRST:
        handle_sfirst(pkt, req_siz);
        break;
    case F_SNEXT:
        handle_snext(pkt, req_siz);
        break;
    case F_OPEN:
    case F_CLOSE:
    case F_DELETE:
    case F_READ:
    case F_WRITE:
    case F_MAKE:
    case F_RENAME:
    case F_ATTRIB:
    case F_READRAND:
    case F_WRITERAND:
    case F_SIZE:
    case F_RANDREC:
    case F_WRITEZF:
    case F_TRUNC:
    case F_TIMEDATE:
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
    /* Actual request payload length, including the one implied by the wire encoding. */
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

    /* Complete response length, including its header. */
    uint16_t total = (uint16_t)5u + (uint16_t)dma_pkt.siz + 1u;
    if ((uint32_t)addr + total <= 0x10000UL)
        mem_write(addr, &dma_pkt, total);
    dma_has_reply = false;
}

/** @brief Resolve a path and replace a drive export with the resulting directory.
 * Only replace the existing entry after path resolution succeeds.
 * @param drive Zero-based drive slot.
 * @param raw Absolute or relative path, or NULL for the base directory.
 * @param readonly New export's write protection.
 * @param use_drive_base Resolve relative paths against an existing export when true.
 * @param out Scratch and resolved path output.
 * @param path_is_file Optional flag set when the resolved path names a regular file.
 * @return FatFs result.
 */
static FRESULT mount_dir(uint8_t drive, const char* raw, bool readonly,
                         bool use_drive_base, char out[CPNET_ROOT_MAX], bool* path_is_file)
{
    if (drive >= CPNET_MAX_DRIVES)
        return FR_INVALID_DRIVE;

    /* Length of the resolved path in out, starting at the root slash. */
    size_t len = 1;
    out[0] = '/';
    out[1] = '\0';

    if (raw == NULL || raw[0] != '/') {
        /* Existing export used as the relative-path base when enabled. */
        const cpnet_drive_t* cur = use_drive_base ? cpnet_get_drive(drive) : NULL;
        if (cur && cur->root[0] == '/') {
            strcpy(out, cur->root);
        } else {
            /* Status of reading the FAT working directory as an alternative base. */
            FRESULT fr = f_getcwd(out, CPNET_ROOT_MAX);
            if (fr != FR_OK)
                return fr;
        }
        if (out[0] != '/') {
            strcpy(out, ".");
            raw = "";
        }
        len = strlen(out);
        while (len > 1 && out[len - 1] == '/')
            len--;
        out[len] = '\0';
    }

    /* Cursor over the path components. */
    const char* p = raw ? raw : "";
    while (*p != '\0') {
        while (*p == '/')
            p++;
        if (*p == '\0')
            break;
        /* Exclusive end of the current path component. */
        const char* end = p;
        while (*end != '\0' && *end != '/')
            end++;
        /* Length of the component being appended, skipped, or interpreted as parent. */
        size_t slen = (size_t)(end - p);
        if (slen == 2 && p[0] == '.' && p[1] == '.') {
            while (len > 1 && out[len - 1] != '/')
                len--;
            if (len > 1)
                len--;
        } else if (!(slen == 1 && p[0] == '.')) {
            if ((len > 1 ? len + 1 : 1) + slen >= CPNET_ROOT_MAX)
                return FR_INVALID_NAME;
            if (len > 1)
                out[len++] = '/';
            memcpy(out + len, p, slen);
            len += slen;
        }
        p = end;
    }
    out[len] = '\0';

    if (len > 1 && strcmp(out, ".") != 0) {
        /* Metadata used to verify the resolved directory. */
        FILINFO info;
        /* Status of checking that the resolved directory exists. */
        FRESULT fr = f_stat(out, &info);
        if (fr != FR_OK)
            return fr;
        if (!(info.fattrib & AM_DIR)) {
            if (path_is_file)
                *path_is_file = true;
            return FR_NO_PATH;
        }
    }

    if (drives[drive].mounted)
        cpmfs_close_all();
    strcpy(drives[drive].root, out);
    drives[drive].mounted = true;
    drives[drive].readonly = readonly;
    return FR_OK;
}

bool cpnet_mount(uint8_t drive, const char* path)
{
    /* Normalized export root assembled by mount_dir(). */
    char resolved[CPNET_ROOT_MAX];
    /* Distinguishes a regular file from other mount errors in monitor diagnostics. */
    bool path_is_file = false;
    /* Mount status reported to the monitor. */
    FRESULT fr = mount_dir(drive, path, false, false, resolved, &path_is_file);
    if (fr != FR_OK) {
        if (fr == FR_INVALID_DRIVE)
            printf_P(PSTR("error: valid CP/NET drives are A-H (0-%d)\n"), CPNET_MAX_DRIVES - 1);
        else if (path_is_file)
            printf_P(PSTR("error mounting %c: '%s' is a file. Specify a directory.\n"), 'A' + drive, resolved);
        else
            printf_P(PSTR("error mounting %c:: %S\n"), 'A' + drive, ffw_error(fr));
        return false;
    }
    printf_P(PSTR("mounted %c: -> %s\n"), 'A' + drive, resolved);
    return true;
}

void cpnet_unmount(uint8_t drive)
{
    if (drive >= CPNET_MAX_DRIVES) {
        printf_P(PSTR("error: valid CP/NET drives are A-H (0-%d)\n"), CPNET_MAX_DRIVES - 1);
        return;
    }
    if (drives[drive].mounted)
        unmount_drive(drive);
    printf_P(PSTR("unmounted %c:\n"), 'A' + drive);
}

void cpnet_unmount_all(void)
{
    cpmfs_close_all();
    memset(drives, 0, sizeof drives);
    printf_P(PSTR("unmounted all CP/NET drives\n"));
}

void cpnet_list_mounts(void)
{
    /* Whether any mounted exports were printed. */
    bool any = false;
    /* i selects the export slot for this scan. */
    for (uint8_t i = 0; i < CPNET_MAX_DRIVES; i++) {
        if (drives[i].mounted) {
            printf_P(PSTR("%c: %s (%S)\n"), 'A' + i, drives[i].root,
                     drives[i].readonly ? PSTR("R/O") : PSTR("R/W"));
            any = true;
        }
    }
    if (!any)
        printf_P(PSTR("no network drives mounted\n"));
}

void cpnet_dma_mount(cpnet_mount_mailbox_t* mb)
{
    if (mb->flags & CPNET_UNMOUNT) {
        if (mb->drive == 0xff) {
            cpmfs_close_all();
            memset(drives, 0, sizeof drives);
            mb->status = FR_OK;
        } else if (mb->drive < CPNET_MAX_DRIVES) {
            if (drives[mb->drive].mounted)
                unmount_drive(mb->drive);
            mb->status = FR_OK;
        } else {
            mb->status = FR_INVALID_DRIVE;
        }
        return;
    }

    /* Unresolved NUL-terminated path copied from guest RAM. */
    char raw[CPNET_ROOT_MAX + 8];
    if (mb->pathaddr == 0) {
        raw[0] = '\0';
    } else if (!mem_read_cstr(mb->pathaddr, raw, sizeof raw)) {
        mb->status = FR_INVALID_NAME;
        return;
    }

    /* Normalized export root assembled by mount_dir(). */
    char resolved[CPNET_ROOT_MAX];
    mb->status = mount_dir(mb->drive, raw, (mb->flags & CPNET_RO) != 0, true, resolved, NULL);
}

void cpnet_dma_info(cpnet_mount_mailbox_t* mb)
{
    if (mb->drive >= CPNET_MAX_DRIVES) {
        mb->flags = 0;
        mb->status = FR_INVALID_DRIVE;
        return;
    }

    /* Mounted entry or NULL, used to build the NET_INFO reply. */
    const cpnet_drive_t* d = cpnet_get_drive(mb->drive);
    mb->flags = d ? (CPNET_MOUNTED | (d->readonly ? CPNET_RO : 0)) : 0;
    if (mb->maxlen > 0 && mb->pathaddr != 0)
        mb->status = (uint8_t)mem_write_cstr(mb->pathaddr, mb->maxlen, d ? d->root : "", NULL);
    else if (mb->maxlen > 0 && (uint32_t)mb->pathaddr + mb->maxlen > 0x10000UL)
        mb->status = FR_INVALID_PARAMETER;
    else
        mb->status = FR_OK;
}
