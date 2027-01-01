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
 * @ingroup monitor
 * @brief Monitor file and directory commands and serial file transfers.
 */

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <util/delay.h>

#include "ff.h"

#include "memory.h"
#include "sst39sf0x0.h"
#include "tms9918.h"

#include "compiler.h"
#include "ffwrap.h"
#include "ihex.h"
#include "harvard.h"
#include "strutil.h"
#include "term.h"
#include "xmodem.h"
#include "zmodem.h"

#include "z80ctrl.h"

void cli_pwd(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    char buf[MAXBUF];
    FRESULT fr = f_getcwd(buf, sizeof buf);
    if (fr != FR_OK) {
        printf_P(PSTR("error getting directory: %S\n"), ffw_error(fr));
        return;
    }
    ffw_print_path(buf);
    putchar('\n');
}

void cli_chdir(int argc, char* argv[])
{
    if (argc == 1) {
        cli_pwd(argc, argv);
        return;
    }
    FRESULT fr = f_chdir(argv[1]); /* Result of changing FAT's current directory. */
    if (fr)
        printf_P(PSTR("error changing directory: %S\n"), ffw_error(fr));
}

void cli_mkdir(int argc, char* argv[])
{
    /* i walks the requested paths and fr tracks each individual creation attempt. */
    for (uint8_t i = 1; i < argc; i++) {
        FRESULT fr = f_mkdir(argv[i]);
        if (fr != FR_OK)
            printf_P(PSTR("error making directory %s: %S\n"), argv[i], ffw_error(fr));
    }
}

#if FEAT_DIR_SORT
/** @brief Maximum directory entries buffered on the stack for sorting. */
#define DIR_SORT_MAX 192
/** @brief Sort key codes for @ref cli_dir. */
enum {
    SORT_NONE, /**< FAT directory order (no sorting). */
    SORT_NAME, /**< Case-insensitive filename order. */
    SORT_EXT,  /**< Case-insensitive extension order. */
    SORT_SIZE, /**< File size order. */
    SORT_DATE  /**< Modification date and time order. */
};
#endif

/** @brief Compact directory entry metadata used for printing and sorting. */
typedef struct {
    char fname[13]; /**< 8.3 entry name with NUL terminator. */
    FSIZE_t fsize;  /**< File size in bytes (0 for directories). */
    WORD fdate;     /**< Packed FAT modification date. */
    WORD ftime;     /**< Packed FAT modification time. */
    BYTE fattrib;   /**< FAT attribute bits. */
} dir_entry_t;

/** @brief Parsed listing options shared by `dir` and `ls`. */
typedef struct {
    bool unix_mode;  /**< Unix `ls` syntax (vs. DOS `dir`). */
    bool long_fmt;   /**< Detailed one-entry-per-line layout. */
    bool show_all;   /**< Include hidden and system entries. */
    bool paged;      /**< Pause every screenheight lines. */
#if FEAT_DIR_SORT
    uint8_t sort_key; /**< Active sort key (SORT_*). */
    bool sort_rev;    /**< Reverse primary sort comparison. */
    bool dirs_first;  /**< Group directories before files. */
#endif
} dir_opts_t;

/** @brief Mutable listing counters and pagination state shared across entries. */
typedef struct {
    uint8_t maxcnt;       /**< Wide-mode columns per row. */
    UINT files;           /**< Non-directory entries printed. */
    UINT dirs;            /**< Directory entries printed. */
    uint32_t total_bytes; /**< Sum of visible non-directory file sizes. */
    uint8_t lines;        /**< Lines printed since the last pager pause. */
    bool stopped;         /**< Set when the user quits the pager. */
} dir_state_t;

static void copy_dir_entry(dir_entry_t* dst, const FILINFO* src)
{
    memcpy(dst->fname, src->fname, sizeof dst->fname);
    dst->fsize = src->fsize;
    dst->fdate = src->fdate;
    dst->ftime = src->ftime;
    dst->fattrib = src->fattrib;
}

static bool parse_dir_dos_opt(const char* spec, void* ctx)
{
    dir_opts_t* opts = ctx;
    char c = tolower((unsigned char)spec[0]);
    if (spec[1] == '\0') {
        if (c == 'w') {
            opts->long_fmt = false;
            return true;
        }
        if (c == 'a') {
            opts->show_all = true;
            return true;
        }
        if (c == 'p') {
            opts->paged = true;
            return true;
        }
#if FEAT_DIR_SORT
        if (c == 'o') {
            opts->sort_key = SORT_NAME;
            opts->sort_rev = false;
            opts->dirs_first = false;
            return true;
        }
#endif
        return false;
    }
#if FEAT_DIR_SORT
    if (c == 'o') {
        const char* p = spec + 1;
        if (*p == ':')
            p++;
        if (*p == '\0')
            return false;
        uint8_t key = SORT_NONE;
        bool rev = false;
        bool dirs_first = false;
        bool next_rev = false;
        for (; *p; p++) {
            char k = tolower((unsigned char)*p);
            if (k == '-') {
                if (next_rev || p[1] == '\0')
                    return false;
                next_rev = true;
                continue;
            }
            if (k == 'g') {
                dirs_first = true;
                next_rev = false;
                continue;
            }
            if (k == 'n')
                key = SORT_NAME;
            else if (k == 'e')
                key = SORT_EXT;
            else if (k == 's')
                key = SORT_SIZE;
            else if (k == 'd')
                key = SORT_DATE;
            else
                return false;
            rev = next_rev;
            next_rev = false;
        }
        opts->sort_key = key == SORT_NONE ? SORT_NAME : key;
        opts->sort_rev = rev;
        opts->dirs_first = dirs_first;
        return true;
    }
#endif
    return false;
}

