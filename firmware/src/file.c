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

void cli_dir(int argc, char* argv[])
{
    FILINFO finfo;                            /* Current matching directory entry. */
    DIR dir;                                  /* FatFs search cursor. */
    char buf[14];                             /* 8.3 name, optional slash and NUL. */
    char* dirname = argc == 1 ? "." : argv[1]; /* Path or pattern to resolve. */

    FRESULT fr = f_findfirst(&dir, &finfo, dirname, "*"); /* Search result or error. */
    if (argc > 1 && (fr == FR_NO_PATH || fr == FR_INVALID_NAME)) {
        const char* parent; /* Parent directory, or NULL for a bare pattern. */
        const char* pattern = ffw_splitpath(dirname, &parent); /* Final path component. */
        fr = f_findfirst(&dir, &finfo, parent ? parent : ".", pattern);
    }
    if (fr != FR_OK) {
        printf_P(PSTR("error opening directory: %S\n"), ffw_error(fr));
        return;
    }

    uint8_t maxcnt = screenwidth / 13; /* Number of entry columns per row. */
    UINT cnt = 0;                      /* Entries printed, across all rows. */
    term_watch_ctrl_c(true);
    while (fr == FR_OK && finfo.fname[0] && !term_cancelled) {
        if (cnt % maxcnt == 0 && cnt != 0)
            putchar('\n');
        strcpy(buf, finfo.fname);
        if (finfo.fattrib & AM_DIR)
            strcat(buf, "\\");
        printf_P(PSTR("%-13s"), buf);
        cnt++;
        fr = f_findnext(&dir, &finfo);
    }
    term_watch_ctrl_c(false);
    f_closedir(&dir);
    if (term_cancelled)
        return;
    if (fr != FR_OK)
        printf_P(PSTR("\nerror reading directory: %S\n"), ffw_error(fr));
    else if (cnt)
        printf_P(PSTR("\n%u item(s)\n"), cnt);
    else
        puts_P(PSTR("file not found"));
}

void cli_type(int argc, char* argv[])
{
    FIL fil;
    uint8_t buf[64];
    UINT count;
    term_watch_ctrl_c(true);
    for (int i = 1; i < argc && !term_cancelled; i++) {
        if (ffw_open(&fil, NULL, argv[i], FA_READ) != FR_OK)
            continue;
        /* stdout expands LF to CRLF. Skip the LF after a CR even
         * when the pair spans two reads. */
        bool after_cr = false;
        while (!term_cancelled && ffw_read(&fil, buf, sizeof buf, &count) == FR_OK && count) {
            for (UINT j = 0; j < count; j++) {
                uint8_t c = buf[j];
                if (c != '\n' || !after_cr)
                    putchar(c == '\r' ? '\n' : c);
                after_cr = c == '\r';
            }
        }
        ffw_close(&fil);
    }
    term_watch_ctrl_c(false);
}

void cli_copy(int argc, char* argv[])
{
    ffw_iterate(ffw_copy, argc - 2, &argv[1], argv[argc - 1]);
}

void cli_ren(int argc, char* argv[])
{
    ffw_iterate(ffw_rename, argc - 2, &argv[1], argv[argc - 1]);
}

void cli_del(int argc, char* argv[])
{
    ffw_iterate(ffw_delete, argc - 1, &argv[1], NULL);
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

void cli_exec(char* filename)
{
    FIL fil;          /* FAT handle for this script's lifetime. */
    char buf[MAXBUF]; /* Current command text, overwritten by dispatch. */
    if (strcasecmp_P(filename, PSTR(AUTOEXEC)) == 0 && f_stat(filename, NULL) == FR_NO_FILE)
        return;
#ifdef __AVR__
    FILE file;        /* Line-input stream over the FAT handle. */
    FILE* stream = &file;
#else
    FILE* stream = NULL;
#endif
    if (ffw_open(&fil, stream, filename, FA_READ) == FR_OK) {
        int result; /* Distinguish a valid line, overlong line and end of input. */
#ifdef __AVR__
        while (!term_cancelled && (result = cli_readline(stream, buf, sizeof buf)) != 0) {
#else
        while (!term_cancelled && (result = host_script_line(&fil, buf)) != 0) {
#endif
            if (result < 0)
                continue;
            if (buf[0] == '\0')
                break;
            ffw_print_path(filename);
            putchar('>');
            fputs(buf, stdout);
            cli_dispatch(buf);
        }
        ffw_close(&fil);
    }
}
