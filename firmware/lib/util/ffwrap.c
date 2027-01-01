/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2023 J.B. Langston
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation argvs (the "Software"),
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
 * @ingroup utilities
 * @brief Wrapper functions for FatFS.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ff.h"

#include "memory.h"
#include "tms9918.h"

#include "compiler.h"
#include "harvard.h"

#include "ffwrap.h"
#include "fat/fat.h"
#include "strutil.h"

/** @brief Copy a file in sector-sized chunks and close any opened handles.
 * @param src Source file path.
 * @param dst New destination path.
 * @return First open, read, write, or close failure, or FR_OK. A newly created incomplete
 * destination can remain.
 */
FRESULT f_copy(
    const TCHAR* src, /* Pointer to the source file */
    const TCHAR* dst /* Pointer to the dest file */
)
{
    FIL fsrc, fdst;         /* Open source and destination handles. */
    BYTE buffer[FF_MAX_SS]; /* Scratch space for one chunk of file data. */
    FRESULT fr;             /* First failure from copying or closing. */
    UINT br, bw;            /* Bytes read from the source and written to the destination. */

    fr = f_open(&fsrc, src, FA_READ);
    if (fr)
        return fr;

    fr = f_open(&fdst, dst, FA_WRITE | FA_CREATE_NEW);
    if (fr == FR_OK) {
        for (;;) {
            fr = f_read(&fsrc, buffer, sizeof buffer, &br);
            if (fr != FR_OK || br == 0)
                break;
            fr = ffw_write_exact(&fdst, buffer, br, &bw);
            if (fr != FR_OK)
                break;
        }

        /* Destination close status, used when the copy succeeded. */
        FRESULT close_result = f_close(&fdst);
        if (fr == FR_OK)
            fr = close_result;
    }

    /* Close status, used when no earlier operation failed. */
    FRESULT close_result = f_close(&fsrc);
    return fr == FR_OK ? close_result : fr;
}

static inline bool is_sep(char c)
{
    return c == '/' || c == '\\';
}

FRESULT resolve_absolute(const char* path, char* out, UINT capacity)
{
    if (capacity < 2)
        return FR_INVALID_NAME;
    if (!path)
        path = "";

    char* end = out + 1;
    if (is_sep(*path)) {
        out[0] = '/';
    } else {
        FRESULT fr = f_getcwd(out, capacity);
        if (fr != FR_OK)
            return fr;
        if (out[0] != '/')
            return FR_INVALID_NAME;
        end = out + strlen(out);
        while (end > out + 1 && end[-1] == '/')
            end--;
    }

    char* limit = out + capacity - 1; /* Reserve room for NUL. */
    while (*path) {
        if (is_sep(*path)) {
            path++;
        } else if (path[0] == '.' && (is_sep(path[1]) || !path[1])) {
            path++;
        } else if (path[0] == '.' && path[1] == '.' && (is_sep(path[2]) || !path[2])) {
            while (end > out + 1 && end[-1] != '/')
                end--;
            if (end > out + 1)
                end--;
            path += 2;
        } else {
            if (end > out + 1)
                *end++ = '/';
            do {
                if (end >= limit)
                    return FR_INVALID_NAME;
                *end++ = *path++;
            } while (*path && !is_sep(*path));
        }
    }
    *end = '\0';
    return FR_OK;
}

void ffw_print_path(const char* path)
{
    for (; *path; path++)
        putchar(*path == '/' ? '\\' : *path);
}

FRESULT ffw_getfree(uint32_t* total_kib, uint32_t* free_kib)
{
    FATFS* fs;
    DWORD free_clust;
    FRESULT fr = f_getfree("", &free_clust, &fs);
    if (fr != FR_OK)
        return fr;
    DWORD total_clust = fs->n_fatent - 2;
    if (total_kib)
        *total_kib = fs->csize >= 2 ? total_clust * (fs->csize / 2) : total_clust / 2;
    if (free_kib)
        *free_kib = fs->csize >= 2 ? free_clust * (fs->csize / 2) : free_clust / 2;
    return FR_OK;
}

