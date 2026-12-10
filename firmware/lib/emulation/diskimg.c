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
 * @brief Shared disk image table, DISKS.CFG loader, and block/sector access.
 */

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "ffwrap.h"
#include "harvard.h"

#include "diskimg.h"

/** @brief Convert zero-based track and sector coordinates to the byte offset. */
#define RAW137_OFFSET(track, sector) \
    (((FSIZE_t)(track) * DISKIMG_RAW137_SPT + (sector)) * DISKIMG_RAW137_SIZE)
/** @brief Bytes in a complete 137-byte-sector track. */
#define RAW137_TRACK_BYTES ((uint32_t)DISKIMG_RAW137_SPT * DISKIMG_RAW137_SIZE)
/** @brief Directory used to resolve relative image paths from DISKS.CFG. */
#define DISKIMG_CFG_DIR "/ROMWBW/"

/** @brief Recognized 512-byte floppy geometry for a particular image length. */
typedef struct {
    uint32_t bytes;   /**< Exact image length in bytes. */
    uint8_t media_id; /**< RomWBW media identifier for this geometry. */
    uint8_t spt;      /**< 512-byte sectors per track. */
} floppy_geom_t;

/** @brief Flash lookup table of recognized floppy image sizes. */
static const floppy_geom_t floppy_geoms[] PROGMEM = {
    { 368640UL,  DISKIMG_MID_FD360, 9 },
    { 737280UL,  DISKIMG_MID_FD720, 9 },
    { 1182720UL, DISKIMG_MID_FD111, 15 },
    { 1228800UL, DISKIMG_MID_FD120, 15 },
    { 1474560UL, DISKIMG_MID_FD144, 18 },
};

/** @brief Image slots and their FatFs objects, one per emulated unit. */
static diskimg_slot_t slots[DISKIMG_NUM_DRIVES];
/** @brief Controller callback to invoke before conflicting access to the shared file. */
static diskimg_flush_hook_t flush_hook;

void diskimg_set_flush_hook(diskimg_flush_hook_t hook)
{
    flush_hook = hook;
}

const diskimg_slot_t* diskimg_get(uint8_t unit)
{
    return unit < DISKIMG_NUM_DRIVES ? &slots[unit] : NULL;
}

uint8_t diskimg_is_mounted(uint8_t unit)
{
    return unit < DISKIMG_NUM_DRIVES && slots[unit].mounted;
}

bool diskimg_is_cluster_mounted(DWORD sclust)
{
    if (sclust == 0)
        return false;
    /* u selects each slot in the table. */
    for (uint8_t u = 0; u < DISKIMG_NUM_DRIVES; u++) {
        if (slots[u].mounted && slots[u].fp.obj.sclust == sclust)
            return true;
    }
    return false;
}

FRESULT diskimg_probe_cluster(const char* path, DWORD* out_sclust)
{
    if (out_sclust)
        *out_sclust = 0;
    /* Temporary read-only probe. fr tracks the open status and sclust survives the close. */
    FIL probe;
    FRESULT fr = f_open(&probe, path, FA_READ);
    if (fr != FR_OK)
        return fr == FR_NO_FILE ? FR_OK : fr;
    DWORD sclust = probe.obj.sclust;
    f_close(&probe);
    if (out_sclust)
        *out_sclust = sclust;
    return diskimg_is_cluster_mounted(sclust) ? FR_DENIED : FR_OK;
}

FRESULT diskimg_unmount(uint8_t unit)
{
    if (unit >= DISKIMG_NUM_DRIVES)
        return FR_INVALID_PARAMETER;

    /* Mutable metadata for this unit and its owned file. */
    diskimg_slot_t* slot = &slots[unit];
    if (!slot->mounted)
        return FR_OK;

    if (flush_hook) {
        /* Flush result determines whether the shared file can be closed. */
        FRESULT fr = flush_hook(unit);
        if (fr != FR_OK)
            return fr;
    }

    /* Close result determines whether the slot can be cleared. */
    FRESULT fr = ffw_close(&slot->fp);
    if (fr != FR_OK)
        return fr;

    memset(slot, 0, sizeof *slot);
    return FR_OK;
}

void diskimg_unmount_cfg(void)
{
    /* u selects each slot in the table. */
    for (uint8_t u = 0; u < DISKIMG_NUM_DRIVES; u++) {
        if (slots[u].mounted && slots[u].from_cfg)
            diskimg_unmount(u);
    }
}

/** @brief Recognize a 512-byte floppy image by its exact length.
 * @param fsize Image length in bytes.
 * @param[out] slot Mounted slot whose geometry is filled on a match.
 * @return One for a match, otherwise zero.
 */
