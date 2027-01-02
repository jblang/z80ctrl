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
 * @brief CP/M directory searches and synthesized directory records.
 */

#include <stdio.h>
#include <string.h>

#include "internal.h"
#include "compiler.h"
#include "ffwrap.h"
#include "memory.h"
#include "harvard.h"

#if FEAT_CPM_FAT
/** @brief FAT directory cursor and CP/M extent enumeration state. */
typedef struct {
    DIR dir; /**< Open FatFs directory object. */
    char root[BDOS_ROOT_MAX]; /**< Search directory path. */
    uint8_t name[11]; /**< Current file's CP/M name and attributes. */
    uint8_t mask[11]; /**< Name filter used when match_all is false. */
    uint8_t user; /**< User number returned in synthesized entries. */
    uint8_t extent; /**< Requested extent, or a question mark for all extents. */
    uint32_t size; /**< Current file size in bytes. */
    uint8_t physical; /**< Index of the next 64 KiB physical extent, up to 128 at EOF. */
    bool match_all; /**< Whether to skip the name filter. */
    bool open; /**< Whether the FatFs directory object still needs closing. */
} search_t;

/** @brief FAT write date/time shared by all extents of the current standalone file. */
static uint8_t entry_mtime[4];
/** @brief Drive that owns the search cursor, or UINT8_MAX without a search. */
static uint8_t search_drive = UINT8_MAX;
/** @brief Active FAT directory cursor for both BDOS clients. */
static search_t directory_search;

/** @brief Prefix full CP/M 3 searches with a directory label. */
#if FEAT_CPNET_FAT
static bool directory_label;
#else
static const bool directory_label = false;
#endif

/** @brief Reserve slot three for ZSDOS modification stamps on standalone searches. */
#if FEAT_BDOS_FAT && FEAT_CPNET_FAT
static bool directory_stamped;
#else
static const bool directory_stamped = FEAT_BDOS_FAT;
#endif

static struct {
    dir_t entries[4]; /**< Four directory slots, including optional label or stamps. */
    uint8_t matches; /**< Bit mask of matching slots still to return. */
    uint8_t slot; /**< Most recently returned matching slot. */
    uint8_t extent; /**< Requested extent, or a question mark for all extents. */
    uint16_t sectors; /**< Number of sectors generated so far. */
    FRESULT pending; /**< Status to return after all pending slots are delivered. */
} directory_record; /**< Sector buffer and state for pending matches. */

/** @brief Release the FatFs cursor and retain it for retry on a close error.
 * @param search Search state holding the cursor.
 * @return FatFs close result, or FR_OK if no cursor is open.
 */
static FRESULT close_cursor(search_t* search)
{
    if (!search->open)
        return FR_OK;
    FRESULT fr = f_closedir(&search->dir);
    if (fr == FR_OK || fr == FR_INVALID_OBJECT)
        search->open = false;
    return fr;
}

/** @brief Drop the logical drive binding at launch or after an invalid search. */
void search_forget_drive(void)
{
    search_drive = UINT8_MAX;
}

/** @brief Discard the active directory search state without closing its handle. */
void search_drop(void)
{
    bdos_invalidate_search();
    directory_search.open = false;
    search_forget_drive();
}

/** @brief Close the active cursor if it belongs to a drive being reset.
 * @param drive Zero-based guest drive.
 * @return FatFs close status, or FR_OK if the cursor is unaffected.
 */
FRESULT search_close_drive(uint8_t drive)
{
    return search_drive == drive ? search_close() : FR_OK;
}

/** @brief End the current search and discard its buffered matches.
 * @return FatFs close status, or FR_OK when no search is open.
 */
FRESULT search_close(void)
{
    bdos_invalidate_search();
    FRESULT fr = close_cursor(&directory_search);
    if (fr == FR_OK || fr == FR_INVALID_OBJECT)
        search_forget_drive();
    return fr;
}