/* Split in place, keeping the root of an absolute path as the parent. */
const char* ffw_splitpath(char* path, const char** parent)
{
    /* Last forward slash, later updated to the last separator of either kind. */
    char* sep = strrchr(path, '/');
    /* Last backslash, if present. */
    char* backslash = strrchr(path, '\\');
    if (backslash && (!sep || backslash > sep))
        sep = backslash;
    *parent = NULL;
    if (!sep)
        return path;

    *sep = '\0';
    if (sep == path)
        *parent = "/";
    else if (strcmp(path, "0:") == 0)
        *parent = "0:/";
    else
        *parent = path;
    return sep + 1;
}

/** @brief Write an AVR stdio byte to its backing FatFs file.
 * @param c Byte to write.
 * @param stream Stream with a live FIL stored as user data.
 * @return Zero on a complete write, or _FDEV_ERR.
 */
int fatfs_putchar(char c, FILE* stream)
{
    /* FatFs handle borrowed from the stream. */
    FIL* fil = fdev_get_udata(stream);
    /* Bytes actually written. */
    UINT bw;
    return ffw_write_exact(fil, &c, 1, &bw) == FR_OK ? 0 : _FDEV_ERR;
}

/** @brief Read an AVR stdio byte from its backing FatFs file.
 * @param stream Stream with a live FIL stored as user data.
 * @return Unsigned byte as int, _FDEV_EOF at EOF, or _FDEV_ERR on failure.
 */
int fatfs_getchar(FILE* stream)
{
    /* FatFs handle borrowed from the stream. */
    FIL* fil = fdev_get_udata(stream);
    /* Byte read from the file. */
    uint8_t c;
    /* Bytes actually read. */
    UINT br;

    if (f_read(fil, &c, 1, &br) != FR_OK)
        return _FDEV_ERR;
    return br == 0 ? _FDEV_EOF : c;
}

/** @brief Print a diagnostic for a failed FatFs operation.
 * @param fr Result to test.
 * @param fmt Program-memory format expecting the supplied path arguments followed by the
 * status text.
 * @param arg1 First path argument, or NULL.
 * @param arg2 Second path argument, or NULL.
 * @return Original FatFs result.
 */
static FRESULT ffw_check(FRESULT fr, PGM_P fmt, const char* arg1, const char* arg2)
{
    if (fr != FR_OK) {
        if (arg1 == NULL)
            printf_P(fmt, ffw_error(fr));
        else if (arg2 == NULL)
            printf_P(fmt, arg1, ffw_error(fr));
        else
            printf_P(fmt, arg1, arg2, ffw_error(fr));
    }
    return fr;
}

bool ffw_same_file(const FIL* a, const FIL* b)
{
    return a->obj.fs != NULL && a->obj.fs == b->obj.fs && a->obj.id == b->obj.id &&
        ((a->dir_ptr && a->dir_ptr == b->dir_ptr && a->dir_sect == b->dir_sect) ||
         (a->obj.sclust && a->obj.sclust == b->obj.sclust));
}

FRESULT ffw_open(FIL* fil, FILE* file, const TCHAR* filename, BYTE mode)
{
    /* Result of opening the FatFs file before creating its stdio wrapper. */
    FRESULT fr = mode & FA_CREATE_ALWAYS ? fat_guard_mutation(filename, true) : FR_OK;
    if (fr == FR_OK)
        fr = f_open(fil, filename, mode);
    ffw_check(fr, PSTR("error opening '%s': %S\n"), filename, NULL);
    if (fr == FR_OK && file != NULL) {
        fdev_setup_stream(file, fatfs_putchar, fatfs_getchar, _FDEV_SETUP_RW);
        fdev_set_udata(file, fil);
    }
    return fr;
}

FRESULT ffw_close(FIL* fil)
{
    return ffw_check(f_close(fil), PSTR("error closing file: %S\n"), NULL, NULL);
}