static uint8_t detect_floppy(FSIZE_t fsize, diskimg_slot_t* slot)
{
    /* i selects a known geometry. expected is the exact image length for that entry. */
    for (uint8_t i = 0; i < sizeof floppy_geoms / sizeof floppy_geoms[0]; i++) {
        uint32_t expected = pgm_read_dword(&floppy_geoms[i].bytes);
        if (fsize == expected) {
            slot->format = DISKIMG_FMT_RAW512_FD;
            slot->media_id = pgm_read_byte(&floppy_geoms[i].media_id);
            slot->dev_attr = 0x80;
            slot->spt = pgm_read_byte(&floppy_geoms[i].spt);
            slot->blocks = expected / DISKIMG_BLOCK_SIZE;
            return 1;
        }
    }
    return 0;
}

uint8_t diskimg_mount(uint8_t unit, const char* filename, uint8_t flags)
{
    if (unit >= DISKIMG_NUM_DRIVES) {
        if (!(flags & DISKIMG_MNT_QUIET))
            printf_P(PSTR("error: valid drive numbers are 0-%d\n"), DISKIMG_NUM_DRIVES - 1);
        return 0;
    }
    if (diskimg_unmount(unit) != FR_OK)
        return 0;

    /* Mutable metadata for this unit and its owned file. */
    diskimg_slot_t* slot = &slots[unit];
    memset(slot, 0, sizeof *slot);

    /* Open result and whether the selected open mode is read-only. */
    FRESULT fr;
    uint8_t readonly = 0;
    if (flags & DISKIMG_MNT_CREATE) {
        fr = ffw_open(&slot->fp, NULL, filename, FA_READ | FA_WRITE | FA_OPEN_ALWAYS);
    } else if (flags & DISKIMG_MNT_READONLY) {
        readonly = 1;
        fr = (flags & DISKIMG_MNT_QUIET)
            ? f_open(&slot->fp, filename, FA_READ | FA_OPEN_EXISTING)
            : ffw_open(&slot->fp, NULL, filename, FA_READ | FA_OPEN_EXISTING);
    } else {
        fr = f_open(&slot->fp, filename, FA_READ | FA_WRITE | FA_OPEN_EXISTING);
        if (fr == FR_DENIED) {
            fr = f_open(&slot->fp, filename, FA_READ | FA_OPEN_EXISTING);
            if (fr == FR_OK)
                readonly = 1;
        }
        if (fr != FR_OK && !(flags & DISKIMG_MNT_QUIET))
            printf_P(PSTR("error opening '%s': %S\n"), filename, ffw_error(fr));
    }
    if (fr != FR_OK)
        return 0;

    slot->mounted = 1;
    slot->readonly = readonly;
    slot->from_cfg = (flags & DISKIMG_MNT_FROM_CFG) ? 1 : 0;

    /* buf holds the signature probe. br is the actual count and read_fr is the read status. */
    UINT br = 0;
    uint8_t buf[3] = { 0 };
    FRESULT read_fr = (flags & DISKIMG_MNT_QUIET)
        ? f_read(&slot->fp, buf, sizeof buf, &br)
        : ffw_read(&slot->fp, buf, sizeof buf, &br);

    /* Full file length and a flag for three leading E5h signature bytes. */
    FSIZE_t fsize = f_size(&slot->fp);
    uint8_t is_simh_hdr = (read_fr == FR_OK && br == sizeof buf &&
                           buf[0] == 0xE5 && buf[1] == 0xE5 && buf[2] == 0xE5);

    if (detect_floppy(fsize, slot))
        return 1;

    if (fsize >= DISKIMG_BLOCK_SIZE && (fsize % DISKIMG_BLOCK_SIZE) == 0 &&
        !((fsize % RAW137_TRACK_BYTES) == 0 && is_simh_hdr)) {
        /* 512-byte block count, capped at the supported file-offset ceiling. */
        uint32_t blocks = (uint32_t)(fsize / DISKIMG_BLOCK_SIZE);
        if (blocks > DISKIMG_MAX_BLOCKS)
            blocks = DISKIMG_MAX_BLOCKS;
        slot->format = DISKIMG_FMT_RAW512_HD;
        slot->media_id = DISKIMG_MID_HD;
        slot->dev_attr = (blocks > 16640UL) ? 0x20 : 0x00;
        slot->spt = 16;
        slot->blocks = blocks;
        return 1;
    }

    slot->format = read_fr != FR_OK ? DISKIMG_FMT_UNKNOWN
                 : is_simh_hdr      ? DISKIMG_FMT_SIMH
                                    : DISKIMG_FMT_ALTAIR;
    return 1;
}

/** @brief Read a bounded, comment-stripped DISKS.CFG line.
 * @param fp Open configuration file.
 * @param rbuf Reusable 32-byte input buffer.
 * @param[in,out] rpos Next byte offset in the refill buffer.
 * @param[in,out] rlen Valid bytes in the refill buffer.
 * @param[out] line NUL-terminated configuration text.
 * @param cap Capacity of line, including the terminator.
 * @return Zero when no line remains, one for usable text, or two for overflow.
 */
