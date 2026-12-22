/**
 * @file
 * @ingroup guest
 * @brief SIMH guest command tails, file searches and tape attachment.
 */

#include "internal.h"

#if FEAT_SIMH_PSEUDO
#include <stddef.h>
#include "ff.h"
#include "io.h"
#include "memory.h"

static uint16_t tail = 0x80; /**< Guest address of the command-tail length byte. */
static DIR search; /**< Directory cursor for the current FIND request. */
static FILINFO match; /**< Current match, with an empty name at end of search. */
/** @brief Path and wildcard retained by FatFs across FIND replies.
 * Tape attachment uses a separate buffer to preserve the active search. */
static char pattern[128];
static uint8_t prefix_length; /**< Offset of the final component, or zero when idle. */
static uint8_t name_position; /**< Next byte of the path and name, starting at offset one. */

void files_set_tail(uint16_t address)
{
    tail = address;
}

/** @brief Read and validate a pathname from the guest command tail.
 * @param[out] path 128-byte buffer. The normalized name starts at offset
 * one, leaving a leading slash at offset zero for relative paths.
 * @return Pointer to the last component, or NULL for an invalid path or tail.
 */
static char* read_tail_path(char* path)
{
    uint8_t length;
    if (mem_type == MEM_NONE)
        return NULL;
    mem_read16(tail, &length, 1);
    length &= 0x7f;
    if (length < 2 || tail > UINT16_MAX - length)
        return NULL;
    mem_read16(tail + 2, path + 1, length - 1);
    path[length] = '\0';
    path[0] = '/';
    char* component = path + 1;
    char* end = path + length;
    for (char* p = component; ; p++) {
        uint8_t c = *p;
        if (c == '\\')
            *p = c = '/';
        if (c == '/' || p == end) {
            // Reject parent components before FatFs sees the path.
            if (p - component == 2 && component[0] == '.' && component[1] == '.')
                return NULL;
            if (p == end)
                return p == component ? NULL : component;
            component = p + 1;
        } else if (c <= ' ' || c == ':') {
            return NULL;
        }
    }
}

/** @brief Select the rooted FAT path while preserving the prefix for FIND replies.
 * @param path Buffer filled by read_tail_path().
 * @return Pointer to the original leading slash or the one added at offset zero.
 */
static inline char* absolute_path(char* path)
{
    return path + (path[1] == '/');
}

/** @brief Close any active FIND cursor and discard its path prefix. */
static void end_search(void)
{
    if (prefix_length)
        f_closedir(&search);
    prefix_length = 0;
}

void files_reset(void)
{
    end_search();
    tail = 0x80;
}

/** @brief Open a FIND cursor using the directory and pattern in the guest tail.
 * Keep the pattern alive for FatFs and restore the slash for guest replies.
 */
static void start_search(void)
{
    char* name = read_tail_path(pattern);
    if (!name)
        return;
    prefix_length = name - pattern;
    char* root = absolute_path(pattern);
    char* slash = name - 1;
    *slash = '\0';
    if (f_findfirst(&search, &match, slash == root ? "/" : root, name) != FR_OK)
        end_search();
    *slash = '/';
    name_position = 1;
}

void files_find(void)
{
    if (!prefix_length)
        iorq_schedule_dma(start_search);
}

bool files_read(uint8_t* data)
{
    if (!prefix_length || !match.fname[0]) {
        end_search();
        *data = 0;
        return false;
    }
    if (name_position < prefix_length) {
        *data = pattern[name_position++];
        return true;
    }
    *data = match.fname[name_position++ - prefix_length];
    if (!*data) {
        name_position = 1;
        if (f_findnext(&search, &match) != FR_OK)
            match.fname[0] = '\0';
    }
    return true;
}

bool files_attach(uint8_t dir)
{
    char path[128];
    return read_tail_path(path) && tape_attach(dir, absolute_path(path));
}
#endif
