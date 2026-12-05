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

/*
 * Credit to RunCPM https://github.com/MockbaTheBorg/RunCPM for showing me
 * that emulating BDOS on a FAT filesystem was possible, and for serving as
 * a sanity check to help me understand BDOS behavior when I wasn't sure
 * from reading the BDOS assembly code.  No code has been copied though.
 */

/**
 * @file bdos.c BDOS disk emulation on FatFS
 */

#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ff.h"

#include "io.h"
#include "memory.h"

#include "ffwrap.h"
#include "harvard.h"
#include "strutil.h"

#include "bdos.h"
#include "fcb.h"

#define DEFFCB 0x5c // Default FCB location
#define DEFDMA 0x80 // Default DMA buffer

// BDOS function call metadata flags
enum {
    BDOS_F_FCB = 1 << 0,
    BDOS_F_WRITE = 1 << 1,
    BDOS_F_RAND = 1 << 2
};

#define BDOS_COMMANDS(X)                                          \
    X(P_TERMCPM,    0)                                            \
    X(C_READ,       0)                                            \
    X(C_WRITE,      0)                                            \
    X(A_READ,       0)                                            \
    X(A_WRITE,      0)                                            \
    X(L_WRITE,      0)                                            \
    X(C_RAWIO,      0)                                            \
    X(C_GETIOB,     0)                                            \
    X(C_SETIOB,     0)                                            \
    X(C_WRITESTR,   0)                                            \
    X(C_READSTR,    0)                                            \
    X(C_STAT,       0)                                            \
    X(S_BDOSVER,    0)                                            \
    X(DRV_ALLRESET, 0)                                            \
    X(DRV_SET,      0)                                            \
    X(F_OPEN,       BDOS_F_FCB)                                   \
    X(F_CLOSE,      BDOS_F_FCB)                                   \
    X(F_SFIRST,     BDOS_F_FCB)                                   \
    X(F_SNEXT,      0)                                            \
    X(F_DELETE,     BDOS_F_FCB | BDOS_F_WRITE)                    \
    X(F_READ,       BDOS_F_FCB)                                   \
    X(F_WRITE,      BDOS_F_FCB | BDOS_F_WRITE)                    \
    X(F_MAKE,       BDOS_F_FCB | BDOS_F_WRITE)                    \
    X(F_RENAME,     BDOS_F_FCB | BDOS_F_WRITE)                    \
    X(DRV_LOGINVEC, 0)                                            \
    X(DRV_GET,      0)                                            \
    X(F_DMAOFF,     0)                                            \
    X(DRV_ALLOCVEC, 0)                                            \
    X(DRV_SETRO,    0)                                            \
    X(DRV_ROVEC,    0)                                            \
    X(F_ATTRIB,     BDOS_F_FCB | BDOS_F_WRITE)                    \
    X(DRV_DPB,      0)                                            \
    X(F_USERNUM,    0)                                            \
    X(F_READRAND,   BDOS_F_FCB | BDOS_F_RAND)                     \
    X(F_WRITERAND,  BDOS_F_FCB | BDOS_F_WRITE | BDOS_F_RAND)      \
    X(F_SIZE,       BDOS_F_FCB)                                   \
    X(F_RANDREC,    BDOS_F_FCB)                                   \
    X(DRV_RESET,    0)                                            \
    X(DRV_ACCESS,   0)                                            \
    X(DRV_FREE,     0)                                            \
    X(F_WRITEZF,    BDOS_F_FCB | BDOS_F_WRITE | BDOS_F_RAND)

enum {
#define BDOS_ENUM(op, flags) op,
    BDOS_COMMANDS(BDOS_ENUM)
#undef BDOS_ENUM
};

const char bdos_names[] PROGMEM =
#define BDOS_NAME(op, flags) #op "\0"
    BDOS_COMMANDS(BDOS_NAME)
#undef BDOS_NAME
    ;

static const uint8_t bdos_flags[] PROGMEM = {
#define BDOS_FLAG(op, flags) (flags),
    BDOS_COMMANDS(BDOS_FLAG)
#undef BDOS_FLAG
};
_Static_assert(sizeof bdos_flags == F_WRITEZF + 1, "BDOS flag table");