static int read_cfg_line(FIL* fp, uint8_t* rbuf, UINT* rpos, UINT* rlen, char* line, size_t cap)
{
    /* len counts stored text bytes. in_comment skips the tail and overflow marks a clipped line. */
    size_t len = 0;
    uint8_t in_comment = 0, overflow = 0;
    for (;;) {
        if (*rpos >= *rlen) {
            *rpos = *rlen = 0;
            if (f_read(fp, rbuf, 32, rlen) != FR_OK || *rlen == 0) {
                line[len] = '\0';
                return len > 0 ? (overflow ? 2 : 1) : 0;
            }
        }
        /* Next configuration byte, consumed from the refill buffer. */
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

/** @brief Mount one configuration entry in a free slot.
 * @param[in,out] line Mutable line split into whitespace-delimited tokens.
 * @param[in,out] next_unit Next candidate when the line omits an explicit unit.
 */
static void parse_cfg_line(char* line, uint8_t* next_unit)
{
    /* tok holds up to six token pointers. ntok counts them and t is the current token. */
    char* tok[6];
    uint8_t ntok = 0;
    for (char* t = strtok_P(line, PSTR(" \t\r")); t && ntok < 6;
         t = strtok_P(NULL, PSTR(" \t\r")))
        tok[ntok++] = t;
    if (ntok == 0)
        return;

    /* Target unit, first option index, and path token. */
    uint8_t unit, opt_idx;
    const char* path;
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

    /* Mount options accumulated by scanning the remaining tokens with i. */
    uint8_t flags = DISKIMG_MNT_FROM_CFG | DISKIMG_MNT_QUIET;
    for (uint8_t i = opt_idx; i < ntok; i++) {
        if (strcasecmp_P(tok[i], PSTR("ro")) == 0)
            flags |= DISKIMG_MNT_READONLY;
    }

    /* Qualified image path. plen is the path length and dlen is the optional directory prefix length. */
    char fullpath[64];
    size_t plen = strlen(path);
    if (path[0] == '/') {
        if (plen >= sizeof fullpath)
            return;
        memcpy(fullpath, path, plen + 1);
    } else {
        size_t dlen = sizeof DISKIMG_CFG_DIR - 1;
        if (dlen + plen >= sizeof fullpath)
            return;
        memcpy_P(fullpath, PSTR(DISKIMG_CFG_DIR), dlen);
        memcpy(fullpath + dlen, path, plen + 1);
    }
    diskimg_mount(unit, fullpath, flags);
}

__attribute__((noinline)) uint8_t diskimg_load_config(void)
{
    diskimg_unmount_cfg();

    /* Path buffer for the configuration file or a fallback image, with cfg as the open input. */
    char path[18];
    strcpy_P(path, PSTR("/ROMWBW/DISKS.CFG"));
    FIL cfg;
    if (f_open(&cfg, path, FA_READ) == FR_OK) {
        /* rbuf holds refill bytes, with rpos indexing the next byte and rlen the valid count. */
        uint8_t rbuf[32];
        UINT rpos = 0, rlen = 0;
        /* line holds one record, next_unit selects a free slot, and rc reports parsing eligibility. */
        char line[64];
        uint8_t next_unit = 0;
        int rc;
        while ((rc = read_cfg_line(&cfg, rbuf, &rpos, &rlen, line, sizeof line)) != 0) {
            if (rc == 1)
                parse_cfg_line(line, &next_unit);
        }
        f_close(&cfg);
    } else {
        strcpy_P(path, PSTR("/ROMWBW/HD0.IMG"));
        /* u selects the slot and filename digit for each fallback disk. */
        for (uint8_t u = 0; u < 4; u++) {
            if (!diskimg_is_mounted(u)) {
                path[10] = (char)('0' + u);
                diskimg_mount(u, path, DISKIMG_MNT_FROM_CFG | DISKIMG_MNT_QUIET);
            }
        }
    }

    /* Result mask populated from the mounted block slots. */
    uint8_t mask = 0;
    /* u selects each slot in the table. */
    for (uint8_t u = 0; u < DISKIMG_NUM_DRIVES; u++) {
        if (slots[u].mounted &&
            (slots[u].format == DISKIMG_FMT_RAW512_HD || slots[u].format == DISKIMG_FMT_RAW512_FD))
            mask |= (uint8_t)(1u << u);
    }
    return mask;
}

/** @brief Seek to a raw sector, rewinding first after a previous disk I/O error.
 * @param unit Mounted image slot.
 * @param track Zero-based track.
 * @param sector Zero-based sector within the track.
 * @return FR_OK at the requested position or a FatFs error.
 */
static FRESULT raw137_seek(uint8_t unit, uint8_t track, uint8_t sector)
{
    if (unit >= DISKIMG_NUM_DRIVES || !slots[unit].mounted)
        return FR_NOT_READY;

    /* Mounted image handle whose file cursor will be moved. */
    FIL* fp = &slots[unit].fp;
    if (f_error(fp) == FR_DISK_ERR) {
        // FatFs can leave the cursor between clusters after an I/O error.
        // Rewind to retry from the first cluster of the same mounted image.
        fp->err = FR_OK;
        /* Rewind result during recovery from a disk error. */
        FRESULT fr = ffw_seek(fp, 0);
        if (fr != FR_OK) {
            fp->err = FR_DISK_ERR;
            return fr;
        }
    }

    /* Requested byte offset and resulting seek status. */
    FSIZE_t offset = RAW137_OFFSET(track, sector);
    FRESULT fr = ffw_seek(fp, offset);
    if (fr == FR_OK && f_tell(fp) != offset) {
        printf_P(PSTR("disk image seek did not reach requested sector\n"));
        return FR_DENIED;
    }
    return fr;
}

FRESULT diskimg_read_raw137(uint8_t unit, uint8_t track, uint8_t sector, uint8_t* buf, UINT* br)
{
    /* Seek result gates the following transfer. */
    FRESULT fr = raw137_seek(unit, track, sector);
    return fr == FR_OK ? ffw_read(&slots[unit].fp, buf, DISKIMG_RAW137_SIZE, br) : fr;
}

FRESULT diskimg_write_raw137(uint8_t unit, uint8_t track, uint8_t sector, const uint8_t* buf, UINT* bw)
{
    /* Seek result gates the following transfer. */
    FRESULT fr = raw137_seek(unit, track, sector);
    return fr == FR_OK ? ffw_write(&slots[unit].fp, buf, DISKIMG_RAW137_SIZE, bw) : fr;
}

/** @brief Validate the block, flush the floppy cache, and seek the image.
 * @param unit Slot number.
 * @param lba Block number. Bit 31 is ignored.
 * @param writing Nonzero for a write, which requires writable media.
 * @param[out] out_slot Slot with its file positioned at the block on success.
 * @return DISKIMG_OK or the applicable DISKIMG_ERR_* code.
 */
static uint8_t prepare_block_io(uint8_t unit, uint32_t lba, uint8_t writing, diskimg_slot_t** out_slot)
{
    if (unit >= DISKIMG_NUM_DRIVES)
        return DISKIMG_ERR_NOMEDIA;
    /* Mutable metadata for this unit and its owned file. */
    diskimg_slot_t* slot = &slots[unit];
    if (!slot->mounted ||
        (slot->format != DISKIMG_FMT_RAW512_HD && slot->format != DISKIMG_FMT_RAW512_FD))
        return DISKIMG_ERR_NOMEDIA;
    if (writing && slot->readonly)
        return DISKIMG_ERR_RO;

    lba &= 0x7FFFFFFFUL;
    if (lba >= slot->blocks || lba >= DISKIMG_MAX_BLOCKS)
        return DISKIMG_ERR_RANGE;

    if (flush_hook && flush_hook(unit) != FR_OK)
        return DISKIMG_ERR_IO;
    if (f_lseek(&slot->fp, (FSIZE_t)lba * DISKIMG_BLOCK_SIZE) != FR_OK)
        return DISKIMG_ERR_IO;

    *out_slot = slot;
    return DISKIMG_OK;
}

uint8_t diskimg_read_block(uint8_t unit, uint32_t lba, uint8_t* buf)
{
    /* Resolved slot and preparation status from the shared block seek. */
    diskimg_slot_t* slot;
    uint8_t st = prepare_block_io(unit, lba, 0, &slot);
    if (st != DISKIMG_OK)
        return st;

    /* Actual bytes read. A full block is required for success. */
    UINT br = 0;
    return (f_read(&slot->fp, buf, DISKIMG_BLOCK_SIZE, &br) == FR_OK && br == DISKIMG_BLOCK_SIZE)
        ? DISKIMG_OK : DISKIMG_ERR_IO;
}

uint8_t diskimg_write_block(uint8_t unit, uint32_t lba, const uint8_t* buf)
{
    /* Resolved slot and preparation status from the shared block seek. */
    diskimg_slot_t* slot;
    uint8_t st = prepare_block_io(unit, lba, 1, &slot);
    if (st != DISKIMG_OK)
        return st;

    /* Actual bytes written, checked before syncing the image. */
    UINT bw = 0;
    return (ffw_write_exact(&slot->fp, buf, DISKIMG_BLOCK_SIZE, &bw) == FR_OK &&
            f_sync(&slot->fp) == FR_OK)
        ? DISKIMG_OK : DISKIMG_ERR_IO;
}