static bool parse_dir_unix_opt(char flag, void* ctx)
{
    dir_opts_t* opts = ctx;
    switch (flag) {
    case 'l': opts->long_fmt = true; return true;
    case 'a': opts->show_all = true; return true;
    case 'm': opts->paged = true; return true;
#if FEAT_DIR_SORT
    case 'S': opts->sort_key = SORT_SIZE; opts->sort_rev = true; return true;
    case 't': opts->sort_key = SORT_DATE; opts->sort_rev = true; return true;
    case 'r': opts->sort_rev = !opts->sort_rev; return true;
    case 'U': opts->sort_key = SORT_NONE; opts->sort_rev = false; return true;
#endif
    default: return false;
    }
}

static void print_attrs(BYTE fattrib)
{
    putchar((fattrib & AM_DIR) ? 'd' : '-');
    putchar((fattrib & AM_RDO) ? 'r' : '-');
    putchar((fattrib & AM_HID) ? 'h' : '-');
    putchar((fattrib & AM_SYS) ? 's' : '-');
    putchar((fattrib & AM_ARC) ? 'a' : '-');
}

/* Keep MAXBUF off cli_dir()'s frame before dir_run_sorted() allocates its buffer. */
static NOINLINE uint8_t print_dos_dir_header(const char* dir_path)
{
    uint8_t lines = 0;
#if FEAT_VOL_LABEL
    char label[12];
    DWORD vsn = 0;
    if (ffw_getlabel(label, &vsn) == FR_OK) {
        if (label[0])
            printf_P(PSTR(" Volume in drive Z is %s\n"), label);
        else
            puts_P(PSTR(" Volume in drive Z has no label"));
        printf_P(PSTR(" Volume Serial Number is %04X-%04X\n"),
                 (unsigned)(vsn >> 16), (unsigned)(vsn & 0xffff));
        lines += 2;
    }
#endif
    fputs_P(PSTR(" Directory of Z:"), stdout);
    char resolved[MAXBUF];
    ffw_print_path(resolve_absolute(dir_path, resolved, sizeof resolved) == FR_OK
                       ? resolved
                       : dir_path);
    fputs_P(PSTR("\n\n"), stdout);
    lines += 2;
    return lines;
}

static bool print_dir_entry(const dir_entry_t* e, const dir_opts_t* opts, dir_state_t* st)
{
    bool is_dir = (e->fattrib & AM_DIR) != 0;
    UINT cnt = st->files + st->dirs;
    if (is_dir)
        st->dirs++;
    else {
        st->files++;
        st->total_bytes += e->fsize;
    }

    if (opts->long_fmt) {
        unsigned mon = (e->fdate >> 5) & 0x0f;
        unsigned day = e->fdate & 0x1f;
        bool valid_date = e->fdate != 0 && mon != 0 && day != 0;

        if (opts->unix_mode) {
            print_attrs(e->fattrib);
            printf_P(PSTR(" %8lu "), (unsigned long)e->fsize);
            if (!valid_date)
                fputs_P(PSTR("---- -- -- --:-- "), stdout);
            else
                printf_P(PSTR("%04u-%02u-%02u %02u:%02u "),
                         (unsigned)((e->fdate >> 9) + 1980), mon, day,
                         (unsigned)(e->ftime >> 11), (unsigned)((e->ftime >> 5) & 0x3f));
            printf_P(PSTR("%s\n"), e->fname);
        } else {
            char base[9];
            const char* dot = e->fname[0] == '.' ? NULL : strchr(e->fname, '.');
            const char* ext = dot ? dot + 1 : "";
            size_t blen = dot ? (size_t)(dot - e->fname) : strlen(e->fname);
            if (blen > 8)
                blen = 8;
            memcpy(base, e->fname, blen);
            base[blen] = '\0';
            printf_P(PSTR("%-8s %-3s "), base, ext);
            if (is_dir)
                fputs_P(PSTR("<DIR>    "), stdout);
            else
                printf_P(PSTR("%8lu "), (unsigned long)e->fsize);
            if (!valid_date) {
                fputs_P(PSTR("-- -- -- --:--\n"), stdout);
            } else {
                unsigned year = ((e->fdate >> 9) + 1980) % 100;
                unsigned hour = e->ftime >> 11;
                char ampm = hour >= 12 ? 'p' : 'a';
                hour %= 12;
                if (hour == 0)
                    hour = 12;
                printf_P(PSTR("%02u-%02u-%02u %2u:%02u%c\n"),
                         mon, day, year, hour, (unsigned)((e->ftime >> 5) & 0x3f), ampm);
            }
        }
        return !opts->paged || term_page(&st->lines, screenheight);
    }

    if (cnt % st->maxcnt == 0 && cnt != 0) {
        putchar('\n');
        if (opts->paged && !term_page(&st->lines, screenheight))
            return false;
    }
    char buf[15];
    size_t len = strlen(e->fname);
    if (is_dir) {
        if (opts->unix_mode) {
            memcpy(buf, e->fname, len);
            buf[len++] = '/';
            buf[len] = '\0';
        } else {
            buf[0] = '[';
            memcpy(buf + 1, e->fname, len);
            buf[len + 1] = ']';
            buf[len + 2] = '\0';
        }
    } else {
        memcpy(buf, e->fname, len + 1);
    }
    uint8_t col = cnt % st->maxcnt;
    printf_P(col + 1 == st->maxcnt ? PSTR("%s") : PSTR("%-16s"), buf);
    return true;
}

#if FEAT_DIR_SORT
static const char* dir_ext(const char* name)
{
    const char* dot = strrchr(name, '.');
    return dot ? dot + 1 : name + strlen(name);
}