// BDOS return codes
enum {
    BDOS_SUCCESS = 0,
    BDOS_EOF = 1,
    BDOS_DISK_FULL = 2,
    BDOS_UNWRITTEN_EXTENT = 4,
    BDOS_RECORD_RANGE = 6,
    BDOS_ERROR = 0xff
};

// Byte layout shared with the guest BDOS stub in examples/bdos.asm.
typedef struct __attribute__((packed)) {
    uint16_t fcbaddr;
    uint16_t ret;
    uint8_t curdrv;
    uint16_t dmaaddr;
    uint8_t usernum;
    uint16_t rodsk;
    uint16_t dlog;
} bdos_mailbox_t;

_Static_assert(sizeof(bdos_mailbox_t) == 12 && offsetof(bdos_mailbox_t, dmaaddr) == 5 &&
    offsetof(bdos_mailbox_t, rodsk) == 8, "CP/M mailbox layout");

static dma_mailbox_state_t dma_state;
static bdos_mailbox_t params;
static bool updated_stub;
static bool reset_session;

static fcb_t curfcb; // FCB for the current command
static FILINFO curfno;

static struct {
    FIL file;
    char name[13];
    DWORD directory;
    uint8_t access;
    bool valid;
} cached_file;

uint8_t bdos_debug = 0;

/**
 * Log the current command and parameters
 */
void bdos_log(const char* message)
{
    const char* name = dma_state.command <= F_WRITEZF ? skip_strings(bdos_names, dma_state.command) : PSTR("unknown");
    printf_P(PSTR("\n%S: BDOS %d %S   fcb %04xh   dma %04xh   ret %02x\n"),
        message, dma_state.command, name, params.fcbaddr, params.dmaaddr, params.ret);
    if (dma_state.command != F_SNEXT && dma_state.command != P_TERMCPM)
        fcb_dump(&curfcb);
}

/**
 * Translate FatFS error to BDOS error and log error if appropriate
 */
uint8_t bdos_error(FRESULT fr)
{
    if (fr == FR_OK) {
        return BDOS_SUCCESS;
    } else {
        bdos_log(PSTR("Error"));
        printf_P(PSTR("FatFs error %d: %S\n"), fr, ffw_error(fr));
        return BDOS_ERROR;
    }
}

static struct {
    DIR dir;
    dir_t entry;
    uint8_t mask[11];
    uint8_t extent;
    uint32_t bytesleft;
    uint16_t block;
    bool open;
} search;

static FRESULT close_search(void)
{
    search.bytesleft = 0;
    if (!search.open)
        return FR_OK;
    FRESULT fr = f_closedir(&search.dir);
    if (fr == FR_OK || fr == FR_INVALID_OBJECT)
        search.open = false;
    return fr;
}

static FRESULT next_matching_file(DIR* dir, uint8_t* mask, FILINFO* info, uint8_t* name)
{
    for (;;) {
        FRESULT fr = f_readdir(dir, info);
        if (fr != FR_OK)
            return fr;
        if (info->fname[0] == '\0')
            return FR_NO_FILE;
        if (!(info->fattrib & AM_DIR)) {
            fcb_setname(name, info->fname);
            if (fcb_match(mask, name))
                return FR_OK;
        }
    }
}

static FRESULT lookup_file(void)
{
    DIR dir;
    FRESULT fr = f_opendir(&dir, ".");
    if (fr != FR_OK)
        return fr;
    uint8_t name[11];
    fr = next_matching_file(&dir, curfcb.fn, &curfno, name);
    FRESULT closed = f_closedir(&dir);
    return fr == FR_OK ? closed : fr;
}

static FRESULT stat_file(const char* name)
{
    FRESULT fr = f_stat(name, &curfno);
    return fr == FR_OK && (curfno.fattrib & AM_DIR) ? FR_NO_FILE : fr;
}

static uint8_t extent_records(uint32_t bytes)
{
    uint32_t records = record_count(bytes);
    return records > RECCNT ? RECCNT : records;
}

static uint8_t blocks_for_records(uint8_t records)
{
    return updated_stub ? (records + 15) / 16 : (records + 31) / 32;
}

static uint8_t directory_blocks(void)
{
    return updated_stub ? DIRECTORY_BLOCKS : 8;
}

