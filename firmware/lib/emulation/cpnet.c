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

#include "cpmclock.h"
#include "ff.h"
#include "ffwrap.h"
#include "harvard.h"
#include "memory.h"

#include "cpnet.h"
#include "fcb.h"

/** @brief Network-specific CP/NET function numbers. */
enum {
    CPNET_N_LOGIN      = 64, /**< Record the active requester. */
    CPNET_N_LOGOFF     = 65, /**< Close the requester filesystem state and clear login. */
    CPNET_N_SETCOMPAT  = 70, /**< Acknowledge requester compatibility attributes. */
    CPNET_N_GETSRVSTAT = 71, /**< Return the server status and requester table. */
    CPNET_N_SETDEFPW  = 106, /**< Accept a default password on a passwordless server. */
    CPNET_NTWKDN       = 0xFE, /**< Shut down requester state without sending a reply. */
    CPNET_NTWKIN       = 0xFF, /**< Initialize the client node identity. */
};

enum {
    CPNET_IO_ERROR = 1, /**< General host I/O failure. */
    CPNET_DISK_RO = 2, /**< Drive is write-protected. */
    CPNET_FILE_RO = 3, /**< File is read-only. */
    CPNET_SELECT_ERROR = 4, /**< Drive has no mounted export. */
    CPNET_FILE_EXISTS = 8, /**< Destination name already exists. */
    CPNET_INVALID_FCB = 9, /**< Malformed FCB or file request. */
    CPNET_NOT_LOGGED_IN = 12, /**< Requester has no active session. */
    CPNET_INVALID_FILE_ID = 13, /**< Unknown file or lock ID. */
    CPNET_MAX_USER = 15, /**< Largest user number accepted by the network requester. */
    CPNET_NO_DRIVE = 0xff, /**< Sentinel for an inactive directory search or absent temporary drive. */
    CPNET_LABEL_PRESENT = 0x01, /**< CP/M 3 directory label exists. */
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

#if DEBUG_CPNET
uint8_t cpnet_debug;
#endif

/** @brief Mounted export table, indexed by the zero-based network drive. */
static cpnet_drive_t drives[CPNET_MAX_DRIVES];
/** @brief Requester ID used in the server status response. */
static uint8_t client_id = CPNET_DEFAULT_CLIENT_ID;
/** @brief Whether server status reports a logged-in requester. */
static bool logged_in = false;
/** @brief Temporary BDOS write protection for this requester. */
static uint8_t requester_ro;
/** @brief Active network search, including its drive and requesting user. */
static struct {
    uint8_t drive; /**< Zero-based export, or CPNET_NO_DRIVE. */
    uint8_t user; /**< User supplied to Search First. */
    uint8_t next_slot; /**< Index of the next buffered entry to return. */
    uint8_t end_slot; /**< First unused slot in the buffered sector. */
    uint16_t sectors; /**< Count of full-search sectors returned so far. */
    bool full; /**< Include every user in this search. */
    bool sector; /**< Return complete CP/M 3 directory sectors. */
    bool exhausted; /**< Directory ended while filling the buffered sector. */
} search = { .drive = CPNET_NO_DRIVE }; /**< Cursor retained between network search requests. */
/** @brief The one firmware packet buffer shared by requests and replies. */
static cpnet_msg_t dma_pkt;
/** @brief Whether the buffer holds a response that RECV can consume. */
static bool dma_has_reply = false;

const cpnet_drive_t* cpnet_get_drive(uint8_t drive)
{
    return (drive < CPNET_MAX_DRIVES && drives[drive].mounted) ? &drives[drive] : NULL;
}

/** @brief Check monitor and requester write protection.
 * @param drive Zero-based mounted drive.
 * @return True when either setting protects the drive.
 */
static bool drive_readonly(uint8_t drive)
{
    return drives[drive].readonly || (requester_ro & (1u << drive));
}

/** @brief Encode mounted drives as a bit vector.
 * @param ro_only Include only read-only mounts when true.
 * @return Drive mask, with bit zero for A:.
 */
static uint8_t drive_vector(bool ro_only)
{
    /* Bit mask returned to the guest. i selects each exported drive. */
    uint8_t vec = 0;
    uint8_t bit = 1;
    for (uint8_t i = 0; i < CPNET_MAX_DRIVES; i++, bit <<= 1) {
        if (drives[i].mounted && (!ro_only || drives[i].readonly || (requester_ro & bit)))
            vec |= bit;
    }
    return vec;
}

/** @brief Flush cached files on selected exports.
 * @param mask Drive selection, with bit zero for A:.
 * @param close Close flushed files when true, otherwise keep them open.
 * @return First FatFs failure, or FR_OK.
 */
static FRESULT flush_drives(uint8_t mask, bool close)
{
    FRESULT result = FR_OK;
    for (uint8_t drive = 0; drive < CPNET_MAX_DRIVES; ++drive, mask >>= 1) {
        if ((mask & 1) && drives[drive].mounted) {
            FRESULT fr = close ? cpmfs_close_root(drives[drive].root) : cpmfs_sync(drives[drive].root);
            if (result == FR_OK)
                result = fr;
        }
    }
    return result;
}

/** @brief Release file handles and the network search for selected exports.
 * @param mask Drive selection, with bit zero for A:.
 * @return First FatFs failure, or FR_OK.
 */
static FRESULT release_drives(uint8_t mask)
{
    FRESULT result = flush_drives(mask, true);
    if (result == FR_OK && search.drive != CPNET_NO_DRIVE && (mask & (1u << search.drive))) {
        result = cpmfs_close_network_search();
        if (result == FR_OK)
            search.drive = CPNET_NO_DRIVE;
    }
    return result;
}

/** @brief Release selected exports and clear their requester write protection.
 * @param mask Drive selection, with bit zero for A:.
 * @return FR_OK if the selected drives were reset, or a FatFs error.
 */
static FRESULT reset_drives(uint8_t mask)
{
    FRESULT result = release_drives(mask);
    if (result == FR_OK)
        requester_ro &= (uint8_t)~mask;
    return result;
}

/** @brief Reset selected drives and remove their exports.
 * @param mask Drive selection, with bit zero for A:.
 * @return FR_OK on success. A flush failure leaves the exports mounted.
 */
static FRESULT unmount_drives(uint8_t mask)
{
    FRESULT fr = reset_drives(mask);
    if (fr == FR_OK) {
        for (uint8_t drive = 0; drive < CPNET_MAX_DRIVES; ++drive, mask >>= 1) {
            if (mask & 1)
                drives[drive].mounted = false;
        }
    }
    return fr;
}

/** @brief Release network drive state and log out the requester.
 * @return FR_OK on success, or the error that prevented logout.
 */
static FRESULT end_session(void)
{
    FRESULT fr = reset_drives(UINT8_MAX);
    if (fr == FR_OK)
        logged_in = false;
    return fr;
}

/** @brief Replace the payload with a single byte.
 * @param pkt Mutable reply packet.
 * @param val Byte to return.
 */
static void reply_byte(cpnet_msg_t* pkt, uint8_t val)
{
    pkt->msg[0] = val;
    pkt->siz = 0;
}

/** @brief Return an extended two-byte network error.
 * @param pkt Reply packet.
 * @param code Extended error following FFh.
 */
static void reply_error(cpnet_msg_t* pkt, uint8_t code)
{
    pkt->msg[0] = CPMFS_ERROR;
    pkt->msg[1] = code;
    pkt->siz = 1;
}

/** @brief Translate a flush or reset result into a network reply.
 * @param pkt Reply packet.
 * @param fr Operation result.
 */
static void reply_result(cpnet_msg_t* pkt, FRESULT fr)
{
    if (fr == FR_OK)
        reply_byte(pkt, CPMFS_OK);
    else
        reply_error(pkt, CPNET_IO_ERROR);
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
    pkt->msg[1 + offsetof(dir_t, s1)] = cpmfs_network_search_byte_count();
    pkt->siz = sizeof(dir_t);
}

/** @brief Return a status byte and the resulting FCB.
 * @param pkt Mutable reply packet.
 * @param ret CP/M operation status.
 */
static void reply_fcb(cpnet_msg_t* pkt, uint8_t ret)
{
    pkt->msg[0] = ret;
    pkt->siz = sizeof(fcb_t);
}

/** @brief Build the fixed-size server status response.
 * @param pkt Reply, including the current client only if logged in.
 */
static void handle_srvstat(cpnet_msg_t* pkt)
{
    memset(pkt->msg, 0, 23);
    pkt->msg[0] = CPNET_NO_DRIVE;
    for (uint8_t drive = 0; drive < CPNET_MAX_DRIVES; ++drive) {
        if (drives[drive].mounted && !drive_readonly(drive)) {
            pkt->msg[0] = drive;
            break;
        }
    }
    pkt->msg[2] = CPNET_SERVER_ID;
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
    if (!cpm3_get_clock(pkt->msg))
        memset(pkt->msg, 0, 5);
    pkt->siz = 4;
}

/** @brief Translate a FatFs result to an extended network error.
 * @param fr Filesystem result.
 * @return Zero for success or an ordinary lookup miss, otherwise the network error.
 */
static uint8_t fat_error(FRESULT fr)
{
    switch (fr) {
    case FR_OK:
    case FR_NO_FILE:
    case FR_NO_PATH:
        return 0;
    case FR_WRITE_PROTECTED:
        return CPNET_DISK_RO;
    case FR_INVALID_DRIVE:
        return CPNET_SELECT_ERROR;
    case FR_EXIST:
        return CPNET_FILE_EXISTS;
    case FR_INVALID_NAME:
    case FR_INVALID_PARAMETER:
        return CPNET_INVALID_FCB;
    default:
        return CPNET_IO_ERROR;
    }
}

/** @brief End a search and return an ordinary miss or an extended error.
 * @param pkt Reply packet.
 * @param fr Result from the directory scan.
 */
static void reply_search_miss(cpnet_msg_t* pkt, FRESULT fr)
{
    search.drive = CPNET_NO_DRIVE;
    uint8_t error = fat_error(fr);
    if (error)
        reply_error(pkt, error);
    else
        reply_byte(pkt, CPMFS_ERROR);
}

/** @brief Assemble a CP/M 3 full-search sector and retain its occupied slot range.
 * @param pkt Destination reply packet.
 * @param first Include the directory label in slot zero.
 * @param st Status of the first extent lookup.
 * @param entry Current extent and scratch space for subsequent lookups.
 * @param fr FatFs result of the first lookup.
 */
static void reply_dir_sector(cpnet_msg_t* pkt, bool first, uint8_t st, dir_t* entry, FRESULT fr)
{
    uint8_t* sector = &pkt->msg[1];
    uint8_t slot = 0;
    if (first) {
        memset(sector, 0, sizeof(dir_t));
        sector[0] = 0x20;
        memcpy_P(&sector[1], PSTR("Z80CTRL    "), 11);
        sector[12] = CPNET_LABEL_PRESENT;
        ++slot;
    }
    for (; slot < 4 && st == CPMFS_OK; ++slot) {
        entry->s1 = cpmfs_network_search_byte_count();
        memcpy(&sector[slot * sizeof(dir_t)], entry, sizeof(dir_t));
        /* Leave the next sector's first result for the next request. */
        if (slot < 3)
            st = cpmfs_network_search_next(entry, &fr);
    }
    if (fat_error(fr) || slot == 0) {
        cpmfs_close_network_search();
        reply_search_miss(pkt, fr);
        return;
    }
    search.exhausted = st != CPMFS_OK;
    search.next_slot = 1;
    search.end_slot = slot;
    memset(&sector[slot * sizeof(dir_t)], 0, (4 - slot) * sizeof(dir_t));
    for (uint8_t i = slot; i < 4; ++i)
        sector[i * sizeof(dir_t)] = 0xe5;
    ++search.sectors;
    pkt->msg[0] = 0;
    pkt->siz = RECSIZ;
}

/** @brief Start a search for the requested exported drive and user.
 * @param pkt Search First request and resulting directory entry or error.
 * @param req_siz Original payload length minus one.
 */
static void handle_sfirst(cpnet_msg_t* pkt, uint8_t req_siz)
{
    if (req_siz != sizeof(fcb_t) + 1) {
        reply_error(pkt, CPNET_INVALID_FCB);
        return;
    }

    uint8_t user = pkt->msg[1];
    uint8_t dr = pkt->msg[2];
    bool wildcard_user = (dr & 0x7f) == '?';
    uint8_t drive = wildcard_user ? pkt->msg[0] : (uint8_t)(dr - 1);
    const cpnet_drive_t* d = cpnet_get_drive(drive);

    fcb_t fcb;
    memcpy(&fcb, &pkt->msg[2], sizeof(fcb_t));
    if (!d) {
        reply_error(pkt, CPNET_SELECT_ERROR);
        return;
    }
    if (user > CPNET_MAX_USER || (!wildcard_user && fcb.ex != '?' && fcb.ex >= EXTCNT)) {
        reply_error(pkt, CPNET_INVALID_FCB);
        return;
    }

    search.drive = drive;
    search.user = user;
    search.full = wildcard_user;
    search.sector = wildcard_user && (dr & 0x80);
    search.sectors = 0;
    dir_t entry;
    FRESULT fr;
    uint8_t status = cpmfs_network_search_first(d->root, user, wildcard_user, CPNET_MAX_USER,
                                                &fcb, &entry, &fr);
    if (search.sector)
        reply_dir_sector(pkt, true, status, &entry, fr);
    else if (status == CPMFS_OK)
        reply_dir_entry(pkt, &entry);
    else
        reply_search_miss(pkt, fr);
}

/** @brief Continue a search using its saved user-matching rule.
 * @param pkt Search Next request and result.
 * @param req_siz Original payload length minus one.
 */
static void handle_snext(cpnet_msg_t* pkt, uint8_t req_siz)
{
    if (req_siz != 1 || pkt->msg[1] > CPNET_MAX_USER) {
        reply_error(pkt, CPNET_INVALID_FCB);
        return;
    }
    if (search.drive == CPNET_NO_DRIVE || (!search.full && pkt->msg[1] != search.user)) {
        reply_byte(pkt, CPMFS_ERROR);
        return;
    }
    if (!cpmfs_network_search_valid()) {
        reply_search_miss(pkt, cpmfs_close_network_search());
        return;
    }
    if (search.sector) {
        if (search.next_slot < search.end_slot) {
            reply_byte(pkt, search.next_slot++);
            return;
        }
        if (search.exhausted || search.sectors >= CPMFS_DIR_ENTRIES / 4) {
            cpmfs_close_network_search();
            reply_search_miss(pkt, FR_NO_FILE);
            return;
        }
    }

    dir_t entry;
    FRESULT fr;
    uint8_t status = cpmfs_network_search_next(&entry, &fr);
    if (search.sector)
        reply_dir_sector(pkt, false, status, &entry, fr);
    else if (status == CPMFS_OK)
        reply_dir_entry(pkt, &entry);
    else
        reply_search_miss(pkt, fr);
}

/** @brief Validate a lock or unlock request on the single-requester server.
 * @param pkt Request and reply packet.
 * @param requester Source node ID.
 * @param req_siz Request payload length minus one.
 */
static void handle_lock(cpnet_msg_t* pkt, uint8_t requester, uint8_t req_siz)
{
    if (req_siz != sizeof(fcb_t) + 2 || pkt->file.user > CPNET_MAX_USER) {
        reply_error(pkt, CPNET_INVALID_FCB);
        return;
    }
    if (!logged_in || requester != client_id) {
        reply_error(pkt, CPNET_NOT_LOGGED_IN);
        return;
    }

    fcb_t* fcb = &pkt->file.fcb;
    uint8_t user = pkt->file.user;
    char name[13];
    if (!fcb_fatname(name, fcb->fn)) {
        reply_error(pkt, CPNET_INVALID_FCB);
        return;
    }
    const cpnet_drive_t* d = cpnet_get_drive((uint8_t)(fcb->dr - 1));
    if (!d) {
        reply_error(pkt, CPNET_SELECT_ERROR);
        return;
    }

    const uint8_t* wire_id = pkt->file.data;
    uint16_t id = wire_id[0] | ((uint16_t)wire_id[1] << 8);
    char path[CPMFS_PATH_MAX];
    FILINFO info;
    FRESULT fr = cpmfs_find_file(d->root, user, fcb->fn, path, &info);
    uint8_t error = fat_error(fr);
    if (error)
        reply_error(pkt, error);
    else
        reply_fcb(pkt, fr == FR_OK && id == 0 ? CPMFS_OK : CPNET_INVALID_FILE_ID);
}

/** @brief Open a network FCB and honor its last-record byte-count request.
 * @param root Mounted FAT directory.
 * @param user Requesting CP/M user number.
 * @param fcb Input name and output file metadata.
 * @param readonly Enforce read-only access for this export.
 * @return FatFs open result.
 */
static FRESULT open_fcb(const char* root, uint8_t user, fcb_t* fcb, bool readonly)
{
    bool byte_count = fcb->cr == 0xff;
    fcb->fn[6] &= 0x7f;
    fcb->fn[7] &= 0x7f;
    if (byte_count)
        fcb->cr = 0;

    return cpmfs_user_open(root, user, fcb, readonly, byte_count ? &fcb->cr : NULL);
}

/** @brief Validate and execute an FCB request against a FAT export.
 * @param pkt Request and response buffer, including any record payload.
 * @param req_fnc Original file operation number.
 * @param req_siz Original payload length minus one.
 */
static void handle_fcb_op(cpnet_msg_t* pkt, uint8_t req_fnc, uint8_t req_siz)
{
    bool writes_payload = req_fnc == F_WRITE || req_fnc == F_WRITERAND || req_fnc == F_WRITEZF;
    bool accepts_password = req_fnc == F_OPEN || req_fnc == F_CLOSE || req_fnc == F_MAKE ||
                            req_fnc == F_RENAME || req_fnc == F_TRUNC;
    uint8_t expected = sizeof(fcb_t) + (writes_payload ? RECSIZ : 0);
    if ((req_siz != expected && !(accepts_password && req_siz == expected + 8)) ||
        pkt->file.user > CPNET_MAX_USER) {
        reply_error(pkt, CPNET_INVALID_FCB);
        return;
    }
    uint8_t user = pkt->file.user;
    fcb_t* fcb = &pkt->file.fcb;

    uint8_t drive = fcb->dr - 1;
    const cpnet_drive_t* d = cpnet_get_drive(drive);
    bool needs_write = (req_fnc == F_MAKE || writes_payload ||
                        req_fnc == F_DELETE || req_fnc == F_RENAME ||
                        req_fnc == F_ATTRIB || req_fnc == F_TRUNC);
    if (!d) {
        reply_error(pkt, CPNET_SELECT_ERROR);
        return;
    }
    bool readonly = drive_readonly(drive);
    if (needs_write && readonly) {
        reply_error(pkt, CPNET_DISK_RO);
        return;
    }

    bool f5 = (fcb->fn[4] & 0x80) != 0;
    bool f6 = (fcb->fn[5] & 0x80) != 0;
    bool unlocked = f5 && !f6;
    if ((writes_payload || req_fnc == F_TRUNC) && (fcb->fn[6] & 0x80)) {
        reply_error(pkt, CPNET_FILE_RO);
        return;
    }

    FRESULT fr = FR_OK;
    uint8_t st = CPMFS_OK;
    if (req_fnc == F_OPEN) {
        fr = open_fcb(d->root, user, fcb, readonly || f6);
        if (fr == FR_OK && f6)
            fcb->fn[6] |= 0x80;
    } else if (req_fnc == F_DELETE && f5) {
        /* There are no password entries to remove. */
    } else {
        if (req_fnc == F_ATTRIB && f6)
            fr = cpmfs_set_byte_count(d->root, user, fcb->fn, fcb->cr);
        if (fr == FR_OK)
            st = cpmfs_user_fcb_op(req_fnc, d->root, user, fcb, readonly,
                                   pkt->file.data, &fr);
    }

    if (fr != FR_OK && st == CPMFS_OK)
        st = CPMFS_ERROR;
    uint8_t error = fat_error(fr);
    if (st == CPMFS_ERROR && fr == FR_DENIED && needs_write) {
        char path[CPMFS_PATH_MAX];
        FILINFO info;
        if (cpmfs_find_file(d->root, user, fcb->fn, path, &info) == FR_OK && (info.fattrib & AM_RDO))
            error = CPNET_FILE_RO;
    }
    if (st == CPMFS_ERROR && error) {
        reply_error(pkt, error);
    } else if (req_fnc == F_DELETE || req_fnc == F_RENAME || req_fnc == F_ATTRIB) {
        reply_byte(pkt, st);
    } else {
        if (st == CPMFS_OK && unlocked && (req_fnc == F_OPEN || req_fnc == F_MAKE))
            fcb_setrand(fcb, 0);
        reply_fcb(pkt, st);
        if (st == CPMFS_OK && (req_fnc == F_READ || req_fnc == F_READRAND)) {
            pkt->siz = sizeof(fcb_t) + RECSIZ;
        }
    }
}

bool cpnet_dispatch(cpnet_msg_t* pkt)
{
    /* Original source, function and size saved before rewriting the header. */
    uint8_t req_sid = pkt->sid;
    uint8_t req_fnc = pkt->fnc;
    uint8_t req_siz = pkt->siz;

#if DEBUG_CPNET
    if (cpnet_debug)
        printf_P(PSTR("cpnet req: sid=%02x did=%02x fnc=%u siz=%u\n"),
                 req_sid, pkt->did, req_fnc, req_siz);
#endif

    if (pkt->fmt != CPNET_FMT_REQ ||
        (pkt->did != CPNET_SERVER_ID && !(pkt->did == 0xff && req_fnc == CPNET_NTWKIN)))
        return false;

    pkt->fmt = CPNET_FMT_RSP;
    pkt->did = req_sid;
    pkt->sid = CPNET_SERVER_ID;

    if (logged_in && req_sid != client_id && req_fnc != CPNET_NTWKIN &&
        req_fnc != CPNET_N_LOGIN && req_fnc != CPNET_NTWKDN && req_fnc != CPNET_N_GETSRVSTAT) {
        reply_error(pkt, CPNET_NOT_LOGGED_IN);
        return true;
    }

    switch (req_fnc) {
    case CPNET_NTWKIN: {
        FRESULT fr = end_session();
        if (fr == FR_OK) {
            client_id = (req_sid == 0xff || req_sid == 0x00) ? CPNET_DEFAULT_CLIENT_ID : req_sid;
            pkt->did = client_id;
        }
        reply_result(pkt, fr);
        break;
    }
    case CPNET_NTWKDN: {
        if (!logged_in || req_sid == client_id) {
            FRESULT fr = end_session();
            if (fr != FR_OK)
                printf_P(PSTR("error closing CP/NET files: %S\n"), ffw_error(fr));
        }
        return false;
    }
    case CPNET_N_LOGIN:
        if (req_siz != 7 || req_sid == 0x00 || req_sid == 0xff) {
            reply_error(pkt, CPNET_INVALID_FCB);
        } else if (logged_in && req_sid != client_id) {
            reply_byte(pkt, CPMFS_ERROR);
        } else {
            logged_in = true;
            client_id = req_sid;
            reply_byte(pkt, CPMFS_OK);
        }
        break;
    case CPNET_N_LOGOFF:
        reply_result(pkt, end_session());
        break;
    case CPNET_N_SETCOMPAT:
        if (req_siz != 0)
            reply_error(pkt, CPNET_INVALID_FCB);
        else
            reply_byte(pkt, CPMFS_OK);
        break;
    case CPNET_N_SETDEFPW:
        if (req_siz != 7)
            reply_error(pkt, CPNET_INVALID_FCB);
        else
            reply_byte(pkt, CPMFS_OK);
        break;
    case CPNET_N_GETSRVSTAT:
        handle_srvstat(pkt);
        break;
    case DRV_ALLRESET:
        reply_result(pkt, reset_drives(UINT8_MAX));
        break;
    case DRV_SET:
        if (cpnet_get_drive(pkt->msg[0]))
            reply_byte(pkt, CPMFS_OK);
        else
            reply_error(pkt, CPNET_SELECT_ERROR);
        break;
    case DRV_LOGINVEC:
        reply_word(pkt, drive_vector(false));
        break;
    case DRV_ROVEC:
        reply_word(pkt, drive_vector(true));
        break;
    case DRV_SETRO:
        if (cpnet_get_drive(pkt->msg[0])) {
            requester_ro |= 1u << pkt->msg[0];
            reply_byte(pkt, CPMFS_OK);
        } else {
            reply_error(pkt, CPNET_SELECT_ERROR);
        }
        break;
    case DRV_ALLOCVEC:
        if (!cpnet_get_drive(pkt->msg[0]))
            reply_error(pkt, CPNET_SELECT_ERROR);
        else {
            memset(pkt->msg, 0, CPMFS_ALV_BYTES);
            pkt->msg[0] = CPMFS_ALV_FIRST_BYTE;
            pkt->siz = (uint8_t)(CPMFS_ALV_BYTES - 1);
        }
        break;
    case DRV_DPB:
        if (!cpnet_get_drive(pkt->msg[0])) {
            reply_error(pkt, CPNET_SELECT_ERROR);
        } else {
            memcpy_P(pkt->msg, cpnet_dpb, sizeof cpnet_dpb);
            pkt->siz = (uint8_t)(sizeof cpnet_dpb - 1);
        }
        break;
    case DRV_RESET:
    case DRV_ACCESS:
    case DRV_FREE:
        if (req_siz != 1)
            reply_error(pkt, CPNET_INVALID_FCB);
        else if (req_fnc == DRV_RESET)
            reply_result(pkt, reset_drives(pkt->msg[0]));
        else if (req_fnc == DRV_FREE)
            reply_result(pkt, release_drives(pkt->msg[0]));
        else
            reply_byte(pkt, CPMFS_OK);
        break;
    case F_LOCK:
    case F_UNLOCK:
        handle_lock(pkt, req_sid, req_siz);
        break;
    case DRV_SPACE:
        if (!cpnet_get_drive(pkt->msg[0])) {
            reply_error(pkt, CPNET_SELECT_ERROR);
        } else {
            pkt->msg[0] = (uint8_t)CPMFS_FREE_RECORDS;
            pkt->msg[1] = (uint8_t)(CPMFS_FREE_RECORDS >> 8);
            pkt->msg[2] = (uint8_t)(CPMFS_FREE_RECORDS >> 16);
            pkt->siz = 2;
        }
        break;
    case F_FLUSH:
        reply_result(pkt, flush_drives(UINT8_MAX, false));
        break;
    case F_FREEBLK:
        reply_result(pkt, flush_drives(UINT8_MAX, true));
        break;
    case F_DIRLBL:
        if (!cpnet_get_drive(pkt->msg[0]))
            reply_error(pkt, CPNET_SELECT_ERROR);
        else
            reply_byte(pkt, CPNET_LABEL_PRESENT);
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
        handle_fcb_op(pkt, req_fnc, req_siz);
        break;
    default:
        reply_error(pkt, CPNET_NOT_LOGGED_IN);
        break;
    }

#if DEBUG_CPNET
    if (cpnet_debug)
        printf_P(PSTR("cpnet rsp: did=%02x fnc=%u siz=%u st=%02x\n"),
                 pkt->did, pkt->fnc, pkt->siz, pkt->msg[0]);
#endif
    return true;
}

void cpnet_dma_reset(void)
{
    dma_has_reply = false;
    search.drive = CPNET_NO_DRIVE;
}

void cpnet_dma_send(uint16_t addr)
{
    dma_has_reply = false;
    if (addr > 0xFFFAu)
        return;

    mem_read(addr, &dma_pkt, 5);
    /* Actual request payload length, including the one implied by the wire encoding. */
    uint16_t payload = (uint16_t)dma_pkt.siz + 1u;
    if (addr > UINT16_MAX - 5u - dma_pkt.siz)
        return;

    mem_read((uint16_t)(addr + 5u), dma_pkt.msg, payload);
    dma_has_reply = cpnet_dispatch(&dma_pkt);
}

void cpnet_dma_recv(uint16_t addr)
{
    if (!dma_has_reply)
        return;

    /* Complete response length, including its header. */
    uint16_t total = (uint16_t)5u + (uint16_t)dma_pkt.siz + 1u;
    if (addr <= UINT16_MAX - 5u - dma_pkt.siz)
        mem_write(addr, &dma_pkt, total);
    dma_has_reply = false;
}

/** @brief Resolve a path and replace a drive export with the resulting directory.
 * Only replace the existing entry after path resolution succeeds.
 * @param drive Zero-based drive slot.
 * @param raw Absolute or relative path, or NULL for the base directory.
 * @param readonly New export's write protection.
 * @param out Scratch and resolved path output.
 * @param path_is_file Flag set when the resolved path names a regular file.
 * @return FatFs result.
 */
static FRESULT mount_dir(uint8_t drive, const char* raw, bool readonly,
                         char out[CPNET_ROOT_MAX], bool* path_is_file)
{
    if (drive >= CPNET_MAX_DRIVES)
        return FR_INVALID_DRIVE;

    /* Length of the resolved path in out, starting at the root slash. */
    size_t len = 1;
    out[0] = '/';
    out[1] = '\0';

    if (raw == NULL || raw[0] != '/') {
        FRESULT fr = f_getcwd(out, CPNET_ROOT_MAX);
        if (fr != FR_OK)
            return fr;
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

    if (len > 1) {
        /* Metadata used to verify the resolved directory. */
        FILINFO info;
        /* Status of checking that the resolved directory exists. */
        FRESULT fr = f_stat(out, &info);
        if (fr != FR_OK)
            return fr;
        if (!(info.fattrib & AM_DIR)) {
            *path_is_file = true;
            return FR_NO_PATH;
        }
    }

    FRESULT fr = reset_drives(1u << drive);
    if (fr != FR_OK)
        return fr;
    strcpy(drives[drive].root, out);
    drives[drive].mounted = true;
    drives[drive].readonly = readonly;
    return FR_OK;
}

bool cpnet_mount(uint8_t drive, const char* path, bool readonly)
{
    /* Normalized export root assembled by mount_dir(). */
    char resolved[CPNET_ROOT_MAX];
    /* Distinguishes a regular file from other mount errors in monitor diagnostics. */
    bool path_is_file = false;
    /* Mount status reported to the monitor. */
    FRESULT fr = mount_dir(drive, path, readonly, resolved, &path_is_file);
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
    FRESULT fr = unmount_drives(1u << drive);
    if (fr == FR_OK)
        printf_P(PSTR("unmounted %c:\n"), 'A' + drive);
    else
        printf_P(PSTR("error unmounting %c: %S\n"), 'A' + drive, ffw_error(fr));
}

void cpnet_unmount_all(void)
{
    FRESULT fr = unmount_drives(UINT8_MAX);
    if (fr == FR_OK)
        printf_P(PSTR("unmounted all CP/NET drives\n"));
    else
        printf_P(PSTR("error unmounting CP/NET drives: %S\n"), ffw_error(fr));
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