static int dir_cmp(const dir_entry_t* a, const dir_entry_t* b, const dir_opts_t* opts)
{
    if (opts->dirs_first) {
        int da = (a->fattrib & AM_DIR) != 0;
        int db = (b->fattrib & AM_DIR) != 0;
        if (da != db)
            return db - da;
    }
    int cmp = 0;
    switch (opts->sort_key) {
    case SORT_EXT:
        cmp = strcasecmp(dir_ext(a->fname), dir_ext(b->fname));
        break;
    case SORT_SIZE:
        if (a->fsize < b->fsize)
            cmp = -1;
        else if (a->fsize > b->fsize)
            cmp = 1;
        break;
    case SORT_DATE:
        if (a->fdate != b->fdate)
            cmp = a->fdate < b->fdate ? -1 : 1;
        else if (a->ftime != b->ftime)
            cmp = a->ftime < b->ftime ? -1 : 1;
        break;
    default:
        break;
    }
    if (cmp == 0)
        cmp = strcasecmp(a->fname, b->fname);
    return opts->sort_rev ? -cmp : cmp;
}

/* Keep the 4.2 KB sort buffer out of cli_dir() so unsorted streaming stays small on stack. */
static NOINLINE FRESULT dir_run_sorted(DIR* dir, FILINFO* finfo, const dir_opts_t* opts,
                                       dir_state_t* st, bool* overflow)
{
    dir_entry_t entries[DIR_SORT_MAX];
    UINT n = 0;
    FRESULT fr = FR_OK;

    while (fr == FR_OK && finfo->fname[0] && !term_cancelled) {
        if (opts->show_all || !(finfo->fattrib & (AM_HID | AM_SYS))) {
            if (n < DIR_SORT_MAX) {
                copy_dir_entry(&entries[n++], finfo);
            } else {
                *overflow = true;
                puts_P(PSTR("directory too large to sort; showing unsorted"));
                for (UINT i = 0; i < n && !term_cancelled; i++) {
                    if (!print_dir_entry(&entries[i], opts, st)) {
                        st->stopped = true;
                        break;
                    }
                }
                return FR_OK;
            }
        }
        fr = f_findnext(dir, finfo);
    }
    if (term_cancelled || fr != FR_OK)
        return fr;

    for (UINT gap = n / 2; gap > 0; gap /= 2) {
        for (UINT i = gap; i < n; i++) {
            dir_entry_t tmp = entries[i];
            UINT j = i;
            while (j >= gap && dir_cmp(&entries[j - gap], &tmp, opts) > 0) {
                entries[j] = entries[j - gap];
                j -= gap;
            }
            entries[j] = tmp;
        }
    }
    for (UINT i = 0; i < n && !term_cancelled; i++) {
        if (!print_dir_entry(&entries[i], opts, st)) {
            st->stopped = true;
            break;
        }
    }
    return fr;
}
#endif

void cli_dir(int argc, char* argv[])
{
    bool unix_mode = argv[0][0] == 'l';
    dir_opts_t opts = {
        .unix_mode = unix_mode,
        .long_fmt = !unix_mode,
        .show_all = false,
        .paged = false,
#if FEAT_DIR_SORT
        .sort_key = SORT_NAME,
        .sort_rev = false,
        .dirs_first = false,
#endif
    };
    argc = unix_mode
        ? parse_unix_opts(argc, argv, parse_dir_unix_opt, &opts)
        : parse_dos_opts(argc, argv, parse_dir_dos_opt, &opts);
    if (argc < 0)
        return;
    if (argc > 2) {
        puts_P(PSTR("too many arguments"));
        return;
    }

    FILINFO finfo;                             /* Current matching directory entry. */
    DIR dir;                                   /* FatFs search cursor. */
    char* dirname = argc == 1 ? "." : argv[1]; /* Path or pattern to resolve. */
    const char* dir_path = dirname;            /* Directory path shown in DOS header. */

    FRESULT fr = f_findfirst(&dir, &finfo, dirname, "*"); /* Search result or error. */
    if (argc > 1 && (fr == FR_NO_PATH || fr == FR_INVALID_NAME)) {
        const char* parent; /* Parent directory, or NULL for a bare pattern. */
        const char* pattern = ffw_splitpath(dirname, &parent); /* Final path component. */
        dir_path = parent ? parent : ".";
        fr = f_findfirst(&dir, &finfo, dir_path, pattern);
    }
    if (fr != FR_OK) {
        printf_P(PSTR("error opening directory: %S\n"), ffw_error(fr));
        return;
    }

    uint8_t maxcnt = screenwidth / 16; /* Number of entry columns per row. */
    if (!maxcnt)
        maxcnt = 1;
    dir_state_t st = { .maxcnt = maxcnt };
    if (!unix_mode)
        st.lines = print_dos_dir_header(dir_path);

    term_watch_ctrl_c(true);
#if FEAT_DIR_SORT
    bool overflow = false;
    if (opts.sort_key != SORT_NONE)
        fr = dir_run_sorted(&dir, &finfo, &opts, &st, &overflow);
    if (!st.stopped && !term_cancelled && fr == FR_OK && (opts.sort_key == SORT_NONE || overflow))
#endif
    {
        dir_entry_t entry;
        while (fr == FR_OK && finfo.fname[0] && !term_cancelled) {
            if (opts.show_all || !(finfo.fattrib & (AM_HID | AM_SYS))) {
                copy_dir_entry(&entry, &finfo);
                if (!print_dir_entry(&entry, &opts, &st)) {
                    st.stopped = true;
                    break;
                }
            }
            fr = f_findnext(&dir, &finfo);
        }
    }
    term_watch_ctrl_c(false);
    f_closedir(&dir);
    if (term_cancelled || st.stopped)
        return;
    if (fr != FR_OK) {
        printf_P(PSTR("\nerror reading directory: %S\n"), ffw_error(fr));
        return;
    }
    UINT cnt = st.files + st.dirs;
    if (!cnt) {
        puts_P(PSTR("file not found"));
        return;
    }
    if (unix_mode) {
        if (!opts.long_fmt)
            putchar('\n');
        return;
    }
    if (!opts.long_fmt)
        putchar('\n');
    printf_P(PSTR("%7u file(s) %8lu bytes\n"), st.files, (unsigned long)st.total_bytes);
    uint32_t free_kib;
    if (ffw_getfree(NULL, &free_kib) == FR_OK)
        printf_P(PSTR("%7u dir(s)  %8lu KiB free\n"), st.dirs, (unsigned long)free_kib);
    else
        printf_P(PSTR("%7u dir(s)\n"), st.dirs);
}