static void file_attributes(uint8_t* name, BYTE attr)
{
    name[8] &= 0x7f;
    name[9] &= 0x7f;
    if (attr & AM_RDO)
        name[8] |= 0x80;
    if (attr & AM_SYS)
        name[9] |= 0x80;
}

static FRESULT bdos_search(void)
{
    FRESULT fr;
    if (dma_state.command == F_SFIRST) {
        fr = close_search();
        if (fr != FR_OK && fr != FR_INVALID_OBJECT)
            return fr;
        fr = f_opendir(&search.dir, ".");
        if (fr != FR_OK)
            return fr;
        search.open = true;
        memcpy(search.mask, curfcb.fn, sizeof search.mask);
        search.extent = curfcb.ex;
        search.block = directory_blocks();
    }
    if (!search.open)
        return FR_NO_FILE;

    if (search.bytesleft == 0) {
        do {
            fr = next_matching_file(&search.dir, search.mask, &curfno, search.entry.fn);
            if (fr != FR_OK) {
                FRESULT closed = close_search();
                return fr == FR_NO_FILE && closed != FR_OK ? closed : fr;
            }
        } while (search.extent != '?' && search.extent != 0 &&
                 (uint32_t)search.extent * EXTSIZ >= curfno.fsize);

        uint32_t size = curfno.fsize > FILE_LIMIT ? FILE_LIMIT : curfno.fsize;
        search.entry.uu = 0;
        search.entry.s1 = 0;
        search.entry.s2 = 0;
        search.entry.ex = search.extent == '?' ? 0 : search.extent;
        search.bytesleft = size - (uint32_t)search.entry.ex * EXTSIZ;
        file_attributes(search.entry.fn, curfno.fattrib);
    } else {
        if (++search.entry.ex == EXTCNT) {
            search.entry.ex = 0;
            search.entry.s2++;
        }
    }

    search.entry.rc = extent_records(search.bytesleft);
    uint8_t blocks = blocks_for_records(search.entry.rc);
    uint16_t block_limit = updated_stub ? ALLOC_BLOCKS : ALLOC_BLOCKS / 2;
    for (uint8_t i = 0; i < 8; i++)
        search.entry.al[i] = i < blocks && search.block < block_limit ? search.block++ : 0;
    if (search.bytesleft > EXTSIZ && search.extent == '?')
        search.bytesleft -= EXTSIZ;
    else
        search.bytesleft = 0;

    if (bdos_debug) {
        printf_P(PSTR("Directory Entry:\n"));
        dir_dump(&search.entry);
    }

    uint8_t buf[RECSIZ];
    memcpy(buf, &search.entry, sizeof search.entry);
    memset(buf + sizeof search.entry, 0xe5, RECSIZ - sizeof search.entry);
    mem_write(params.dmaaddr, buf, RECSIZ);
    return FR_OK;
}

static uint8_t search_result(FRESULT fr)
{
    return fr == FR_NO_FILE ? BDOS_ERROR : bdos_error(fr);
}

static FRESULT close_cached_file(void)
{
    if (!cached_file.valid)
        return FR_OK;
    FRESULT fr = f_close(&cached_file.file);
    if (fr == FR_OK || fr == FR_INVALID_OBJECT)
        cached_file.valid = false;
    return fr;
}

static bool cache_in_current_directory(void)
{
    const FATFS* fs = cached_file.file.obj.fs;
    return cached_file.valid && fs && cached_file.file.obj.id == fs->id &&
        cached_file.directory == fs->cdir;
}

static bool is_cached_file(const char* name)
{
    return cache_in_current_directory() && strcasecmp(cached_file.name, name) == 0;
}

static FRESULT close_named_file(const char* name)
{
    if (is_cached_file(name))
        return close_cached_file();
    return FR_OK;
}

/**
 * Open the FAT file needed by the FCB if it's not already
 */
static FRESULT fcb_openfil(const fcb_t* fcb, uint8_t mode)
{
    char fatfn[13];
    if (!fcb_fatname(fatfn, fcb->fn))
        return FR_INVALID_NAME;
    uint8_t access = mode & (FA_READ | FA_WRITE);
    if (is_cached_file(fatfn) && mode == access && (cached_file.access & access) == access &&
        f_error(&cached_file.file) == FR_OK)
        return FR_OK;

    FRESULT fr = close_cached_file();
    if (fr != FR_OK && fr != FR_INVALID_OBJECT)
        return fr;
    fr = f_open(&cached_file.file, fatfn, mode);
    if (fr == FR_OK) {
        strcpy(cached_file.name, fatfn);
        cached_file.directory = cached_file.file.obj.fs->cdir;
        cached_file.access = access;
        cached_file.valid = true;
    }
    return fr;
}

