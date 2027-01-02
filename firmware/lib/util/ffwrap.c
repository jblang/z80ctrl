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
#include "diskio.h"

#include "memory.h"
#include "tms9918.h"

#include "compiler.h"
#include "harvard.h"

#include "ffwrap.h"
#include "fat/fat.h"
#include "strutil.h"

/** @brief Copy a file in sector-sized chunks, optionally overwriting, and preserve its timestamp.
 * @param src Source file path.
 * @param dst Destination path.
 * @param overwrite True to replace an existing destination after guarding active users.
 * @return First open, guard, read, write, close, or utime failure, or FR_OK.
 */
FRESULT f_copy(
    const TCHAR* src, /* Pointer to the source file */
    const TCHAR* dst, /* Pointer to the dest file */
    bool overwrite
)
{
    FIL fsrc, fdst;         /* Open source and destination handles. */
    BYTE buffer[FF_MAX_SS]; /* Scratch space for one chunk of file data. */
    FRESULT fr;             /* First failure from copying or closing. */
    UINT br, bw;            /* Bytes read from the source and written to the destination. */

    fr = f_open(&fsrc, src, FA_READ);
    if (fr)
        return fr;

    if (overwrite) {
        fr = fat_guard_mutation(dst, true);
        if (fr == FR_OK) {
            FIL probe;
            FRESULT pr = f_open(&probe, dst, FA_READ);
            if (pr == FR_OK) {
                if (ffw_same_file(&fsrc, &probe))
                    fr = FR_DENIED;
                f_close(&probe);
            }
        }
    }
    if (fr == FR_OK) {
        fr = f_open(&fdst, dst, FA_WRITE | (overwrite ? FA_CREATE_ALWAYS : FA_CREATE_NEW));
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
    }

    /* Close status, used when no earlier operation failed. */
    FRESULT close_result = f_close(&fsrc);
    if (fr == FR_OK)
        fr = close_result;
    if (fr == FR_OK) {
        FILINFO info;
        if (f_stat(src, &info) == FR_OK && info.fdate != 0)
            fr = f_utime(dst, &info);
    }
    return fr;
}

/** @brief Check whether a character is a forward or backward path separator.
 * @param c Character to test.
 * @return True for `/` or `\`.
 */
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

    const char* colon = strchr(path, ':');
    if (colon) {
        if (colon != path + 1 ||
            (path[0] != '0' && path[0] != 'Z' && path[0] != 'z'))
            return FR_INVALID_DRIVE;
        path = colon + 1;
    }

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

/** @brief Convert a FatFs cluster count to KiB assuming 512-byte sectors.
 * @param clust Cluster count.
 * @param csize Sectors per cluster.
 * @return Capacity in KiB.
 */
static uint32_t clust_to_kib(DWORD clust, WORD csize)
{
    return csize >= 2 ? clust * (csize / 2) : clust / 2;
}