FRESULT ffw_read(FIL* fil, void* buff, UINT btr, UINT* br)
{
    return ffw_check(f_read(fil, buff, btr, br), PSTR("error reading file: %S\n"), NULL, NULL);
}

FRESULT ffw_write_exact(FIL* fil, const void* buff, UINT btw, UINT* bw)
{
    /* Raw write result before checking for a short count. */
    FRESULT fr = f_write(fil, buff, btw, bw);
    return fr == FR_OK && *bw != btw ? FR_DENIED : fr;
}

FRESULT ffw_write(FIL* fil, const void* buff, UINT btw, UINT* bw)
{
    return ffw_check(ffw_write_exact(fil, buff, btw, bw), PSTR("error writing file: %S\n"), NULL, NULL);
}

FRESULT ffw_seek(FIL* fil, FSIZE_t ofs)
{
    return ffw_check(f_lseek(fil, ofs), PSTR("error seeking file: %S\n"), NULL, NULL);
}

FRESULT ffw_delete(const TCHAR* path, const TCHAR* dummy)
{
    (void)dummy;
    FRESULT fr = fat_guard_mutation(path, true);
    return ffw_check(fr == FR_OK ? f_unlink(path) : fr, PSTR("error deleting '%s': %S\n"), path, NULL);
}

FRESULT ffw_rename(const TCHAR* path_old, const TCHAR* path_new)
{
    FRESULT fr = fat_guard_mutation(path_old, true);
    if (fr == FR_OK)
        fr = f_rename(path_old, path_new);
    return ffw_check(fr, PSTR("error renaming '%s' to '%s': %S\n"), path_old, path_new);
}

FRESULT ffw_copy(const TCHAR* path_old, const TCHAR* path_new)
{
    return ffw_check(f_copy(path_old, path_new), PSTR("error copying '%s' to '%s': %S\n"), path_old, path_new);
}

bool ffw_join_path(char* dst, size_t cap, const char* dir, size_t dir_len,
                   bool separator, const char* name)
{
    size_t name_len = strlen(name);
    if (dir_len + separator + name_len >= cap)
        return false;
    if (dir_len)
        memcpy(dst, dir, dir_len);
    if (separator)
        dst[dir_len++] = '/';
    memcpy(dst + dir_len, name, name_len + 1);
    return true;
}

/** @brief Join a monitor path, accepting either slash as a separator.
 * @param dst Nonoverlapping destination buffer.
 * @param cap Destination capacity including the NUL.
 * @param dir Optional directory prefix.
 * @param name Final component or complete path when dir is NULL.
 * @return True on success, or false when the path does not fit.
 */
static bool join_path(char* dst, size_t cap, const char* dir, const char* name)
{
    size_t len = dir ? strlen(dir) : 0;
    bool separator = len && dir[len - 1] != '/' && dir[len - 1] != '\\';
    return ffw_join_path(dst, cap, dir, len, separator, name);
}

/** @brief Enumerate wildcard arguments using caller-supplied path buffers.
 * Kept NOINLINE so the 256 bytes of path buffers stay off this frame.
 * @param operation Callback invoked for each matching path pair.
 * @param count Number of source arguments.
 * @param file Mutable wildcard source arguments.
 * @param dest Optional destination file or directory path.
 * @param srcpath Caller-supplied 128-byte source path buffer.
 * @param destpath Caller-supplied 128-byte destination path buffer.
 */
