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
 * @brief CP/M pathname resolution and FAT directory lookup.
 */

#include <stdio.h>
#include <string.h>

#include "internal.h"
#include "ffwrap.h"
#include "harvard.h"

#if FEAT_CPM_FAT
/** @brief Resolve the default drive directory.
 * @param root Root selector or NULL.
 * @return The requested path, or a dot for the current FAT directory.
 */
const char* path_root(const char* root)
{
    return root == NULL || root[0] == '\0' ? "." : root;
}

/** @brief Measure a normalized directory path.
 * @param root Nonempty FAT path.
 * @return Length excluding the NUL and redundant trailing slashes.
 */
size_t path_root_length(const char* root)
{
    size_t len = strlen(root);
    while (len > 1 && root[len - 1] == '/')
        len--;
    return len;
}

/** @brief Append a short filename to a drive directory.
 * @param out Destination path buffer.
 * @param capacity Buffer capacity including the NUL.
 * @param dir FAT directory path.
 * @param name NUL-terminated FAT short filename.
 * @return True when the complete path fits.
 */
bool path_join(char* out, size_t capacity, const char* dir, const char* name)
{
    size_t len = path_root_length(dir);
    if (len == 1 && dir[0] == '.')
        len = 0;
    bool slash = len > 0 && dir[len - 1] != '/';
    return ffw_join_path(out, capacity, dir, len, slash, name);
}

/** @brief Check whether a path belongs directly to a drive directory.
 * @param path Cached or proposed FAT file path.
 * @param root Drive root selector, or NULL to match any file.
 * @return True if the file is directly within the selected directory.
 */
bool path_in_drive(const char* path, const char* root)
{
    if (root == NULL)
        return true;
    root = path_root(root);
    size_t len = path_root_length(root);
    if (len == 1 && root[0] == '.') {
        if (path[0] == '/')
            return false;
    } else {
        if (strncasecmp(path, root, len) != 0)
            return false;
        if (root[len - 1] != '/' && path[len++] != '/')
            return false;
        path += len;
    }

    return strchr(path, '/') == NULL;
}

/** @brief Check the limits shared by BDOS file operations.
 * @param root Normalized FAT directory path.
 * @param user Requested CP/M user number.
 * @return True when the directory path and user number fit.
 */
bool path_valid_root_user(const char* root, uint8_t user)
{
    return user <= BDOS_MAX_USER && path_root_length(root) < BDOS_ROOT_MAX;
}

/** @brief Convert a concrete FCB filename into a qualified path.
 * @param root Normalized drive root.
 * @param name Eleven-byte CP/M filename.
 * @param path Destination FAT path.
 * @return FR_OK or FR_INVALID_NAME.
 */
FRESULT path_exact(const char* root, const uint8_t* name,
                   char path[BDOS_PATH_MAX])
{
    char short_name[13];
    if (!fcb_fatname(short_name, name))
        return FR_INVALID_NAME;
    return path_join(path, BDOS_PATH_MAX, root, short_name) ? FR_OK : FR_INVALID_NAME;
}

/** @brief Validate a drive and resolve a concrete FCB filename.
 * @param root Drive root selector.
 * @param user Requested CP/M user number.
 * @param name Eleven-byte CP/M filename.
 * @param out Destination FAT path.
 * @return FR_OK, FR_INVALID_PARAMETER for an invalid root or user, or FR_INVALID_NAME.
 */
FRESULT path_resolve(const char* root, uint8_t user, const uint8_t* name,
                     char out[BDOS_PATH_MAX])
{
    root = path_root(root);
    return path_valid_root_user(root, user) ? path_exact(root, name, out) : FR_INVALID_PARAMETER;
}

/** @brief Detect a CP/M wildcard in an FCB name.
 * @param name Eleven-byte FCB filename and attributes.
 * @return True if any byte encodes a question mark after masking its attribute bit.
 */
bool path_wildcard(const uint8_t* name)
{
    for (uint8_t i = 0; i < 11; i++)
        if ((name[i] & 0x7f) == '?')
            return true;
    return false;
}

/* Round-trip the short name before matching so OEM bytes and other names
 * outside the CP/M namespace cannot alias a guest filename. */
/** @brief Convert a regular FAT file whose short name fits the CP/M namespace.
 * @param info FAT directory entry.
 * @param name Destination for the eleven-byte name.
 * @return True if the entry is an exposed file.
 */
static bool decode_short_name(const FILINFO* info, uint8_t name[11])
{
    if (info->fattrib & AM_DIR)
        return false;
    char short_name[13];
    return fcb_short_name(info->fname, name, short_name);
}