static bool parse_type_dos_opt(const char* spec, void* ctx)
{
    if (tolower((unsigned char)spec[0]) == 'p' && spec[1] == '\0') {
        *(bool*)ctx = true;
        return true;
    }
    return false;
}

static bool parse_cat_unix_opt(char flag, void* ctx)
{
    if (flag == 'm') {
        *(bool*)ctx = true;
        return true;
    }
    return false;
}

void cli_type(int argc, char* argv[])
{
    bool paged = argv[0][0] == 'm';
    if (argv[0][0] == 't')
        argc = parse_dos_opts(argc, argv, parse_type_dos_opt, &paged);
    else if (argv[0][0] == 'c')
        argc = parse_unix_opts(argc, argv, parse_cat_unix_opt, &paged);
    if (argc < 0)
        return;
    if (argc < 2) {
        printf_P(PSTR("usage: %s <file> [file ...]\n"), argv[0]);
        return;
    }

    FIL fil;
    uint8_t buf[64];
    UINT count;
    uint8_t lines = 0, cols = 0;
    bool stopped = false;
    term_watch_ctrl_c(true);
    for (int i = 1; i < argc && !term_cancelled && !stopped; i++) {
        if (ffw_open(&fil, NULL, argv[i], FA_READ) != FR_OK)
            continue;
        /* stdout expands LF to CRLF. Skip the LF after a CR even
         * when the pair spans two reads. */
        bool after_cr = false;
        while (!term_cancelled && !stopped &&
               ffw_read(&fil, buf, sizeof buf, &count) == FR_OK && count) {
            for (UINT j = 0; j < count; j++) {
                uint8_t c = buf[j];
                if (c != '\n' || !after_cr) {
                    uint8_t out = c == '\r' ? '\n' : c;
                    putchar(out);
                    if (paged) {
                        if (out == '\n') {
                            cols = 0;
                            if (!term_page(&lines, screenheight)) {
                                stopped = true;
                                break;
                            }
                        } else if (out >= ' ' && out <= 0x7e && ++cols >= screenwidth) {
                            cols = 0;
                            if (!term_page(&lines, screenheight)) {
                                stopped = true;
                                break;
                            }
                        }
                    }
                }
                after_cr = c == '\r';
            }
        }
        ffw_close(&fil);
    }
    term_watch_ctrl_c(false);
}

typedef struct {
    bool overwrite;
#if FEAT_RECURSIVE
    bool recursive;
#endif
} copy_opts_t;

static bool parse_copy_dos_opt(const char* spec, void* ctx)
{
    copy_opts_t* opts = ctx;
    char c = tolower((unsigned char)spec[0]);
    if (spec[1] != '\0')
        return false;
    if (c == 'y') {
        opts->overwrite = true;
        return true;
    }
#if FEAT_RECURSIVE
    if (c == 's') {
        opts->recursive = true;
        return true;
    }
#endif
    return false;
}

static bool parse_cp_unix_opt(char flag, void* ctx)
{
    copy_opts_t* opts = ctx;
    if (flag == 'f') {
        opts->overwrite = true;
        return true;
    }
#if FEAT_RECURSIVE
    if (flag == 'r' || flag == 'R') {
        opts->recursive = true;
        return true;
    }
#endif
    return false;
}

void cli_copy(int argc, char* argv[])
{
    copy_opts_t opts = { 0 };
    argc = argv[0][1] == 'p'
        ? parse_unix_opts(argc, argv, parse_cp_unix_opt, &opts)
        : parse_dos_opts(argc, argv, parse_copy_dos_opt, &opts);
    if (argc < 0)
        return;
    if (argc < 3) {
        printf_P(PSTR("usage: %s <from> <to>\n"), argv[0]);
        return;
    }
#if FEAT_RECURSIVE
    if (opts.recursive) {
        term_watch_ctrl_c(true);
        for (int i = 1; i < argc - 1 && !term_cancelled; i++)
            ffw_copy_tree(argv[i], argv[argc - 1], opts.overwrite, &term_cancelled);
        term_watch_ctrl_c(false);
        return;
    }
#endif
    ffw_iterate(opts.overwrite ? ffw_copy_overwrite : ffw_copy, argc - 2, &argv[1], argv[argc - 1]);
}

void cli_ren(int argc, char* argv[])
{
    ffw_iterate(ffw_rename, argc - 2, &argv[1], argv[argc - 1]);
}

#if FEAT_RECURSIVE
static bool confirm_delete(const char* path)
{
    fputs_P(PSTR("delete "), stdout);
    ffw_print_path(path);
    fputs_P(PSTR(" and all contents? (y/N) "), stdout);
    int c = term_wait_key();
    if (c >= ' ' && c <= 0x7e)
        putchar(c);
    putchar('\n');
    return c == 'y' || c == 'Y';
}

