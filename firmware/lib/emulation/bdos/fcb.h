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
 * @file
 * @ingroup guest
 * @brief CP/M FCB and directory entry structures and helpers.
 */

#ifndef EMULATION_FCB_H
/** @brief Include guard for CP/M file control blocks and directory entries. */
#define EMULATION_FCB_H

#include "emulation_config.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// CP/M constants
/** @brief Bytes in one CP/M logical record. */
#define RECSIZ 128L
/** @brief Maximum logical records per extent. */
#define RECCNT 128L
/** @brief Bytes in a complete extent. */
#define EXTSIZ (RECSIZ * RECCNT)
/** @brief Extents per module. */
#define EXTCNT 32L
/** @brief Bytes in one complete file module. */
#define MODSIZ (EXTSIZ * EXTCNT)
/** @brief Maximum modules supported per file. */
#define MODCNT 16L
/** @brief Maximum file length in bytes supported by the CP/M bridge. */
#define FILE_LIMIT (MODSIZ * MODCNT)
/** @brief Length of the sequential FCB prefix, excluding the random record fields. */
#define FCB_SEQ_SIZE offsetof(fcb_t, r0)

/* Fixed 8 MiB / 8 KiB block geometry (matching zsdos.asm and CP/NET DPB) */
/** @brief Shift from block indices to byte offsets in the 8 KiB geometry. */
#define BDOS_BLOCK_SHIFT     13u
/** @brief Bytes in a virtual CP/M allocation block. */
#define BDOS_BLOCK_SIZE      (1u << BDOS_BLOCK_SHIFT)
/** @brief Total virtual allocation blocks, including the directory. */
#define BDOS_TOTAL_BLOCKS    1024u
/** @brief Blocks reserved for the virtual directory. */
#define BDOS_DIR_BLOCKS      4u
/** @brief Logical extents represented by each physical directory entry. */
#define BDOS_EXTENTS_PER_ENTRY 4u
/** @brief Number of available physical directory entries. */
#define BDOS_DIR_ENTRIES 1024u
/** @brief Size in bytes of the synthesized allocation vector. */
#define BDOS_ALV_BYTES       (BDOS_TOTAL_BLOCKS / 8u)

/** @brief Byte span covered by a physical directory entry. */
#define BDOS_PHYSICAL_EXTENT (BDOS_EXTENTS_PER_ENTRY * EXTSIZ)
_Static_assert(FILE_LIMIT / BDOS_PHYSICAL_EXTENT <= UINT8_MAX, "physical extent index must fit");

/** @brief S1 bit indicating that the FCB retains its resolved user or path index. */
#define FCB_USER_VALID 0x80
/** @brief S1 bit selecting a monitor path index in place of the user number. */
#define FCB_MONITOR_PATH 0x40
/** @brief High bit of F7 marking a file found on the ZSDOS search path. */
#define FCB_PATH_FLAG 0x80

/** @brief CP/M file control block shared by standalone and exported drives.
 * @see @ref mailbox_field_labels
 */
typedef struct {
    uint8_t dr; /**< Input/output (+0). Drive selector. Zero selects the current drive in standalone BDOS. */
    uint8_t fn[11]; /**< Input/output (+1-11). Space-padded eight-character name and three-character extension. */
    uint8_t ex; /**< Input/output (+12). Extent in the current module. */
    uint8_t s1; /**< Input/output (+13). Auxiliary extent byte. */
    uint8_t s2; /**< Input/output (+14). Module number. */
    uint8_t rc; /**< Input/output (+15). Records in the current extent. */
    uint8_t al[16]; /**< Input/output (+16-31). Allocation words or opcode-specific data, such as a rename target. */
    uint8_t cr; /**< Input/output (+32). Current sequential record within the extent. */
    uint8_t r0, /**< Input/output (+33). Low byte of the random record number. */
        r1,     /**< Input/output (+34). Middle byte of the random record number. */
        r2;     /**< Input/output (+35). High byte of the random record number. */
} fcb_t;

/** @brief Directory entry synthesized for a CP/M search result.
 * @see @ref mailbox_field_labels
 */
typedef struct {
    uint8_t uu; /**< Output (+0). CP/M user number. */
    uint8_t fn[11]; /**< Output (+1-11). Space-padded name and extension with attribute bits. */
    uint8_t ex; /**< Output (+12). Extent number. */
    uint8_t s1; /**< Output (+13). Auxiliary extent byte. */
    uint8_t s2; /**< Output (+14). Module number. */
    uint8_t rc; /**< Output (+15). Records in the extent. */
    uint16_t al[8]; /**< Output (+16-31). Eight little-endian synthetic allocation words. */
} dir_t;

_Static_assert(sizeof(fcb_t) == 36 && sizeof(dir_t) == 32, "CP/M FCB and directory layouts");

/** @brief Check for a directory search covering all users and filenames.
 * @param fcb Search selector.
 * @return True for either form of the question mark drive code.
 */
static inline bool fcb_all_users(const fcb_t* fcb)
{
    return (fcb->dr & 0x7f) == '?';
}

/** @brief Check the attribute flags supplied to Set File Attributes.
 * @param fcb Name and flag bits supplied by the guest.
 * @return False if any unsupported function bit is set.
 */