static void update_fcb_extent(void)
{
    uint32_t position = fcb_seqoffset(&curfcb);
    uint32_t extent_start = position - position % EXTSIZ;
    uint32_t size = f_size(&cached_file.file);
    curfcb.rc = extent_start < size ? extent_records(size - extent_start) : 0;
    memset(curfcb.al, 0, sizeof curfcb.al);
    uint8_t blocks = blocks_for_records(curfcb.rc);
    for (uint8_t i = 0; i < blocks; i++)
        curfcb.al[2 * i] = directory_blocks() + i;
}

/**
 * Open file named in FCB
 */
static uint8_t bdos_open(void)
{
    uint8_t mode = FA_READ | FA_WRITE;
    if (dma_state.command == F_OPEN) {
        // Search for first existing file to match any wildcards
        FRESULT fr = lookup_file();
        if (fr != FR_OK)
            return search_result(fr);
        if ((curfno.fattrib & AM_RDO) || (params.rodsk & 1))
            mode = FA_READ;
        if (memchr(curfcb.fn, '?', sizeof curfcb.fn))
            fcb_setname(curfcb.fn, curfno.fname);
        curfcb.s2 = 0; // s2 is always zeroed by open call
    } else {
        // Otherwise make a new file
        mode |= FA_CREATE_NEW;
        // New files start at offset 0
        fcb_setseq(&curfcb, 0);
        curfcb.s1 = 0;
    }

    // Open the file
    FRESULT fr = fcb_openfil(&curfcb, mode);
    if (fr != FR_OK)
        return bdos_error(fr);

    // Write back FCB except for random fields
    if (dma_state.command == F_OPEN)
        file_attributes(curfcb.fn, curfno.fattrib);
    update_fcb_extent();
    mem_write(params.fcbaddr, &curfcb, FCB_SEQ_SIZE);
    return BDOS_SUCCESS;
}

/**
 * Close file associated with fcb
 */
static uint8_t bdos_close(void)
{
    char fatfn[13];
    if (!fcb_fatname(fatfn, curfcb.fn))
        return bdos_error(FR_INVALID_NAME);
    FRESULT fr;
    if (is_cached_file(fatfn)) {
        fr = close_cached_file();
    } else {
        fr = stat_file(fatfn);
    }
    if (fr != FR_OK)
        return search_result(fr);
    // Write back FCB except for random fields
    mem_write(params.fcbaddr, &curfcb, FCB_SEQ_SIZE);
    return BDOS_SUCCESS;
}

static FRESULT seek_file(FIL* file, uint32_t offset, bool extend, uint8_t buf[RECSIZ])
{
    FRESULT fr;
    // FAT files have no sparse records. Initialize any gap before extending a file.
    if (extend && offset > f_size(file)) {
        uint32_t eof = f_size(file);
        if (f_tell(file) != eof && (fr = f_lseek(file, eof)) != FR_OK)
            return fr;
        if (f_tell(file) != eof)
            return FR_INT_ERR;
        memset(buf, 0, RECSIZ);
        uint32_t remaining = offset - eof;
        while (remaining > 0) {
            UINT br;
            UINT chunk = remaining < RECSIZ ? remaining : RECSIZ;
            if ((fr = ffw_write_exact(file, buf, chunk, &br)) != FR_OK)
                return fr;
            remaining -= chunk;
        }
    }
    if (offset != f_tell(file)) {
        fr = f_lseek(file, offset);
        if (fr != FR_OK)
            return fr;
        if (f_tell(file) != offset)
            return FR_INT_ERR;
    }
    return FR_OK;
}

/**
 * Read or write the file associated with the FCB
 */
