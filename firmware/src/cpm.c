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
 * @file cpm.c CP/M-related commands
 */

#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ff.h"

#include "bdos.h"
#include "cpnet.h"
#include "floppy.h"
#include "acia.h"

#include "memory.h"
#include "memstream.h"
#include "z80.h"

#include "ffwrap.h"
#include "harvard.h"
#include "strutil.h"

#include "z80ctrl.h"

/**
 * Boot from a disk
 */
void cli_boot(int argc, char* argv[])
{
    if (argc == 2 && !floppy_mount(0, argv[1]))
        return;
    if (floppy_bootload()) {
        z80_reset(0);
        z80_run();
    }
}

/**
 * Load and run a RomWBW ROM image
 */
void cli_romwbw(int argc, char* argv[])
{
    char default_rom[20];
    char* rom;
    if (argc >= 2) {
        rom = argv[1];
    } else {
        strcpy_P(default_rom, PSTR("/romwbw/romwbw.rom"));
        rom = default_rom;
    }
    if (mem_loadbin(mem_write_banked, rom, 0, 0, 0) != UINT32_MAX) {
        z80_reset(0);
        z80_run();
    }
}

/**
 * Attach a virtual UART to a physical one
 */
void cli_attach(int argc, char* argv[])
{
    (void)argc;
    uint32_t port;
    int8_t dir = find_pgm_string(argv[2], PSTR("write\0read\0"), 2);
    if (!parse_dec(argv[1], 1, &port) || dir < 0) {
        printf_P(PSTR("usage: attach [0|1] [read|write] [uart0|uart1|filename]\n"));
        return;
    }
    int8_t uart_idx = find_pgm_string(argv[3], PSTR("uart0\0uart1\0"), 2);
    uint8_t mode = uart_idx >= 0 ? (uint8_t)uart_idx : ACIA_FILE;
    char* filename = uart_idx >= 0 ? NULL : argv[3];
    acia_attach(port, dir, mode, filename);
}

/**
 * Mount a disk image
 */
void cli_mount(int argc, char* argv[])
{
    (void)argc;
    uint32_t drv;
    if (!parse_dec_err(argv[1], UINT8_MAX, &drv))
        return;
    floppy_mount(drv, argv[2]);
}

/**
 * Unmount a disk image
 */
void cli_unmount(int argc, char* argv[])
{
    (void)argc;
    uint32_t drv;
    if (!parse_dec_err(argv[1], UINT8_MAX, &drv))
        return;
    floppy_unmount(drv);
}

/**
 * Enable/disable BDOS debug messages
 */
void cli_bdosdbg(int argc, char* argv[])
{
    if (argc == 2) {
        int8_t mode = find_pgm_string(argv[1], PSTR("off\0on\0"), 2);
        if (mode >= 0)
            bdos_debug = mode;
    }
    printf_P(PSTR("bdos debug is %S\n"), bdos_debug ? PSTR("enabled") : PSTR("disabled"));
}

static bool parse_net_drive(const char* arg, uint8_t* out_drv)
{
    if (arg == NULL || arg[0] == '\0')
        return false;
    if (arg[1] == '\0' || (arg[1] == ':' && arg[2] == '\0')) {
        char c = (char)tolower((unsigned char)arg[0]);
        if (c >= 'a' && c <= 'h') {
            *out_drv = (uint8_t)(c - 'a');
            return true;
        }
        if (arg[1] == '\0' && c >= '0' && c <= '7') {
            *out_drv = (uint8_t)(c - '0');
            return true;
        }
    }
    return false;
}

void cli_netmount(int argc, char* argv[])
{
    if (argc == 1) {
        cpnet_list_mounts();
        return;
    }
    uint8_t drv = 0;
    if (argc == 2) {
        if (parse_net_drive(argv[1], &drv))
            cpnet_mount(drv, ".");
        else
            cpnet_mount(0, argv[1]);
        return;
    }
    if (!parse_net_drive(argv[1], &drv)) {
        printf_P(PSTR("usage: netmount [drive] [directory]\n"));
        return;
    }
    cpnet_mount(drv, argv[2]);
}