static void run_deltree(int count, char* paths[], bool force, bool dir_only)
{
    for (int i = 0; i < count && !term_cancelled; i++) {
        FILINFO fno;
        FRESULT fr = f_stat(paths[i], &fno);
        if (fr != FR_OK) {
            printf_P(PSTR("error deleting '%s': %S\n"), paths[i], ffw_error(fr));
            continue;
        }
        if (dir_only && !(fno.fattrib & AM_DIR)) {
            printf_P(PSTR("error deleting '%s': not a directory\n"), paths[i]);
            continue;
        }
        if (!force && !confirm_delete(paths[i]))
            continue;
        term_watch_ctrl_c(true);
        ffw_deltree(paths[i], &term_cancelled);
        term_watch_ctrl_c(false);
    }
}

static bool parse_deltree_dos_opt(const char* spec, void* ctx)
{
#if FEAT_FORCE_DELETE
    if (tolower((unsigned char)spec[0]) == 'y' && spec[1] == '\0') {
        *(bool*)ctx = true;
        return true;
    }
#else
    (void)spec;
    (void)ctx;
#endif
    return false;
}

void cli_deltree(int argc, char* argv[])
{
    bool force = false;
    argc = parse_dos_opts(argc, argv, parse_deltree_dos_opt, &force);
    if (argc < 0)
        return;
    if (argc < 2) {
        puts_P(PSTR("usage: deltree <path>"));
        return;
    }
    run_deltree(argc - 1, &argv[1], force, true);
}
#endif

typedef struct {
    bool recursive;
    bool force;
} rm_opts_t;

static bool parse_rm_unix_opt(char flag, void* ctx)
{
    rm_opts_t* opts = ctx;
#if FEAT_RECURSIVE
    if (flag == 'r' || flag == 'R') {
        opts->recursive = true;
        return true;
    }
#endif
#if FEAT_FORCE_DELETE
    if (flag == 'f') {
        opts->force = true;
        return true;
    }
#endif
    (void)flag;
    (void)opts;
    return false;
}

void cli_del(int argc, char* argv[])
{
    if (argv[0][0] == 'r' && argv[0][1] == 'm' && argv[0][2] == '\0') {
        rm_opts_t opts = { false, false };
        argc = parse_unix_opts(argc, argv, parse_rm_unix_opt, &opts);
        if (argc < 0)
            return;
        if (argc < 2) {
            puts_P(PSTR("usage: rm <path>"));
            return;
        }
#if FEAT_RECURSIVE
        if (opts.recursive) {
            run_deltree(argc - 1, &argv[1], opts.force, false);
            return;
        }
#endif
        ffw_iterate(ffw_delete_file, argc - 1, &argv[1], NULL);
        return;
    }
    bool is_rmdir = argv[0][0] == 'r' && (argv[0][1] == 'd' || argv[0][2] == 'd');
    ffw_iterate(is_rmdir ? ffw_delete_dir : ffw_delete_file, argc - 1, &argv[1], NULL);
}

#if FEAT_VOL_LABEL
void cli_vol(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    char label[12];
    DWORD vsn = 0;
    if (ffw_getlabel(label, &vsn) != FR_OK)
        return;
    if (label[0])
        printf_P(PSTR("volume label: %s\n"), label);
    else
        puts_P(PSTR("volume has no label"));
    printf_P(PSTR("serial number: %04X-%04X\n"),
             (unsigned)(vsn >> 16), (unsigned)(vsn & 0xffff));
}

void cli_label(int argc, char* argv[])
{
    if (argc == 1) {
        cli_vol(argc, argv);
        return;
    }
    ffw_setlabel(strcmp_P(argv[1], PSTR("-")) == 0 ? "" : argv[1]);
}
#endif

typedef struct {
    BYTE attr;
    BYTE mask;
} attrib_ctx_t;

static FRESULT attrib_show(const TCHAR* path, const TCHAR* dummy, void* ctx)
{
    (void)dummy;
    (void)ctx;
    FILINFO fno;
    FRESULT fr = f_stat(path, &fno);
    if (fr != FR_OK) {
        printf_P(PSTR("error reading '%s': %S\n"), path, ffw_error(fr));
        return fr;
    }
    print_attrs(fno.fattrib);
    putchar(' ');
    ffw_print_path(path);
    putchar('\n');
    return FR_OK;
}

static FRESULT attrib_apply(const TCHAR* path, const TCHAR* dummy, void* ctx)
{
    (void)dummy;
    const attrib_ctx_t* mod = ctx;
    return ffw_chmod(path, mod->attr, mod->mask);
}

void cli_attrib(int argc, char* argv[])
{
    attrib_ctx_t mod = { 0, 0 };
    int i = 1;
    while (i < argc && (argv[i][0] == '+' || argv[i][0] == '-') && argv[i][1] != '\0') {
        const char* tok = argv[i];
        bool set = tok[0] == '+';
        for (const char* p = tok + 1; *p; p++) {
            BYTE bit;
            switch (tolower((unsigned char)*p)) {
            case 'r': bit = AM_RDO; break;
            case 'h': bit = AM_HID; break;
            case 's': bit = AM_SYS; break;
            case 'a': bit = AM_ARC; break;
            default:
                printf_P(PSTR("invalid attribute: %s\n"), tok);
                return;
            }
            mod.mask |= bit;
            if (set)
                mod.attr |= bit;
            else
                mod.attr &= (BYTE)~bit;
        }
        i++;
    }
    if (mod.mask == 0) {
        if (i == argc) {
            char star[] = "*";
            char* def[] = { star };
            ffw_iterate_ctx(attrib_show, NULL, 1, def, NULL);
        } else {
            ffw_iterate_ctx(attrib_show, NULL, argc - i, &argv[i], NULL);
        }
        return;
    }
    if (i == argc) {
        puts_P(PSTR("usage: attrib [+|-r|h|s|a ...] [path ...]"));
        return;
    }
    ffw_iterate_ctx(attrib_apply, &mod, argc - i, &argv[i], NULL);
}