static uint8_t bdos_readwrite(void)
{
    uint32_t offset;
    uint8_t buf[RECSIZ];
    FRESULT fr;
    UINT br;

    bool reading = dma_state.command == F_READ || dma_state.command == F_READRAND;
    bool sequential = dma_state.command == F_READ || dma_state.command == F_WRITE;
    offset = sequential ? fcb_seqoffset(&curfcb) : fcb_randoffset(&curfcb);
    if (offset >= FILE_LIMIT)
        return sequential ? (reading ? BDOS_EOF : BDOS_DISK_FULL) : BDOS_RECORD_RANGE;

    if ((fr = fcb_openfil(&curfcb, reading ? FA_READ : FA_READ | FA_WRITE)) != FR_OK)
        return bdos_error(fr);
    FIL* file = &cached_file.file;
    if (reading && offset >= f_size(file))
        return !sequential && offset / EXTSIZ > (f_size(file) ? (f_size(file) - 1) / EXTSIZ : 0)
            ? BDOS_UNWRITTEN_EXTENT : BDOS_EOF;

    if ((fr = seek_file(file, offset, !reading, buf)) != FR_OK)
        return bdos_error(fr);
    // Do the read or write operation
    if (reading) {
        if ((fr = f_read(file, buf, RECSIZ, &br)) != FR_OK)
            return bdos_error(fr);
        if (br == 0)
            return BDOS_EOF;
        // CP/M text programs recognize the end-of-file padding byte.
        memset(buf + br, 0x1a, RECSIZ - br);
        mem_write(params.dmaaddr, buf, RECSIZ);
    } else {
        mem_read(params.dmaaddr, buf, RECSIZ);
        if ((fr = ffw_write_exact(file, buf, RECSIZ, &br)) != FR_OK)
            return bdos_error(fr);
    }
    // Automatically increment record if in sequential mode
    if (sequential)
        offset += RECSIZ;
    fcb_setseq(&curfcb, offset);
    update_fcb_extent();
    // Write back FCB except for random fields
    mem_write(params.fcbaddr, &curfcb, FCB_SEQ_SIZE);
    // Indicate success
    return BDOS_SUCCESS;
}

/**
 * Update random fields in FCB from sequential fields
 */
static uint8_t bdos_randrec(void)
{
    fcb_setrand(&curfcb, record_count(fcb_seqoffset(&curfcb)));
    mem_write(params.fcbaddr, &curfcb, sizeof(fcb_t));
    return BDOS_SUCCESS;
}

/**
 * Delete file named in FCB
 */
static uint8_t bdos_delete(void)
{
    DIR dir;
    FRESULT fr = f_opendir(&dir, ".");
    if (fr != FR_OK)
        return search_result(fr);
    uint8_t name[11];
    bool matched = false;
    while ((fr = next_matching_file(&dir, curfcb.fn, &curfno, name)) == FR_OK) {
        matched = true;
        fr = close_named_file(curfno.fname);
        if (fr == FR_OK)
            fr = f_unlink(curfno.fname);
        if (fr != FR_OK)
            break;
    }
    FRESULT closed = f_closedir(&dir);
    if (fr == FR_NO_FILE && matched)
        fr = closed;
    return search_result(fr);
}

/**
 * Rename file named in fCB
 */
static uint8_t bdos_rename(void)
{
    char old[13], new[13];
    if (!fcb_fatname(old, curfcb.fn) || !fcb_fatname(new, curfcb.al + 1))
        return bdos_error(FR_INVALID_NAME);
    FRESULT fr = stat_file(old);
    if (fr == FR_OK && (curfno.fattrib & AM_RDO))
        fr = FR_DENIED;
    if (fr == FR_OK)
        fr = close_named_file(old);
    if (fr == FR_OK)
        fr = f_rename(old, new);
    return search_result(fr);
}

static uint8_t bdos_attributes(void)
{
    char name[13];
    if (!fcb_fatname(name, curfcb.fn))
        return bdos_error(FR_INVALID_NAME);
    FRESULT fr = stat_file(name);
    if (fr == FR_OK)
        fr = close_named_file(name);
    if (fr == FR_OK) {
        BYTE attr = 0;
        if (curfcb.fn[8] & 0x80)
            attr |= AM_RDO;
        if (curfcb.fn[9] & 0x80)
            attr |= AM_SYS;
        fr = f_chmod(name, attr, AM_RDO | AM_SYS);
    }
    return search_result(fr);
}

/**
 * Compute file size
 */