void cli_netunmount(int argc, char* argv[])
{
    (void)argc;
    if (strcasecmp_P(argv[1], PSTR("all")) == 0) {
        cpnet_unmount_all();
        return;
    }
    uint8_t drv = 0;
    if (!parse_net_drive(argv[1], &drv)) {
        printf_P(PSTR("usage: netunmount <drive|all>\n"));
        return;
    }
    cpnet_unmount(drv);
}

void cli_netdbg(int argc, char* argv[])
{
    if (argc == 2) {
        int8_t mode = find_pgm_string(argv[1], PSTR("off\0on\0"), 2);
        if (mode >= 0)
            cpnet_debug = mode;
    }
    printf_P(PSTR("cpnet debug is %S\n"), cpnet_debug ? PSTR("enabled") : PSTR("disabled"));
}

static uint32_t load_cpm_image(const char* name, uint32_t first_address, uint32_t end_address, bool address_header)
{
    FIL file;
    if (f_open(&file, name, FA_READ) != FR_OK)
        return UINT32_MAX;

    uint8_t buf[128];
    UINT bytes;
    uint32_t start = first_address;
    uint32_t length = f_size(&file);
    bool valid = true;
    if (address_header) {
        valid = length > 2 && f_read(&file, buf, 2, &bytes) == FR_OK && bytes == 2;
        if (valid) {
            start = buf[0] | ((uint16_t)buf[1] << 8);
            length -= 2;
        }
    }
    valid = valid && start >= first_address && start < end_address &&
        length > 0 && length <= end_address - start;

    if (valid)
        valid = mem_stream_from_file(&file, mem_write_banked, start, length, buf, sizeof buf, true, false, NULL) == FR_OK;
    FRESULT closed = f_close(&file);
    return valid && closed == FR_OK ? start : UINT32_MAX;
}

/**
 * Run a CP/M .COM file
 */
uint8_t cli_runcom(int argc, char* argv[])
{
    char filename[MAXBUF];
    if (!filename_with_suffix(filename, sizeof filename, argv[0], PSTR(".com")))
        return 0;
    FILINFO program;
    if (f_stat(filename, &program) == FR_OK && !(program.fattrib & AM_DIR)) {
        char tail[BDOS_COMMAND_TAIL_SIZE];
        if (!bdos_build_command_tail(argc, argv, tail)) {
            printf_P(PSTR("CP/M command tail is too long\n"));
            return 1;
        }
        if (program.fsize == 0 || program.fsize > 0xff00UL) {
            printf_P(PSTR("COM file has an invalid size\n"));
            return 1;
        }
        // Look for BDOS runtime file in current directory then root directory
        const char* runtime = NULL;
        if (f_stat("bdos.bin", NULL) == FR_OK) {
            runtime = "bdos.bin";
        } else if (f_stat("/bdos.bin", NULL) == FR_OK) {
            runtime = "/bdos.bin";
        }
        uint32_t start = 0x100;
        uint32_t program_end = 0x10000UL;
        if (runtime != NULL) {
            start = load_cpm_image(runtime, 0x100 + program.fsize, program_end, true);
            if (start == UINT32_MAX) {
                printf_P(PSTR("BDOS runtime is unreadable or outside its memory range\n"));
                return 1;
            }
            program_end = start;
        } else {
            printf_P(PSTR("warning: bdos.bin not found in current or root directory.\n"));
        }
        if (load_cpm_image(filename, 0x100, program_end, false) == UINT32_MAX) {
            printf_P(PSTR("cannot load COM program\n"));
            return 1;
        }
        bdos_init(argc, argv, tail);
        z80_reset(start);
        z80_run();
        putchar('\n');
        return 1;
    } else {
        return 0;
    }
}
