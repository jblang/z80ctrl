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

/** @file
 * @ingroup utilities
 * @brief Store and validate the monitor's ordered list of FAT directories.
 */
#include "searchpath.h"
#include <stddef.h>

#if FEAT_SEARCH_PATH
#include <ctype.h>
#include <string.h>
#include "harvard.h"

/** @brief Maximum number of directories in the monitor search path. */
#define SEARCHPATH_COUNT 4
/** @brief Absolute FAT directories in utility search order. */
static char utility_dirs[SEARCHPATH_COUNT][SEARCHPATH_DIR_SIZE];
/** @brief Number of directories configured by the monitor's path command. */
static uint8_t utility_count;

const char* searchpath_get(uint8_t index)
{
    return index < utility_count ? utility_dirs[index] : NULL;
}

/** @brief Canonicalize an absolute FAT 8.3 directory path in place.
 * @param[in,out] path NUL-terminated path in the mutable command line.
 * @return True if normalized within SEARCHPATH_DIR_SIZE bytes. Discard the path on failure.
 */
static bool normalize_directory(char* path)
{
    if (*path != '/' && *path != '\\')
        return false;
    *path = '/';
    char* next = path + 1;
    size_t used = 1;
    char* part;
    while ((part = strsep_P(&next, PSTR("/\\"))) != NULL) {
        if (!*part || !strcmp_P(part, PSTR(".")))
            continue;
        if (!strcmp_P(part, PSTR(".."))) {
            while (used > 1) {
                --used;
                if (path[used] == '/')
                    break;
            }
            continue;
        }
        /* Write behind the input cursor so repeated separators and dot
         * components can be collapsed without a second path buffer. */
        if (used > 1)
            path[used++] = '/';
        uint8_t left = 8;
        bool extension = false;
        for (; *part; ++part) {
            unsigned char c = *part;
            if (used >= SEARCHPATH_DIR_SIZE - 1)
                return false;
            if (c == '.') {
                if (extension || left == 8 || !part[1])
                    return false;
                extension = true;
                left = 3;
            } else {
                if (!left || c <= ' ' || c >= 0x7f || strchr_P(PSTR(":*?\"<>|+,;=[]"), c))
                    return false;
                --left;
            }
            path[used++] = toupper(c);
        }
    }
    path[used] = 0;
    return true;
}

bool searchpath_set(char* path)
{
    /* Validate the whole replacement before changing the active path. */
    char* dirs[SEARCHPATH_COUNT];
    uint8_t count = 0;
    char* next = path;
    char* dir;
    while ((dir = strsep_P(&next, PSTR(";"))) != NULL) {
        if (!*dir)
            continue;
        if ((dir[0] == 'Z' || dir[0] == 'z' || dir[0] == '0') && dir[1] == ':')
            dir += 2;
        if (count == SEARCHPATH_COUNT || !normalize_directory(dir))
            return false;
        dirs[count++] = dir;
    }
    for (uint8_t i = 0; i < count; ++i)
        strcpy(utility_dirs[i], dirs[i]);
    utility_count = count;
    return true;
}
#else
const char* searchpath_get(uint8_t index)
{
    (void)index;
    return NULL;
}
#endif