static uint8_t bdos_size(void)
{
    char name[13];
    if (!fcb_fatname(name, curfcb.fn))
        return bdos_error(FR_INVALID_NAME);
    if (is_cached_file(name) && f_error(&cached_file.file) == FR_OK) {
        FRESULT fr = f_sync(&cached_file.file);
        if (fr != FR_OK)
            return bdos_error(fr);
    }
    FRESULT fr = lookup_file();
    if (fr != FR_OK)
        return search_result(fr);
    if (curfno.fsize > FILE_LIMIT)
        return BDOS_ERROR;
    fcb_setrand(&curfcb, record_count(curfno.fsize));
    mem_write(params.fcbaddr, &curfcb, sizeof(fcb_t));
    return BDOS_SUCCESS;
}

/**
 * Close any files left open
 */
static uint8_t bdos_terminate(void)
{
    FRESULT fr = close_cached_file();
    FRESULT closed = close_search();
    return bdos_error(fr == FR_OK ? closed : fr);
}

static FRESULT write_allocation_vector(void)
{
    if (!updated_stub || params.fcbaddr > UINT16_MAX - (ALLOC_VECTOR_BYTES - 1))
        return FR_INVALID_PARAMETER;

    FRESULT fr = cache_in_current_directory() ? f_sync(&cached_file.file) : FR_OK;
    DIR dir;
    if (fr == FR_OK)
        fr = f_opendir(&dir, ".");
    uint16_t used = DIRECTORY_BLOCKS;
    if (fr == FR_OK) {
        FILINFO info;
        while ((fr = f_readdir(&dir, &info)) == FR_OK && info.fname[0] != '\0') {
            if (!(info.fattrib & AM_DIR)) {
                uint32_t blocks = info.fsize / ALLOC_BLOCK_SIZE + (info.fsize % ALLOC_BLOCK_SIZE != 0);
                if (blocks > (uint32_t)(ALLOC_BLOCKS - used)) {
                    used = ALLOC_BLOCKS;
                    break;
                }
                used += blocks;
            }
        }
        FRESULT closed = f_closedir(&dir);
        if (fr == FR_OK)
            fr = closed;
    }
    if (fr != FR_OK)
        used = ALLOC_BLOCKS; // Report no free space if the directory cannot be read.

    // Report logical allocation on the FAT-backed drive. Files have no guest-visible
    // physical block locations, so set a contiguous run of occupied bits.
    uint8_t buf[32];
    for (uint16_t offset = 0; offset < ALLOC_VECTOR_BYTES; offset += sizeof buf) {
        for (uint8_t i = 0; i < sizeof buf; i++) {
            uint8_t bits = used > 8 ? 8 : used;
            buf[i] = (uint8_t)(0xff00U >> bits);
            used -= bits;
        }
        mem_write(params.fcbaddr + offset, buf, sizeof buf);
    }
    return fr;
}

static bool supported_drive(void)
{
    // The FAT bridge maps the monitor's current directory to drive A, user 0.
    if (dma_state.command == F_SFIRST && curfcb.dr == '?')
        return true; // The guest requested a directory scan across all users.
    return params.usernum == 0 &&
        (curfcb.dr == 1 || (curfcb.dr == 0 && params.curdrv == 0));
}

/**
 * Emulate a BDOS curdrv function using DMA
 */