/** @brief Close the cursor belonging to a drive being released.
 * @param root Drive root or NULL for any cursor.
 * @return FatFs close result, or FR_OK if the cursor is unaffected.
 */
FRESULT search_close_root(const char* root)
{
    if ((directory_search.open || directory_record.matches) &&
        (!root || !strcasecmp(root, directory_search.root)))
        return search_close();
    return FR_OK;
}

/** @brief End a directory search affected by a mutation.
 * @param path Qualified FAT filename being changed.
 * @return FatFs close status, or FR_OK when the search is unaffected.
 */
FRESULT search_close_path(const char* path)
{
    if ((directory_search.open || directory_record.matches) && path_in_drive(path, directory_search.root))
        return search_close();
    return FR_OK;
}

void bdos_invalidate_search(void)
{
    directory_record.matches = 0;
    directory_record.pending = FR_NO_FILE;
}

/** @brief Store the next matching file and its first requested extent.
 * @param search Open search cursor and matching state.
 * @return FR_OK for a match, FR_NO_FILE at exhaustion, or a FatFs error.
 */
static NOINLINE FRESULT next_file(search_t* search)
{
    FILINFO info;
    for (;;) {
        FRESULT fr = path_next_exposed(&search->dir, &info, search->name);
        if (fr != FR_OK)
            return fr;
        if ((!search->match_all && !fcb_match(search->mask, search->name)) ||
            !path_representable(&info))
            continue;

        uint8_t physical = search->extent == '?' ? 0 : search->extent / BDOS_EXTENTS_PER_ENTRY;
        if (physical && (uint32_t)physical * BDOS_PHYSICAL_EXTENT >= info.fsize)
            continue;

        if (directory_stamped) {
            memcpy(entry_mtime, &info.fdate, 2);
            memcpy(entry_mtime + 2, &info.ftime, 2);
        }
        search->size = info.fsize;
        search->physical = physical;
        fcb_set_attributes(search->name, info.fattrib);
        return FR_OK;
    }
}

/** @brief Synthesize one directory extent and advance the cursor.
 * @param search Search state to advance.
 * @param out_entry Destination for the matching directory entry.
 * @return FR_OK for a result, FR_NO_FILE at exhaustion, or a FatFs error.
 */
static FRESULT next_extent(search_t* search, dir_t* out_entry)
{
    if (!search->open)
        return FR_NO_FILE;
    if (search->extent != '?' || (uint32_t)search->physical * BDOS_PHYSICAL_EXTENT >= search->size) {
        FRESULT fr = next_file(search);
        if (fr != FR_OK) {
            FRESULT closed = close_cursor(search);
            return fr == FR_NO_FILE && closed != FR_OK ? closed : fr;
        }
    }
    out_entry->uu = search->user == UINT8_MAX ? 0 : search->user;
    memcpy(out_entry->fn, search->name, sizeof out_entry->fn);
    fcb_dir_extent(out_entry, search->physical, search->size);
    search->physical++;
    return FR_OK;
}

/** @brief Replace a cursor after flushing cached files in the drive directory.
 * @param search Search state to replace.
 * @param root Drive root selector.
 * @param user Requested CP/M user number.
 * @param fcb Filename pattern and extent selector.
 * @param whole_record True to scan every file and extent while assembling standalone directory sectors.
 * @return FR_OK or a validation, sync, or FatFs error.
 */