void cli_chmod(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    puts_P(PSTR("use attrib"));
}

void cli_touch(int argc, char* argv[])
{
    for (int i = 1; i < argc; i++)
        ffw_touch(argv[i]);
}

void cli_df(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    uint32_t total_kib, free_kib;
    FRESULT fr = ffw_getfree(&total_kib, &free_kib);
    if (fr != FR_OK) {
        printf_P(PSTR("error reading free space: %S\n"), ffw_error(fr));
        return;
    }
    printf_P(PSTR("%lu KiB total, %lu KiB used, %lu KiB free\n"),
             (unsigned long)total_kib, (unsigned long)(total_kib - free_kib),
             (unsigned long)free_kib);
}

#if FEAT_INTEL_HEX
void cli_loadhex(int argc, char* argv[])
{
    FIL fil;         /* FAT handle used for path input. */
    FILE file;       /* stdio stream over the handle for the HEX parser. */
    ihex_res result; /* Byte count, address span and errors from the parser. */
    if (argc < 2) {
        puts_P(PSTR("loading from console; enter blank line to cancel"));
        load_ihex(stdin, &result);
    } else {
        printf_P(PSTR("loading from %s\n"), argv[1]);
        if (ffw_open(&fil, &file, argv[1], FA_READ) != FR_OK)
            return;
        load_ihex(&file, &result);
        ffw_close(&fil);
    }
    printf_P(PSTR("loaded %lu bytes total"), (unsigned long)result.total);
    if (result.total)
        printf_P(PSTR(" from %05lx-%05lx"), (unsigned long)result.min, (unsigned long)result.max);
    if (result.errors > 0)
        printf_P(PSTR(" with %u errors"), result.errors);
    putchar('\n');
}