void bdos_dma_execute(void)
{
    // Get DMA parameters
    mem_read(dma_state.addr, &params, sizeof(bdos_mailbox_t));
    params.ret = BDOS_ERROR;

    uint8_t flags = dma_state.command <= F_WRITEZF ? pgm_read_byte(&bdos_flags[dma_state.command]) : 0;
    bool has_fcb = flags & BDOS_F_FCB;
    if (has_fcb) {
        bool random_record = flags & BDOS_F_RAND;
        mem_read(params.fcbaddr, &curfcb, random_record ? sizeof(fcb_t) : FCB_SEQ_SIZE);
        if (!random_record)
            curfcb.r0 = curfcb.r1 = curfcb.r2 = 0;
    }
    if (bdos_debug)
        bdos_log(PSTR("Before"));

    if (reset_session) {
        // Close the previous guest's files after the mailbox has been set and
        // the firmware owns the bus; the reset-port read does no filesystem I/O.
        params.ret = bdos_terminate();
        if (params.ret != BDOS_SUCCESS)
            goto reply;
        reset_session = false;
        params.ret = BDOS_ERROR;
    }

    if (dma_state.command == F_SFIRST) {
        // A rejected search cannot leave the previous search available to Search Next.
        if (!supported_drive() || (curfcb.ex != '?' && curfcb.ex >= EXTCNT)) {
            close_search();
            goto reply;
        }
    }
    if (has_fcb && !supported_drive())
        goto reply;
    if ((params.rodsk & 1) && (flags & BDOS_F_WRITE)) {
        params.ret = bdos_error(FR_WRITE_PROTECTED);
        goto reply;
    }

    switch (dma_state.command) {
    case DRV_ALLRESET:
        // The shipped stub sends this during cold boot. Older stubs use 4 KiB blocks.
        updated_stub = true;
        // Fall through.
    case P_TERMCPM:
    case DRV_RESET:
        params.ret = bdos_terminate();
        break;
    case DRV_ALLOCVEC:
        params.ret = bdos_error(write_allocation_vector());
        break;
    case F_OPEN:
    case F_MAKE:
        params.ret = bdos_open();
        break;
    case F_CLOSE:
        params.ret = bdos_close();
        break;
    case F_SFIRST:
    case F_SNEXT:
        params.ret = search_result(bdos_search());
        break;
    case F_READ:
    case F_WRITE:
    case F_READRAND:
    case F_WRITERAND:
    case F_WRITEZF:
        params.ret = bdos_readwrite();
        break;
    case F_DELETE:
        params.ret = bdos_delete();
        break;
    case F_RENAME:
        params.ret = bdos_rename();
        break;
    case F_ATTRIB:
        params.ret = bdos_attributes();
        break;
    case F_SIZE:
        params.ret = bdos_size();
        break;
    case F_RANDREC:
        params.ret = bdos_randrec();
        break;
    default:
        params.ret = bdos_error(FR_INVALID_PARAMETER);
        break;
    }
reply:
    if (bdos_debug)
        bdos_log(PSTR("After"));

    uint16_t ret = params.ret;
    mem_write(dma_state.addr + offsetof(bdos_mailbox_t, ret), &ret, sizeof ret);
}

/**
 * Build the command tail for the CP/M buffer at 0x80.
 */
uint8_t bdos_build_command_tail(int argc, char* argv[], char tail[BDOS_COMMAND_TAIL_SIZE])
{
    size_t used = 1; // Reserve the length byte.
    for (int i = 1; i < argc; i++) {
        size_t len = strlen(argv[i]);
        // Leave room for the leading separator and the terminating NUL.
        if (len + 1 >= BDOS_COMMAND_TAIL_SIZE - used)
            return 0;
        tail[used++] = ' ';
        memcpy(tail + used, argv[i], len);
        used += len;
    }
    tail[0] = used - 1;
    memset(tail + used, 0, BDOS_COMMAND_TAIL_SIZE - used);
    return 1;
}

/**
 * Initialize the default FCB and copy the prepared command tail to guest RAM.
 */
void bdos_init(int argc, char* argv[], const char tail[BDOS_COMMAND_TAIL_SIZE])
{
    fcb_t deffcb;
    // Set up default FCB with filenames on command line
    memset(&deffcb, 0, sizeof(fcb_t));
    if (argc >= 2)
        fcb_setdrivename(&deffcb.dr, deffcb.fn, argv[1]);
    else
        memset(deffcb.fn, ' ', 11);
    if (argc >= 3)
        fcb_setdrivename(deffcb.al, deffcb.al + 1, argv[2]);
    else
        memset(deffcb.al + 1, ' ', 11);
    mem_write(DEFFCB, &deffcb, sizeof(fcb_t));
    mem_write(DEFDMA, tail, BDOS_COMMAND_TAIL_SIZE);
}

/**
 * Reset the DMA parameter address
 */
uint8_t bdos_dma_reset(void)
{
    dma_mailbox_reset(&dma_state);
    updated_stub = false;
    reset_session = true;
    return 0xa5;
}

/**
 * Queue a DMA command for execution
 */
void bdos_dma_command(uint8_t data)
{
    dma_mailbox_command(&dma_state, data, bdos_dma_execute);
}
