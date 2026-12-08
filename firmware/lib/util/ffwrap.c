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
 * @file ffwrap.c Wrapper functions for FatFS
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ff.h"

#include "memory.h"
#include "tms9918.h"

#include "harvard.h"

#include "ffwrap.h"
#include "strutil.h"

/*-----------------------------------------------------------------------*/
/* Copy a File/Directory                                                 */
/*-----------------------------------------------------------------------*/

FRESULT f_copy(
    const TCHAR* src, /* Pointer to the source file */
    const TCHAR* dst /* Pointer to the dest file */
)
{
    FIL fsrc, fdst; /* File objects */
    BYTE buffer[FF_MAX_SS]; /* File copy buffer */
    FRESULT fr; /* FatFs function common result code */
    UINT br, bw; /* File read/write count */

    /* Open source file on the drive 1 */
    fr = f_open(&fsrc, src, FA_READ);
    if (fr)
        return fr;

    /* Create destination file on the drive 0 */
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

        FRESULT close_result = f_close(&fdst);
        if (fr == FR_OK)
            fr = close_result;
    }

    FRESULT close_result = f_close(&fsrc);
    return fr == FR_OK ? close_result : fr;
}

/* Split in place, keeping the root of an absolute path as the parent. */
const char* ffw_splitpath(char* path, const char** parent)
{
    char* sep = strrchr(path, '/');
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

/**
 * FatFS wrapper to write a single byte to a file, used by stdio library
 */
int fatfs_putchar(char c, FILE* stream)
{
    FIL* fil = fdev_get_udata(stream);
    UINT bw;
    return ffw_write_exact(fil, &c, 1, &bw) == FR_OK ? 0 : _FDEV_ERR;
}

/**
 * FatFS wrapper to read a single byte from a file, used by stdio library
 */
int fatfs_getchar(FILE* stream)
{
    FIL* fil = fdev_get_udata(stream);
    uint8_t c;
    UINT br;

    if (f_read(fil, &c, 1, &br) != FR_OK)
        return _FDEV_ERR;
    return br == 0 ? _FDEV_EOF : c;
}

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

FRESULT ffw_open(FIL* fil, FILE* file, const TCHAR* filename, BYTE mode)
{
    FRESULT fr = ffw_check(f_open(fil, filename, mode), PSTR("error opening '%s': %S\n"), filename, NULL);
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
    return ffw_check(f_unlink(path), PSTR("error deleting '%s': %S\n"), path, NULL);
}

FRESULT ffw_rename(const TCHAR* path_old, const TCHAR* path_new)
{
    return ffw_check(f_rename(path_old, path_new), PSTR("error renaming '%s' to '%s': %S\n"), path_old, path_new);
}

FRESULT ffw_copy(const TCHAR* path_old, const TCHAR* path_new)
{
    return ffw_check(f_copy(path_old, path_new), PSTR("error copying '%s' to '%s': %S\n"), path_old, path_new);
}

static bool join_path(char* dst, size_t cap, const char* dir, const char* name)
{
    size_t dlen = dir ? strlen(dir) : 0;
    size_t nlen = strlen(name);
    bool separator = dlen && dir[dlen - 1] != '/' && dir[dlen - 1] != '\\';
    if (dlen + separator + nlen + 1 > cap)
        return false;
    if (dlen)
        memcpy(dst, dir, dlen);
    if (separator)
        dst[dlen++] = '/';
    memcpy(dst + dlen, name, nlen + 1);
    return true;
}

void ffw_iterate(operation_t operation, int count, char* file[], char* dest)
{
    FRESULT fr = FR_OK;
    DIR dir;
    FILINFO fno;
    char srcpath[128], destpath[128];

    bool dest_is_dir = dest != NULL && f_opendir(&dir, dest) == FR_OK;
    if (dest_is_dir)
        f_closedir(&dir);
    for (uint8_t i = 0; i < count; i++) {
        char* path = file[i];
        char* end = path + strlen(path);
        if (end != path && (end[-1] == '/' || end[-1] == '\\')) {
            // A trailing separator requires an existing directory.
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
        const char* parent;
        const char* pattern = ffw_splitpath(path, &parent);
        fr = f_findfirst(&dir, &fno, parent ? parent : ".", pattern);

        while (fr == FR_OK && fno.fname[0] != 0) {
            if (!join_path(srcpath, sizeof srcpath, parent, fno.fname) ||
                (dest != NULL && !join_path(destpath, sizeof destpath, dest_is_dir ? dest : NULL,
                                            dest_is_dir ? fno.fname : dest))) {
                fr = FR_INVALID_NAME;
                break;
            }
            operation(srcpath, destpath);
            fr = f_findnext(&dir, &fno);
        }
        FRESULT closed = f_closedir(&dir);
        if (fr == FR_OK)
            fr = closed;
    }
    if (fr != FR_OK)
        printf_P(PSTR("error enumerating files: %S\n"), ffw_error(fr));
}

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
    static FATFS fs;
    FRESULT fr;
    if ((fr = f_mount(&fs, "", 1)) != FR_OK)
        printf_P(PSTR("error mounting drive: %S\n"), skip_strings(fr_text, fr));
}