static inline bool fcb_valid_attributes(const fcb_t* fcb)
{
    const uint8_t* fn = fcb->fn;
    return !((fn[0] | fn[1] | fn[2] | fn[3] | fn[7]) & 0x80);
}

/** @brief Convert an exact CP/M name to a FAT 8.3 name.
 * @param[out] fatname Buffer of at least 13 bytes, including the NUL.
 * @param fcbname Eleven-byte CP/M name and extension with attribute bits.
 * @return True on conversion, or false for an invalid name. The buffer may have been
 * partly written.
 */
bool fcb_fatname(char* fatname, const uint8_t* fcbname);
/** @brief Convert a representable FAT short name to FCB bytes and canonical 8.3 spelling.
 * @param fatname NUL-terminated short name.
 * @param[out] name Eleven space-padded FCB name and extension bytes.
 * @param[out] canonical Uppercase short name, including the final NUL.
 * @return True if the input round-trips ignoring case. Discard both outputs on failure.
 */
bool fcb_short_name(const char* fatname, uint8_t name[11], char canonical[13]);
/** @brief Convert a name to the eleven-byte CP/M field.
 * @param[out] fcbname Space-padded uppercase output, with star wildcards expanded to
 * question marks.
 * @param fatname NUL-terminated short name or pattern.
 */
void fcb_setname(uint8_t* fcbname, const char* fatname);
/** @brief Populate a default FCB filename from a monitor argument.
 * @param[in,out] drive Optional parsed A: through P: drive encoded as 1–16. Left unchanged
 * without a prefix.
 * @param[out] filename Eleven-byte CP/M filename.
 * @param arg NUL-terminated name with an optional drive prefix.
 */
void fcb_setdrivename(uint8_t* drive, uint8_t* filename, char* arg);
/** @brief Test a CP/M name against a case-insensitive wildcard pattern.
 * @param mask Eleven-byte search pattern. A question mark matches one byte.
 * @param fcbname Eleven-byte candidate name. High attribute bits are ignored.
 * @return One for a match, otherwise zero.
 */
uint8_t fcb_match(const uint8_t* mask, const uint8_t* fcbname);
/** @brief Encode FAT read-only, system and archive attributes in an FCB extension.
 * @param name Eleven-byte FCB filename and attributes.
 * @param attr FAT attribute bits.
 */
void fcb_set_attributes(uint8_t* name, uint8_t attr);
/** @brief Convert CP/M extension attribute bits to FAT attributes.
 * @param name Eleven-byte FCB filename and attributes.
 * @return FAT read-only, system and archive bits.
 */
uint8_t fcb_attributes(const uint8_t* name);

#if FEAT_DEBUG_BDOS
/** @brief Print an FCB for diagnostics.
 * @param f FCB to print.
 */
void fcb_dump(const fcb_t* f);
/** @brief Print a synthesized entry for diagnostics.
 * @param d Directory entry to print.
 */
void fcb_dir_dump(const dir_t* d);
#endif

/** @brief Get the byte offset for the 24-bit random record.
 * @param f FCB containing the record number.
 * @return Byte offset from the start of the file.
 */
static inline uint32_t fcb_randoffset(const fcb_t* f)
{
    return (((uint32_t)f->r2 << 16) | ((uint32_t)f->r1 << 8) | f->r0) * RECSIZ;
}

/** @brief Get the sequential record number from the module, extent and current record.
 * @param f FCB with module, extent and current record fields.
 * @return Zero-based sequential record number.
 */
static inline uint32_t fcb_seqrecord(const fcb_t* f)
{
    return ((uint32_t)(f->s2 & 0x3f) * EXTCNT + (f->ex & 0x1f)) * RECCNT + f->cr;
}

/** @brief Get the byte offset for the current sequential record.
 * @param f FCB containing module, extent, and record fields.
 * @return Byte offset from the start of the file.
 */
static inline uint32_t fcb_seqoffset(const fcb_t* f)
{
    return fcb_seqrecord(f) * RECSIZ;
}

/** @brief Set the module, extent, and current sequential record.
 * @param[in,out] f FCB to update.
 * @param offset Byte offset, rounded down to a record boundary.
 */
static inline void fcb_setseq(fcb_t* f, uint32_t offset)
{
    f->cr = (offset / RECSIZ) % RECCNT;
    f->ex = (offset / EXTSIZ) % EXTCNT;
    f->s2 = offset / MODSIZ;
}

/** @brief Set the three random record bytes.
 * @param[in,out] f FCB to update.
 * @param record Zero-based record number. Its low 24 bits are stored.
 */
static inline void fcb_setrand(fcb_t* f, uint32_t record)
{
    f->r0 = record & 0xff;
    f->r1 = (record >> 8) & 0xff;
    f->r2 = (record >> 16) & 0xff;
}

/** @brief Round a byte length up to complete CP/M records.
 * @param bytes File length in bytes.
 * @return Number of 128-byte records, including a final partial record.
 */
static inline uint32_t fcb_record_count(uint32_t bytes)
{
    return bytes / RECSIZ + (bytes % RECSIZ != 0);
}

void fcb_dir_extent(dir_t* entry, uint8_t physical, uint32_t size);
void fcb_update_extent(fcb_t* fcb, uint32_t position, uint32_t size);

#endif