static FRESULT open_cursor(search_t* search, const char* root, uint8_t user,
                           const fcb_t* fcb, bool whole_record)
{
    bool all_names = fcb_all_users(fcb);
    search->user = all_names ? UINT8_MAX : user;
    FRESULT fr = close_cursor(search);
    if (fr != FR_OK && fr != FR_INVALID_OBJECT)
        return fr;
    root = path_root(root);
    size_t len = path_root_length(root);
    if (len >= BDOS_ROOT_MAX || user > (whole_record ? BDOS_MAX_USER : 15))
        return FR_INVALID_PARAMETER;
    fr = cache_sync(root);
    if (fr != FR_OK)
        return fr;

    memcpy(search->root, root, len);
    search->root[len] = '\0';
    fr = f_opendir(&search->dir, search->root);
    if (fr != FR_OK)
        return fr;
    search->open = true;
    search->size = 0;
    if (all_names)
        memset(search->mask, '?', sizeof search->mask);
    else
        memcpy(search->mask, fcb->fn, sizeof search->mask);
    directory_record.extent = all_names || fcb->ex == '?' ? '?' : fcb->ex & 0x1f;
    /* Standalone sectors preserve adjacent entries, including nonmatches.
     * Export searches can discard nonmatches while reading the directory. */
    search->match_all = whole_record || all_names;
    search->extent = whole_record ? '?' : directory_record.extent;
    return FR_OK;
}

/** @brief Apply the standalone filename and physical extent filter to a sector slot.
 * @param entry Synthesized directory entry.
 * @return True if the entry matches the current standalone search.
 */
static bool matches_filter(const dir_t* entry)
{
    uint8_t extent = directory_record.extent;
    if (extent != '?' && (entry->s2 ||
        entry->ex / BDOS_EXTENTS_PER_ENTRY != extent / BDOS_EXTENTS_PER_ENTRY))
        return false;
    return fcb_match(directory_search.mask, entry->fn);
}

/** @brief Pack a directory sector and flag the entries that satisfy the search. */
static void fill_sector(void)
{
    memset(directory_record.entries, 0xe5, sizeof directory_record.entries);
    /* The fourth entry holds three 10-byte stamp records. zsdos.bin converts
     * each modification field from FAT to CP/M format before returning it. */
    uint8_t* stamps = (uint8_t*)&directory_record.entries[3];
    uint8_t slot = 0;
    uint8_t slots = 4;
    if (directory_stamped) {
        memset(stamps, 0, sizeof(dir_t));
        stamps[0] = 0x21;
        slots = 3;
    } else if (directory_label && !directory_record.sectors) {
        dir_t* label = &directory_record.entries[0];
        memset(label, 0, sizeof *label);
        label->uu = 0x20;
        memcpy_P(label->fn, PSTR("Z80CTRL    "), 11);
        label->ex = 1;
        directory_record.matches = 1;
        slot = 1;
    }
    directory_record.sectors++;
    for (; slot < slots; slot++) {
        dir_t* entry = &directory_record.entries[slot];
        directory_record.pending = next_extent(&directory_search, entry);
        if (directory_record.pending != FR_OK)
            break;
        if (directory_stamped)
            memcpy(stamps + 5 + 10 * slot, entry_mtime, sizeof entry_mtime);
        else
            entry->s1 = directory_search.size % RECSIZ;
        if (!directory_stamped || matches_filter(entry))
            directory_record.matches |= 1u << slot;
    }
    if (directory_record.pending != FR_OK && directory_record.pending != FR_NO_FILE)
        directory_record.matches = 0;
}

/** @brief Return the next matching slot, generating directory sectors as needed.
 * @return FR_OK for a result, FR_NO_FILE at exhaustion, or a FatFs error.
 */
static FRESULT next_slot(void)
{
    while (directory_record.matches == 0 && directory_record.pending == FR_OK) {
        if ((directory_stamped || directory_label) &&
            directory_record.sectors == BDOS_DIR_ENTRIES / 4) {
            FRESULT closed = close_cursor(&directory_search);
            directory_record.pending = closed == FR_OK ? FR_NO_FILE : closed;
            break;
        }
        fill_sector();
    }
    if (!directory_record.matches)
        return directory_record.pending;
    for (uint8_t slot = 0; slot < 4; slot++) {
        uint8_t bit = 1u << slot;
        if (!(directory_record.matches & bit))
            continue;
        directory_record.matches &= ~bit;
        directory_record.slot = slot;
        break;
    }
    return FR_OK;
}