/** @brief Print the oversized CP/M file diagnostic.
 * @param name Path or filename to include in the message.
 */
void path_too_long_error(const char* name)
{
    printf_P(PSTR("CP/M file exceeds the maximum length: %s\n"), name);
}

/** @brief Report and reject files beyond the supported extent range.
 * @param info FAT file metadata.
 * @return True if the size can be represented in CP/M.
 */
bool path_representable(const FILINFO* info)
{
    if (info->fsize <= FILE_LIMIT)
        return true;
    path_too_long_error(info->fname);
    return false;
}

/** @brief Read directory entries until a regular CP/M short name is found.
 * @param dir Open FAT directory.
 * @param info Metadata of the matching entry.
 * @param name Eleven-byte name of the matching entry.
 * @return FR_OK for a match, FR_NO_FILE at exhaustion, or a FatFs error.
 */
FRESULT path_next_exposed(DIR* dir, FILINFO* info, uint8_t name[11])
{
    for (;;) {
        FRESULT fr = f_readdir(dir, info);
        if (fr != FR_OK)
            return fr;
        if (info->fname[0] == '\0')
            return FR_NO_FILE;
        if (decode_short_name(info, name))
            return FR_OK;
    }
}

/** @brief Find the next representable file that matches the CP/M pattern.
 * @param dir Open FAT directory.
 * @param mask Eleven-byte CP/M search pattern.
 * @param info Metadata of the matching entry.
 * @param name Eleven-byte name of the matching entry.
 * @return FR_OK for a match, FR_NO_FILE at exhaustion, or a FatFs error.
 */
FRESULT path_next_match(DIR* dir, const uint8_t* mask, FILINFO* info,
                        uint8_t name[11])
{
    FRESULT fr;
    while ((fr = path_next_exposed(dir, info, name)) == FR_OK)
        if (fcb_match(mask, name) && path_representable(info))
            break;
    return fr;
}

/** @brief Read regular-file metadata for a qualified path within the CP/M size limit.
 * @param path FAT path to examine.
 * @param info Resulting metadata.
 * @return FR_OK, FR_NO_FILE for a directory, FR_INVALID_PARAMETER for excess size, or a FatFs error.
 */
FRESULT path_stat_file(const char* path, FILINFO* info)
{
    FRESULT fr = f_stat(path, info);
    if (fr == FR_OK && (info->fattrib & AM_DIR))
        return FR_NO_FILE;
    if (fr == FR_OK && !path_representable(info))
        return FR_INVALID_PARAMETER;
    return fr;
}

/** @brief Resolve the first representable file that matches a wildcard.
 * @param root Normalized FAT directory.
 * @param mask Eleven-byte CP/M filename pattern.
 * @param info Matching file metadata.
 * @param path Qualified path of the match.
 * @return FR_OK for a match, FR_NO_FILE at exhaustion, or a path or FatFs error.
 */
FRESULT path_lookup_pattern(const char* root, const uint8_t* mask, FILINFO* info,
                            char path[BDOS_PATH_MAX])
{
    DIR dir;
    FRESULT fr = f_opendir(&dir, root);
    if (fr != FR_OK)
        return fr;
    uint8_t name[11];
    fr = path_next_match(&dir, mask, info, name);
    FRESULT closed = f_closedir(&dir);
    if (fr == FR_OK && !path_join(path, BDOS_PATH_MAX, root, info->fname))
        return FR_INVALID_NAME;
    return fr == FR_OK ? closed : fr;
}

/** @brief Find an exact name or the first wildcard match in the drive directory.
 * @param root FAT drive root. NULL, empty, or a dot selects the current directory.
 * @param user Requested user number from zero through BDOS_MAX_USER.
 * @param name Eleven-byte FCB filename or wildcard pattern.
 * @param[out] out Qualified FAT path of the match.
 * @param[out] info FAT directory metadata of the match.
 * @return FR_OK for a match, FR_NO_FILE if no entry matches, or a validation or FatFs error.
 */
FRESULT path_find(const char* root, uint8_t user, const uint8_t* name,
                  char out[BDOS_PATH_MAX], FILINFO* info)
{
    root = path_root(root);
    if (!path_valid_root_user(root, user))
        return FR_INVALID_PARAMETER;
    if (path_wildcard(name))
        return path_lookup_pattern(root, name, info, out);
    FRESULT fr = path_exact(root, name, out);
    return fr == FR_OK ? path_stat_file(out, info) : fr;
}

#endif