void cli_savehex(int argc, char* argv[])
{
    FILE file;           /* stdio stream used for file output. */
    FIL fil;             /* FAT handle for the optional destination path. */
    uint32_t start, end; /* Inclusive bounds of the data to encode. */
    if (!parse_addr_range(argv[1], argv[2], UINT16_MAX, &start, &end))
        return;
    FILE* dest = stdout;
    if (argc == 4) {
        if (ffw_open(&fil, &file, argv[3], FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
            return;
        dest = &file;
    } else
        term_watch_ctrl_c(true);

    int result = save_ihex(start, end, dest);
    if (argc != 4)
        term_watch_ctrl_c(false);
    if (result == EOF)
        printf_P(PSTR("error writing file"));
    if (argc == 4)
        ffw_close(&fil);
}

#endif

/** Parse the common binary-load operands and stream the file to a device.
 * @param argc Number of command tokens including the command name.
 * @param argv Command name, destination address, source path, and optional
 * hexadecimal file offset and length.
 * @param mem_writefunc Writer for banked RAM, video RAM, or SST flash.
 */
static void loadbin_to(int argc, char* argv[], mem_writefunc_t mem_writefunc)
{
    /* start is the destination address. offset skips source bytes. len
     * limits bytes copied and zero selects the loader's default limit. */
    uint32_t start, offset = 0, len = 0;
    if (!parse_hex_err(argv[1], 0xfffffUL, &start) ||
        (argc >= 4 && !parse_hex_err(argv[3], UINT32_MAX, &offset)) ||
        (argc >= 5 && !parse_hex_err(argv[4], UINT32_MAX, &len)))
        return;
    mem_loadbin(mem_writefunc, argv[2], start, offset, len);
}

void cli_loadbin(int argc, char* argv[])
{
    loadbin_to(argc, argv, mem_write_banked);
}

#if FEAT_SST_FLASH
void cli_flash(int argc, char* argv[])
{
    if (mem_type != MEM_512K_ROM_RAM) {
        puts_P(PSTR("flash requires 512K ROM/RAM card"));
        return;
    }
    loadbin_to(argc, argv, sst_write);
}
#endif

#if FEAT_TMS9918
void cli_tmslbin(int argc, char* argv[])
{
    loadbin_to(argc, argv, tms_write);
}
#endif

void cli_savebin(int argc, char* argv[])
{
    (void)argc;
    uint32_t start, end; /* Inclusive source addresses in banked Z80 memory. */
    if (!parse_addr_range(argv[1], argv[2], 0xfffffUL, &start, &end))
        return;
    mem_savebin(mem_read_banked, argv[3], start, end - start + 1);
}

#if FEAT_ZMODEM || FEAT_XYMODEM
/** @brief Give Minicom time to reclaim the port after our final OO or ACK.
 * Start the prompt on a fresh line without consuming queued keystrokes.
 */
static NOINLINE void resume_terminal(void)
{
    _delay_ms(100);
    putchar('\n');
}
#endif

#if FEAT_ZMODEM
/** @brief Report transfer problems after releasing the console.
 * @param result Status returned by the ZMODEM sender or receiver.
 */
static void zmodem_status(int result)
{
    if (result == -2)
        puts_P(PSTR("ZMODEM needs sz -w 1024"));
    else if (result < 0)
        puts_P(PSTR("ZMODEM transfer failed"));
    else {
        if (result & ZM_TRUNCATED)
            puts_P(PSTR("Warning! Filename truncated to 8.3"));
        if (result & ZM_SKIPPED)
            puts_P(PSTR("ZMODEM skipped files"));
    }
}

void cli_rz(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    /* sz has already sent ZRQINIT. Keep the console quiet until ZFIN. */
    int result = zm_receive();
    if (result > 0)
        resume_terminal();
    zmodem_status(result);
}

void cli_sz(int argc, char* argv[])
{
    int result = zm_send(argc - 1, argv + 1);
    resume_terminal();
    zmodem_status(result);
}
#endif

#if FEAT_XYMODEM
void cli_rx(int argc, char* argv[])
{
    puts_P(PSTR("waiting for transfer to begin; press ^X twice to cancel"));
    xm_receive(argc - 1, &argv[1]);
    resume_terminal();
}

void cli_sx(int argc, char* argv[])
{
    (void)argc;
    FIL fil; /* Read-only source file for the XMODEM sender. */
    if (ffw_open(&fil, NULL, argv[1], FA_READ) == FR_OK) {
        puts_P(PSTR("beginning transmission; press ^X twice to cancel"));
        xm_transmit(&fil);
        ffw_close(&fil);
    }
}

#endif

#ifndef __AVR__
/* Host stdio cannot wrap a FatFs handle with avr-libc's fdev_setup_stream.
 * Match cli_readline's 255-byte limit, including a full line before CRLF. */
static int host_script_line(FIL* fil, char buf[MAXBUF])
{
    size_t len = 0;
    UINT count;
    for (;;) {
        char c;
        if (ffw_read(fil, &c, 1, &count) != FR_OK)
            return 0;
        if (!count || c == '\n')
            break;
        if (len < MAXBUF)
            buf[len] = c;
        len++;
    }
    if (len == MAXBUF && buf[len - 1] == '\r')
        len--;
    if (len >= MAXBUF) {
        puts_P(PSTR("command line is too long"));
        return -1;
    }
    if (count && len < MAXBUF - 1)
        buf[len++] = '\n';
    buf[len] = '\0';
    return len != 0;
}
#endif

enum {
    SCRIPT_ECHO_BIT = 0x01,
    SCRIPT_DEPTH_SHIFT = 1,
    SCRIPT_MAX_DEPTH = 4,
};

static uint8_t script_state;

void cli_echo(int argc, char* argv[])
{
    for (int i = 1; i < argc; i++) {
        if (i > 1)
            putchar(' ');
        fputs(argv[i], stdout);
    }
    if (argv[0][0] == 'p') {
        fflush(stdout);
        term_wait_key();
    }
    putchar('\n');
}

void cli_defecho(int argc, char* argv[])
{
    if (argc == 1) {
        printf_P(PSTR("default script echo is %S\n"),
                 (script_state & SCRIPT_ECHO_BIT) ? PSTR("on") : PSTR("off"));
        return;
    }
    if (strcasecmp_P(argv[1], PSTR("on")) == 0)
        script_state |= SCRIPT_ECHO_BIT;
    else if (strcasecmp_P(argv[1], PSTR("off")) == 0)
        script_state &= (uint8_t)~SCRIPT_ECHO_BIT;
    else
        puts_P(PSTR("usage: defecho [on|off]"));
}

void cli_rem(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
}

static char* skip_ws(char* p)
{
    while (*p == ' ' || *p == '\t')
        p++;
    return p;
}

static void strip_eol(char* buf)
{
    size_t len = strlen(buf);
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r'))
        buf[--len] = '\0';
}

static bool match_directive(char* line, PGM_P keyword, char** rest)
{
    size_t len = strlen_P(keyword);
    if (strncasecmp_P(line, keyword, len) != 0)
        return false;
    char next = line[len];
    if (next != '\0' && next != ' ' && next != '\t')
        return false;
    if (rest)
        *rest = skip_ws(line + len);
    return true;
}

static NOINLINE bool expand_script_line(char buf[MAXBUF], const char* script, int argc, char* argv[])
{
    char tmp[MAXBUF];
    size_t out = 0;
    for (const char* p = buf; *p; p++) {
        char c = *p;
        if ((c == '$' || c == '%') && p[1]) {
            char next = p[1];
            if (next == c) {
                p++;
            } else if (next >= '0' && next <= '9') {
                p++;
                int idx = next - '0';
                const char* val = (idx < argc && argv) ? argv[idx] : (idx == 0 ? script : "");
                size_t vlen = strlen(val);
                if (out + vlen >= MAXBUF) {
                    puts_P(PSTR("command line is too long"));
                    return false;
                }
                memcpy(tmp + out, val, vlen);
                out += vlen;
                continue;
            }
        }
        if (out + 1 >= MAXBUF) {
            puts_P(PSTR("command line is too long"));
            return false;
        }
        tmp[out++] = c;
    }
    tmp[out] = '\0';
    memcpy(buf, tmp, out + 1);
    return true;
}

#if FEAT_SCRIPT_FLOW
static bool is_label_line(const char* line)
{
    return line[0] == ':' && (isalpha((unsigned char)line[1]) || line[1] == '_');
}

typedef struct {
    char* ptr;
    size_t len;
} script_tok_t;

static script_tok_t next_script_tok(char** p)
{
    char* start = skip_ws(*p);
    char* end = start;
    while (*end && *end != ' ' && *end != '\t')
        end++;
    *p = end;
    return (script_tok_t){ start, (size_t)(end - start) };
}

static bool seek_script_label(FIL* fil, FILE* stream, const char* target, char buf[MAXBUF])
{
    if (*target == ':')
        target++;
    char want[32];
    size_t wlen = 0;
    while (target[wlen] && target[wlen] != ' ' && target[wlen] != '\t' && wlen + 1 < sizeof want) {
        want[wlen] = target[wlen];
        wlen++;
    }
    want[wlen] = '\0';
    if (!wlen) {
        puts_P(PSTR("usage: goto <label>"));
        return false;
    }
    if (f_lseek(fil, 0) != FR_OK)
        return false;
#ifdef __AVR__
    clearerr(stream);
#else
    (void)stream;
#endif
    bool found = false;
    term_watch_ctrl_c(true);
    while (!term_cancelled) {
        int result;
#ifdef __AVR__
        result = cli_readline(stream, buf, MAXBUF);
#else
        result = host_script_line(fil, buf);
#endif
        if (result == 0)
            break;
        if (result < 0)
            continue;
        strip_eol(buf);
        char* p = skip_ws(buf);
        if (!is_label_line(p))
            continue;
        p++;
        size_t llen = 0;
        while (p[llen] && p[llen] != ' ' && p[llen] != '\t')
            llen++;
        if (llen == wlen && strncasecmp(p, want, wlen) == 0) {
            found = true;
            break;
        }
    }
    term_watch_ctrl_c(false);
    if (!found && !term_cancelled)
        printf_P(PSTR("label not found: %s\n"), want);
    return found;
}

static bool eval_script_if(char* args, char** tail)
{
    bool negate = false;
    script_tok_t tok = next_script_tok(&args);
    if (tok.len == 3 && strncasecmp_P(tok.ptr, PSTR("not"), 3) == 0) {
        negate = true;
        tok = next_script_tok(&args);
    }
    bool cond = false;
    if (tok.len == 5 && strncasecmp_P(tok.ptr, PSTR("exist"), 5) == 0) {
        script_tok_t path = next_script_tok(&args);
        if (!path.len) {
            puts_P(PSTR("usage: if [not] exist <path> <cmd>"));
            return false;
        }
        char saved = path.ptr[path.len];
        path.ptr[path.len] = '\0';
        cond = f_stat(path.ptr, NULL) == FR_OK;
        path.ptr[path.len] = saved;
    } else {
        script_tok_t op = next_script_tok(&args);
        script_tok_t rhs = next_script_tok(&args);
        bool eq = op.len == 2 && op.ptr[0] == '=' && op.ptr[1] == '=';
        bool ne = op.len == 2 && op.ptr[0] == '!' && op.ptr[1] == '=';
        if (!tok.len || (!eq && !ne) || !rhs.len) {
            puts_P(PSTR("usage: if [not] <a> ==|!= <b> <cmd>"));
            return false;
        }
        bool match = tok.len == rhs.len && strncasecmp(tok.ptr, rhs.ptr, tok.len) == 0;
        cond = eq ? match : !match;
    }
    if (negate)
        cond = !cond;
    if (!cond)
        return false;
    *tail = skip_ws(args);
    return **tail != '\0';
}
#endif

void cli_exec(const char* filename, int argc, char* argv[])
{
    FIL fil;          /* FAT handle for this script's lifetime. */
    char buf[MAXBUF]; /* Current command text, overwritten by dispatch. */
    if (strcasecmp_P(filename, PSTR(AUTOEXEC)) == 0 && f_stat(filename, NULL) == FR_NO_FILE)
        return;
    if ((script_state >> SCRIPT_DEPTH_SHIFT) >= SCRIPT_MAX_DEPTH) {
        puts_P(PSTR("script nesting too deep"));
        return;
    }
#ifdef __AVR__
    FILE file;        /* Line-input stream over the FAT handle. */
    FILE* stream = &file;
#else
    FILE* stream = NULL;
#endif
    if (ffw_open(&fil, stream, filename, FA_READ) != FR_OK)
        return;

    script_state += 1 << SCRIPT_DEPTH_SHIFT;
    bool echo = (script_state & SCRIPT_ECHO_BIT) != 0;
    bool done = false;
    int result; /* Distinguish a valid line, overlong line and end of input. */
#ifdef __AVR__
    while (!done && !term_cancelled && (result = cli_readline(stream, buf, sizeof buf)) != 0) {
#else
    while (!done && !term_cancelled && (result = host_script_line(&fil, buf)) != 0) {
#endif
        if (result < 0)
            continue;
        strip_eol(buf);
        char* raw = skip_ws(buf);
        if (*raw == '\0' || *raw == ';')
            continue;
        if (!expand_script_line(buf, filename, argc, argv))
            continue;
        char* line = skip_ws(buf);
        if (*line == '\0' || *line == ';')
            continue;
#if FEAT_SCRIPT_FLOW
        if (is_label_line(line))
            continue;
#endif
        char* rest;
        if (match_directive(line, PSTR("echo_on"), &rest) && *rest == '\0') {
            echo = true;
            continue;
        }
        if (match_directive(line, PSTR("echo_off"), &rest) && *rest == '\0') {
            echo = false;
            continue;
        }
        if (echo) {
            ffw_print_path(filename);
            putchar('>');
            puts(line);
        }
        bool consumed = false;
#if FEAT_SCRIPT_FLOW
        for (;;) {
            if (match_directive(line, PSTR("if"), &rest)) {
                char* next_line;
                if (!eval_script_if(rest, &next_line)) {
                    consumed = true;
                    break;
                }
                line = next_line;
                continue;
            }
            if (match_directive(line, PSTR("echo_on"), &rest) && *rest == '\0') {
                echo = true;
                consumed = true;
            } else if (match_directive(line, PSTR("echo_off"), &rest) && *rest == '\0') {
                echo = false;
                consumed = true;
            } else if (match_directive(line, PSTR("goto"), &rest)) {
                if (!seek_script_label(&fil, stream, rest, buf))
                    done = true;
                consumed = true;
            } else if ((match_directive(line, PSTR("exit"), &rest) ||
                        match_directive(line, PSTR("return"), &rest)) && *rest == '\0') {
                done = true;
                consumed = true;
            }
            break;
        }
#endif
        if (!consumed)
            cli_dispatch(line);
    }
    ffw_close(&fil);
    script_state -= 1 << SCRIPT_DEPTH_SHIFT;
}