FRESULT ffw_getfree(uint32_t* total_kib, uint32_t* free_kib)
{
    FATFS* fs;
    DWORD free_clust;
    FRESULT fr = f_getfree("", &free_clust, &fs);
    if (fr != FR_OK)
        return fr;
    if (total_kib)
        *total_kib = clust_to_kib(fs->n_fatent - 2, fs->csize);
    if (free_kib)
        *free_kib = clust_to_kib(free_clust, fs->csize);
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
    if (!sep) {
        if (path[0] != '\0' && path[1] == ':') {
            if (path[0] == '0') {
                *parent = "0:";
                return path + 2;
            }
            if (path[0] == 'Z' || path[0] == 'z') {
                *parent = "Z:";
                return path + 2;
            }
        }
        return path;
    }

    *sep = '\0';
    if (sep == path)
        *parent = "/";
    else if (strcmp(path, "0:") == 0)
        *parent = "0:/";
    else if (strcasecmp(path, "z:") == 0)
        *parent = "Z:/";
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

NOINLINE FRESULT ffw_check(FRESULT fr, PGM_P op, const char* arg1, const char* arg2)
{
    if (fr != FR_OK) {
        const char* err = ffw_error(fr);
        if (arg1 == NULL)
            printf_P(PSTR("error %S: %S\n"), op, err);
        else if (arg2 == NULL)
            printf_P(PSTR("error %S '%s': %S\n"), op, arg1, err);
        else
            printf_P(PSTR("error %S '%s' to '%s': %S\n"), op, arg1, arg2, err);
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
    ffw_check(fr, PSTR("opening"), filename, NULL);
    if (fr == FR_OK && file != NULL) {
        fdev_setup_stream(file, fatfs_putchar, fatfs_getchar, _FDEV_SETUP_RW);
        fdev_set_udata(file, fil);
    }
    return fr;
}

FRESULT ffw_close(FIL* fil)
{
    return ffw_check(f_close(fil), PSTR("closing file"), NULL, NULL);
}

FRESULT ffw_read(FIL* fil, void* buff, UINT btr, UINT* br)
{
    return ffw_check(f_read(fil, buff, btr, br), PSTR("reading file"), NULL, NULL);
}

FRESULT ffw_write_exact(FIL* fil, const void* buff, UINT btw, UINT* bw)
{
    /* Raw write result before checking for a short count. */
    FRESULT fr = f_write(fil, buff, btw, bw);
    return fr == FR_OK && *bw != btw ? FR_DENIED : fr;
}

FRESULT ffw_write(FIL* fil, const void* buff, UINT btw, UINT* bw)
{
    return ffw_check(ffw_write_exact(fil, buff, btw, bw), PSTR("writing file"), NULL, NULL);
}

FRESULT ffw_seek(FIL* fil, FSIZE_t ofs)
{
    return ffw_check(f_lseek(fil, ofs), PSTR("seeking file"), NULL, NULL);
}

FRESULT ffw_del_err(FRESULT fr, const char* path)
{
    return ffw_check(fr, PSTR("deleting"), path, NULL);
}

void ffw_del_type_err(const char* path, bool want_dir)
{
    printf_P(PSTR("error deleting '%s': %S a directory\n"),
             path, want_dir ? PSTR("not") : PSTR("is"));
}

/** @brief Print a formatted copy diagnostic when fr is not FR_OK.
 * @param fr FatFs result to check.
 * @param src Source path.
 * @param dst Destination path.
 * @return Original FatFs result.
 */
static FRESULT copy_err(FRESULT fr, const char* src, const char* dst)
{
    return ffw_check(fr, PSTR("copying"), src, dst);
}

FRESULT ffw_delete(const TCHAR* path, const TCHAR* dummy)
{
    (void)dummy;
    FRESULT fr = fat_guard_mutation(path, true);
    return ffw_del_err(fr == FR_OK ? f_unlink(path) : fr, path);
}

/** @brief Delete a path after verifying whether it is a directory or a file.
 * @param path Target FAT path.
 * @param want_dir True to require a directory, false to require a regular file.
 * @return FatFs result, with a diagnostic on failure or type mismatch.
 */
static FRESULT delete_typed(const TCHAR* path, bool want_dir)
{
    FILINFO fno;
    FRESULT fr = f_stat(path, &fno);
    if (fr != FR_OK)
        return ffw_del_err(fr, path);
    if (((fno.fattrib & AM_DIR) != 0) != want_dir) {
        ffw_del_type_err(path, want_dir);
        return want_dir ? FR_NO_PATH : FR_DENIED;
    }
    return ffw_delete(path, NULL);
}

FRESULT ffw_delete_file(const TCHAR* path, const TCHAR* dummy)
{
    (void)dummy;
    return delete_typed(path, false);
}

FRESULT ffw_delete_dir(const TCHAR* path, const TCHAR* dummy)
{
    (void)dummy;
    return delete_typed(path, true);
}

#if FEAT_RECURSIVE
/** @brief Recognize the `.` and `..` directory entries.
 * @param name Entry filename.
 * @return True for `.` or `..`.
 */
static bool is_dot_entry(const char* name)
{
    return name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0'));
}

/** @brief Test whether child equals parent or lies beneath it.
 * @param parent Normalized absolute parent path.
 * @param child Normalized absolute candidate path.
 * @return True when child is the same path or a descendant of parent.
 */
static bool is_same_or_descendant(const char* parent, const char* child)
{
    size_t plen = strlen(parent);
    if (strcasecmp(parent, child) == 0)
        return true;
    if (plen == 1 && parent[0] == '/' && child[0] == '/')
        return true;
    return strncasecmp(child, parent, plen) == 0 && child[plen] == '/';
}

/** @brief Remove the last path component from an absolute path in place.
 * @param[in,out] path Writable normalized absolute path.
 */
static void strip_last_component(char* path)
{
    char* slash = strrchr(path, '/');
    if (slash)
        slash[slash == path ? 1 : 0] = '\0';
}

/** @brief Check whether abs_path is the current working directory or an ancestor of it.
 * @param abs_path Normalized absolute FAT path.
 * @return True if deleting abs_path would affect the current working directory.
 */
static NOINLINE bool is_cwd_or_ancestor(const char* abs_path)
{
    char cwd[128];
    if (f_getcwd(cwd, sizeof cwd) != FR_OK)
        return false;
    return is_same_or_descendant(abs_path, cwd);
}

/* Constant-stack iterative post-order deleter. Keeps the 128 B path buffer in the caller. */
/** @brief Iteratively delete a directory tree using the caller's path buffer.
 * @param[in,out] cur Mutable 128-byte buffer initialized to the absolute root path.
 * @param cancelled Optional cancellation flag polled between entries.
 * @return FR_OK on completion or cancellation, or the first FatFs error.
 */
static NOINLINE FRESULT deltree_run(char cur[128], const volatile bool* cancelled)
{
    FILINFO fno;
    DIR dir;
    FRESULT fr = f_stat(cur, &fno);
    if (fr != FR_OK)
        return ffw_del_err(fr, cur);
    if (!(fno.fattrib & AM_DIR))
        return ffw_delete(cur, NULL);

    size_t root_len = strlen(cur);
    while (!(cancelled && *cancelled)) {
        fr = f_opendir(&dir, cur);
        if (fr != FR_OK)
            return ffw_del_err(fr, cur);

        bool descended = false;
        size_t dir_len = strlen(cur);
        while (!(cancelled && *cancelled)) {
            fr = f_readdir(&dir, &fno);
            if (fr != FR_OK || fno.fname[0] == '\0')
                break;
            if (is_dot_entry(fno.fname))
                continue;
            if (!ffw_join_path(cur, 128, cur, dir_len, true, fno.fname)) {
                fr = ffw_del_err(FR_INVALID_NAME, cur);
                break;
            }
            if (fno.fattrib & AM_DIR) {
                descended = true;
                f_closedir(&dir);
                break;
            }
            if (fno.fattrib & AM_RDO) {
                fr = ffw_del_err(FR_DENIED, cur);
                cur[dir_len] = '\0';
                break;
            }
            fr = ffw_delete(cur, NULL);
            cur[dir_len] = '\0';
            if (fr != FR_OK)
                break;
        }
        if (descended)
            continue;
        FRESULT closed = f_closedir(&dir);
        if (fr == FR_OK)
            fr = closed;
        if (fr != FR_OK)
            return fr;
        if (cancelled && *cancelled)
            return FR_OK;
        fr = ffw_delete(cur, NULL);
        if (fr != FR_OK)
            return fr;
        if (strlen(cur) == root_len)
            return FR_OK;
        strip_last_component(cur);
    }
    return FR_OK;
}

NOINLINE FRESULT ffw_deltree(const TCHAR* path, const volatile bool* cancelled)
{
    char cur[128];
    FRESULT fr = resolve_absolute(path, cur, sizeof cur);
    if (fr != FR_OK)
        return ffw_del_err(fr, path);
    if (cur[1] == '\0' || is_cwd_or_ancestor(cur))
        return ffw_del_err(FR_DENIED, cur);
    return deltree_run(cur, cancelled);
}

/* Constant-stack iterative depth-first directory copier. Path buffers live in caller. */
/** @brief Iteratively copy a directory tree using caller-supplied path buffers.
 * @param[in,out] src Mutable 128-byte buffer initialized to the absolute source path.
 * @param[in,out] dst Mutable 128-byte buffer initialized to the absolute destination path.
 * @param overwrite True to overwrite existing destination files.
 * @param cancelled Optional cancellation flag polled between entries.
 * @return FR_OK on completion or cancellation, or the first FatFs error.
 */
static NOINLINE FRESULT copy_tree_run(char src[128], char dst[128], bool overwrite,
                                      const volatile bool* cancelled)
{
    uint16_t skip[16];
    uint8_t depth = 0;
    uint16_t idx = 0;
    FILINFO fno;
    DIR dir;

    while (!(cancelled && *cancelled)) {
        FRESULT fr;
        if (idx == 0) {
            fr = f_mkdir(dst);
            if (fr == FR_EXIST) {
                fr = f_stat(dst, &fno);
                if (fr == FR_OK && !(fno.fattrib & AM_DIR))
                    fr = FR_NO_PATH;
            }
            if (fr != FR_OK)
                return copy_err(fr, src, dst);
        }

        fr = f_opendir(&dir, src);
        if (fr != FR_OK)
            return copy_err(fr, src, dst);

        uint16_t seen = 0;
        bool descended = false;
        size_t src_len = strlen(src);
        size_t dst_len = strlen(dst);

        while (!(cancelled && *cancelled)) {
            fr = f_readdir(&dir, &fno);
            if (fr != FR_OK || fno.fname[0] == '\0')
                break;
            if (is_dot_entry(fno.fname))
                continue;
            if (seen++ < idx)
                continue;
            idx = seen;
            if (!ffw_join_path(src, 128, src, src_len, src_len > 1, fno.fname) ||
                !ffw_join_path(dst, 128, dst, dst_len, dst_len > 1, fno.fname)) {
                fr = FR_INVALID_NAME;
            } else if (fno.fattrib & AM_DIR) {
                if (depth >= sizeof skip / sizeof skip[0]) {
                    fr = FR_INVALID_NAME;
                } else {
                    skip[depth++] = idx;
                    idx = 0;
                    descended = true;
                    f_closedir(&dir);
                    break;
                }
            } else {
                fr = ffw_copy_ex(src, dst, overwrite);
                src[src_len] = '\0';
                dst[dst_len] = '\0';
                if (fr != FR_OK)
                    break;
                continue;
            }
            src[src_len] = '\0';
            dst[dst_len] = '\0';
            copy_err(fr, src, dst);
            break;
        }
        if (descended)
            continue;
        FRESULT closed = f_closedir(&dir);
        if (fr == FR_OK)
            fr = closed;
        if (fr != FR_OK)
            return fr;
        if (cancelled && *cancelled)
            return FR_OK;
        if (depth == 0)
            return FR_OK;
        idx = skip[--depth];
        strip_last_component(src);
        strip_last_component(dst);
    }
    return FR_OK;
}

NOINLINE FRESULT ffw_copy_tree(const TCHAR* src, const TCHAR* dst, bool overwrite,
                               const volatile bool* cancelled)
{
    char src_abs[128], dst_abs[128];
    FRESULT fr = resolve_absolute(src, src_abs, sizeof src_abs);
    if (fr == FR_OK)
        fr = resolve_absolute(dst, dst_abs, sizeof dst_abs);
    if (fr != FR_OK)
        return copy_err(fr, src, dst);

    FILINFO src_info, dst_info;
    fr = f_stat(src_abs, &src_info);
    if (fr != FR_OK)
        return copy_err(fr, src_abs, dst_abs);
    bool src_is_dir = (src_info.fattrib & AM_DIR) != 0;

    if (f_stat(dst_abs, &dst_info) == FR_OK) {
        if (dst_info.fattrib & AM_DIR) {
            if (src_abs[1] != '\0') {
                const char* base = strrchr(src_abs, '/') + 1;
                size_t dlen = strlen(dst_abs);
                if (!ffw_join_path(dst_abs, sizeof dst_abs, dst_abs, dlen, dlen > 1, base))
                    return copy_err(FR_INVALID_NAME, src_abs, dst_abs);
            }
        } else if (src_is_dir) {
            return copy_err(FR_NO_PATH, src_abs, dst_abs);
        }
    }
    if (!src_is_dir)
        return ffw_copy_ex(src_abs, dst_abs, overwrite);
    if (is_same_or_descendant(src_abs, dst_abs))
        return copy_err(FR_DENIED, src_abs, dst_abs);
    return copy_tree_run(src_abs, dst_abs, overwrite, cancelled);
}
#endif

#if FEAT_VOL_LABEL
FRESULT ffw_getlabel(char label[12], DWORD* vsn)
{
    label[0] = '\0';
    FRESULT fr = f_getlabel("", label, vsn);
    return ffw_check(fr, PSTR("reading volume label"), NULL, NULL);
}

FRESULT ffw_setlabel(const char* label)
{
    FRESULT fr = f_setlabel(label);
    return ffw_check(fr, PSTR("setting volume label"), NULL, NULL);
}
#endif

FRESULT ffw_chmod(const TCHAR* path, BYTE attr, BYTE mask)
{
    FRESULT fr = fat_guard_mutation(path, true);
    if (fr == FR_OK)
        fr = f_chmod(path, attr, mask);
    return ffw_check(fr, PSTR("setting attributes on"), path, NULL);
}

FRESULT ffw_touch(const TCHAR* path)
{
    FILINFO fno;
    FRESULT fr = f_stat(path, &fno);
    if (fr == FR_NO_FILE) {
        FIL fil;
        fr = f_open(&fil, path, FA_WRITE | FA_CREATE_NEW);
        if (fr == FR_OK)
            fr = f_close(&fil);
    } else if (fr == FR_OK) {
        fr = fat_guard_mutation(path, true);
        if (fr == FR_OK) {
            DWORD now = get_fattime();
            FILINFO stamp = { .fdate = (WORD)(now >> 16), .ftime = (WORD)now };
            fr = f_utime(path, &stamp);
        }
    }
    return ffw_check(fr, PSTR("touching"), path, NULL);
}

FRESULT ffw_sync(void)
{
    DRESULT res = disk_sync(DRV_MMC);
    if (res == RES_OK)
        return FR_OK;
    return res == RES_NOTRDY ? FR_NOT_READY : FR_DISK_ERR;
}

FRESULT ffw_rename(const TCHAR* path_old, const TCHAR* path_new)
{
    FRESULT fr = fat_guard_mutation(path_old, true);
    if (fr == FR_OK)
        fr = f_rename(path_old, path_new);
    return ffw_check(fr, PSTR("renaming"), path_old, path_new);
}

FRESULT ffw_copy_ex(const TCHAR* path_old, const TCHAR* path_new, bool overwrite)
{
    return copy_err(f_copy(path_old, path_new, overwrite), path_old, path_new);
}

FRESULT ffw_copy(const TCHAR* path_old, const TCHAR* path_new)
{
    return ffw_copy_ex(path_old, path_new, false);
}

FRESULT ffw_copy_overwrite(const TCHAR* path_old, const TCHAR* path_new)
{
    return ffw_copy_ex(path_old, path_new, true);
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
    bool separator = len && dir[len - 1] != '/' && dir[len - 1] != '\\' && dir[len - 1] != ':';
    return ffw_join_path(dst, cap, dir, len, separator, name);
}

/** @brief Enumerate wildcard arguments using caller-supplied path buffers.
 * Kept NOINLINE so the 256 bytes of path buffers stay off this frame.
 * @param operation Callback invoked for each matching path pair.
 * @param ctx Caller-owned state forwarded to operation.
 * @param count Number of source arguments.
 * @param file Mutable wildcard source arguments.
 * @param dest Optional destination file or directory path.
 * @param srcpath Caller-supplied 128-byte source path buffer.
 * @param destpath Caller-supplied 128-byte destination path buffer.
 */
static NOINLINE void iterate_paths(ffw_ctx_op_t operation, void* ctx, int count, char* file[],
                                   char* dest, char srcpath[128], char destpath[128])
{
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
            if (ffw_check(status, PSTR("resolving directory"), path, NULL) != FR_OK)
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
        FRESULT fr = f_findfirst(&dir, &fno, parent ? parent : ".", pattern);
        bool matched = false;

        while (fr == FR_OK && fno.fname[0] != 0) {
            matched = true;
            if (!join_path(srcpath, 128, parent, fno.fname) ||
                (dest != NULL && !join_path(destpath, 128, dest_is_dir ? dest : NULL,
                                            dest_is_dir ? fno.fname : dest))) {
                fr = FR_INVALID_NAME;
                break;
            }
            operation(srcpath, destpath, ctx);
            fr = f_findnext(&dir, &fno);
        }
        /* Result of closing this pattern's iterator. */
        FRESULT closed = f_closedir(&dir);
        if (fr == FR_OK)
            fr = closed;
        if (fr != FR_OK)
            ffw_check(fr, PSTR("enumerating files"), NULL, NULL);
        else if (!matched)
            puts_P(ffw_error(FR_NO_FILE));
    }
}

/** @brief Adapt a context-free @ref operation_t callback for @ref ffw_iterate_ctx.
 * @param path_old Matched source path.
 * @param path_new Resolved destination path, or NULL.
 * @param ctx Function pointer cast from @ref operation_t.
 * @return Result returned by the wrapped callback.
 */
static FRESULT invoke_op(const TCHAR* path_old, const TCHAR* path_new, void* ctx)
{
    return ((operation_t)ctx)(path_old, path_new);
}

NOINLINE void ffw_iterate_ctx(ffw_ctx_op_t operation, void* ctx, int count, char* file[], char* dest)
{
    /* Source and destination path work buffers, each with room for a NUL. */
    char srcpath[128], destpath[128];
    iterate_paths(operation, ctx, count, file, dest, srcpath, destpath);
}

NOINLINE void ffw_iterate(operation_t operation, int count, char* file[], char* dest)
{
    ffw_iterate_ctx(invoke_op, (void*)operation, count, file, dest);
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
        ffw_check(fr, PSTR("mounting drive"), NULL, NULL);
}