static NOINLINE void iterate_paths(operation_t operation, int count, char* file[], char* dest,
                                   char srcpath[128], char destpath[128])
{
    /* Most recent enumeration or directory-close status. */
    FRESULT fr = FR_OK;
    /* FatFs directory iterator. */
    DIR dir;
    /* Matched directory entry or metadata from f_stat. */
    FILINFO fno;

    /* Whether to append matched basenames to the destination. */
    bool dest_is_dir = dest != NULL && f_opendir(&dir, dest) == FR_OK;
    if (dest_is_dir)
        f_closedir(&dir);
    /* Index of the source argument being enumerated. */
    for (uint8_t i = 0; i < count; i++) {
        /* Current writable wildcard argument. */
        char* path = file[i];
        /* Path end used to walk back over trailing separators. */
        char* end = path + strlen(path);
        if (end != path && (end[-1] == '/' || end[-1] == '\\')) {
            // A trailing separator requires an existing directory.
            /* Directory existence and type check. */
            FRESULT status = f_stat(path, &fno);
            if (status == FR_OK && !(fno.fattrib & AM_DIR))
                status = FR_NO_PATH;
            if (ffw_check(status, PSTR("error resolving directory '%s': %S\n"), path, NULL) != FR_OK)
                continue;
            do {
                end--;
            } while (end != path && (end[-1] == '/' || end[-1] == '\\'));
            *end = '\0';
        }
        /* Directory portion of the source pattern, or NULL. */
        const char* parent;
        /* Final path component used as the wildcard filter. */
        const char* pattern = ffw_splitpath(path, &parent);
        fr = f_findfirst(&dir, &fno, parent ? parent : ".", pattern);

        while (fr == FR_OK && fno.fname[0] != 0) {
            if (!join_path(srcpath, 128, parent, fno.fname) ||
                (dest != NULL && !join_path(destpath, 128, dest_is_dir ? dest : NULL,
                                            dest_is_dir ? fno.fname : dest))) {
                fr = FR_INVALID_NAME;
                break;
            }
            operation(srcpath, destpath);
            fr = f_findnext(&dir, &fno);
        }
        /* Result of closing this pattern's iterator. */
        FRESULT closed = f_closedir(&dir);
        if (fr == FR_OK)
            fr = closed;
    }
    if (fr != FR_OK)
        printf_P(PSTR("error enumerating files: %S\n"), ffw_error(fr));
}

NOINLINE void ffw_iterate(operation_t operation, int count, char* file[], char* dest)
{
    /* Source and destination path work buffers, each with room for a NUL. */
    char srcpath[128], destpath[128];
    iterate_paths(operation, count, file, dest, srcpath, destpath);
}

/** @brief Packed error messages ordered by FatFs result code. */
const char fr_text[] PROGMEM = 
    "OK\0"                      // FR_OK
    "disk error\0"              // FR_DISK_ERR
    "internal error\0"          // FR_INT_ERR
    "drive not ready\0"         // FR_NOT_READY
    "file not found\0"          // FR_NO_FILE
    "path not found\0"          // FR_NO_PATH
    "invalid path name\0"       // FR_INVALID_NAME
    "access denied\0"           // FR_DENIED
    "file already exists\0"     // FR_EXIST
    "invalid object\0"          // FR_INVALID_OBJECT
    "write protected\0"         // FR_WRITE_PROTECTED
    "invalid drive number\0"    // FR_INVALID_DRIVE
    "drive not mounted\0"       // FR_NOT_ENABLED
    "invalid filesystem\0"      // FR_NO_FILESYSTEM
    "mkfs aborted\0"            // FR_MKFS_ABORTED
    "timeout\0"                 // FR_TIMEOUT
    "file locked\0"             // FR_LOCKED
    "out of memory\0"           // FR_NOT_ENOUGH_CORE
    "too many open files\0"     // FR_TOO_MANY_OPEN_FILES
    "invalid parameter\0";      // FR_INVALID_PARAMETER

const char* ffw_error(FRESULT fr)
{
    return skip_strings(fr_text, fr);
}

void ffw_init()
{
    /* Mount work area retained for the volume lifetime. */
    static FATFS fs;
    /* FatFs status for the current operation. */
    FRESULT fr;
    if ((fr = f_mount(&fs, "", 1)) != FR_OK)
        printf_P(PSTR("error mounting drive: %S\n"), skip_strings(fr_text, fr));
}