/** @brief Start a directory search and return its first match.
 * @param root FAT directory to search.
 * @param user CP/M user number, 0–31 for standalone or 0–15 for exports.
 * @param stamped Use the standalone directory format with a timestamp in slot three.
 * @param fcb Filename and extent selector.
 * @return FR_OK for a result, FR_NO_FILE at exhaustion, or a FatFs error.
 */
FRESULT search_begin(const char* root, uint8_t user, bool stamped,
                     const fcb_t* fcb)
{
#if FEAT_BDOS_FAT && FEAT_CPNET_FAT
    directory_stamped = stamped;
#else
    (void)stamped;
#endif
#if FEAT_CPNET_FAT
    directory_label = !directory_stamped && fcb->dr == 0xbf;
#endif
    directory_record.matches = 0;
    directory_record.sectors = 0;
    directory_record.pending = open_cursor(&directory_search, root, user, fcb, directory_stamped);
    return next_slot();
}

/** @brief Continue a search, checking the user on single-user exports.
 * @param user Current CP/M user.
 * @return FR_OK for a result, FR_NO_FILE at exhaustion, or a FatFs error.
 */
FRESULT search_next(uint8_t user)
{
    if (!directory_stamped && directory_search.user != UINT8_MAX &&
        user != directory_search.user)
        return FR_NO_FILE;
    return next_slot();
}

/** @brief Get the guest directory reply after a successful search.
 * @param[out] data Borrowed entry or sector, valid until the next search operation.
 * @param[out] bytes DMA length, zero when CP/M 3 already has this sector.
 * @return Guest slot number within the returned entry or sector.
 */
uint8_t search_result(const dir_t** data, uint8_t* bytes)
{
    uint8_t slot = directory_record.slot;
    if (!directory_stamped && !directory_label) {
        *data = &directory_record.entries[slot];
        *bytes = sizeof(dir_t);
        return 0;
    }
    *data = directory_record.entries;
    *bytes = directory_stamped || !slot ? RECSIZ : 0;
    return slot;
}

/** @brief Map a search result to a BDOS reply, treating a miss as normal.
 * @param mb Request context.
 * @param fcb Optional search FCB.
 * @param fr FatFs result.
 * @return BDOS_ERROR for a miss, otherwise the mapped FatFs result.
 */
static uint16_t status_word(const bdos_mailbox_t* mb, const fcb_t* fcb, FRESULT fr)
{
    if (!launch_standalone() && !ffw_missing(fr) && fr != FR_OK)
        return 0x01ff;
    return fr == FR_NO_FILE ? BDOS_ERROR : error_result(mb, fcb, fr);
}

/** @brief Return the next CP/M directory entry in a 128-byte DMA record.
 * @param drive Resolved drive for Search First, ignored on Search Next.
 * @param mb Request and guest DMA address.
 * @param fcb Search-first FCB, or NULL when continuing an active search.
 * @return CP/M status code.
 */
uint16_t search_request(const drive_t* drive, bdos_mailbox_t* mb, const fcb_t* fcb)
{
    if (mb->dma > UINT16_MAX - (RECSIZ - 1))
        return error_result(mb, fcb, FR_INVALID_PARAMETER);

    FRESULT fr;
    if (fcb) {
        search_drive = drive->number;
        fr = search_begin(drive->root, mb->usernum, launch_standalone(), fcb);
    } else {
        fr = search_next(mb->usernum);
    }
    if (fr != FR_OK)
        return status_word(mb, fcb, fr);

    const dir_t* sector;
    uint8_t slot = search_result(&sector, &mb->count);
#if FEAT_DEBUG_BDOS
    if (bdos_debug) {
        puts_P(PSTR("Directory Entry:"));
        fcb_dir_dump(&sector[slot]);
    }
#endif
    if (mb->count)
        mem_write16(mb->dma, sector, mb->count);
    return slot;
}

#endif
