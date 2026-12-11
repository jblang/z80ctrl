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
 * @brief Monitor commands for disk mounts, CP/NET, and CP/M or RomWBW launch.
 *
 * The launch paths prepare different guest environments.
 *
 * | Entry point | Preparation |
 * | --- | --- |
 * | cli_boot() | Boot the Altair/SIMH image mounted in unit 0 |
 * | cli_romwbw() | Load the ROM image at address zero |
 * | cli_runcom() | Load a CP/M program at 0100h and prepare its command tail and FCBs |
 *
 * The standalone CP/M path looks for bdos.bin in the current directory
 * and SD root. When present, it loads the stub above the program and starts
 * at the stub's encoded entry point.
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
#include "diskimg.h"
#include "floppy.h"
#include "acia.h"

#include "memory.h"
#include "memstream.h"
#include "z80.h"

#include "ffwrap.h"
#include "harvard.h"
#include "strutil.h"

#include "z80ctrl.h"

void cli_boot(int argc, char* argv[])
{
    if (argc == 2 && !floppy_mount(0, argv[1]))
        return;
    if (floppy_bootload()) {
        z80_reset(0);
        z80_run();
    }
}

void cli_romwbw(int argc, char* argv[])
{
    char default_rom[20]; /* RAM copy of the default path stored in AVR flash. */
    char* rom;             /* Chosen path, from argv or the default buffer. */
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

void cli_attach(int argc, char* argv[])
{
    (void)argc;
    uint32_t port; /* Decimal ACIA interface number. */
    /* The lookup index is the ACIA output (0) or input (1) selector. */
    int8_t dir = find_pgm_string(argv[2], PSTR("write\0read\0"), 2);
    if (!parse_dec(argv[1], 1, &port) || dir < 0) {
        printf_P(PSTR("usage: attach [0|1] [read|write] [uart0|uart1|filename]\n"));
        return;
    }
    /* A UART match supplies the backend unit. Otherwise mode selects FAT
     * file access and filename points to the supplied path. */
    int8_t uart_idx = find_pgm_string(argv[3], PSTR("uart0\0uart1\0"), 2);
    uint8_t mode = uart_idx >= 0 ? (uint8_t)uart_idx : ACIA_FILE;
    char* filename = uart_idx >= 0 ? NULL : argv[3];
    acia_attach(port, dir, mode, filename);
}

/** @brief Parse a monitor drive designator.
 * @param arg NUL-terminated drive letter A–H with an optional colon, or digit 0–7.
 * @return Zero-based drive number, or -1 if the argument is not a drive.
 */
static int8_t parse_drive(const char* arg)
{
    char c = toupper((unsigned char)arg[0]);
    if (c >= 'A' && c <= 'H' && (!arg[1] || (arg[1] == ':' && !arg[2])))
        return c - 'A';
    if (c >= '0' && c <= '7' && !arg[1])
        return c - '0';
    return -1;
}

/** @brief Parse an image drive and report invalid input on the monitor console.
 * @param arg NUL-terminated drive designator or legacy decimal unit number.
 * @return Zero-based image drive number, or -1 on invalid input.
 */
static int8_t image_drive(const char* arg)
{
    int8_t drive = parse_drive(arg);
    if (drive < 0) {
        /* Existing image scripts may use decimal spellings such as 01. */
        uint32_t number;
        if (parse_dec(arg, DISKIMG_NUM_DRIVES - 1, &number))
            return number;
        printf_P(PSTR("drive must be A-H or 0-7\n"));
    }
    return drive;
}

void cli_mount(int argc, char* argv[])
{
    if (argc == 1) {
        bool any = false;
        for (uint8_t i = 0; i < DISKIMG_NUM_DRIVES; ++i) {
            const diskimg_slot_t* slot = diskimg_get(i);
            if (!slot->mounted)
                continue;
            char name[13];
            if (f_getshortname(&slot->fp, name) != FR_OK)
                strcpy_P(name, PSTR("?"));
            printf_P(PSTR("%c: %s (%S)\n"), 'A' + i, name,
                     slot->readonly ? PSTR("R/O") : PSTR("R/W"));
            any = true;
        }
        if (!any)
            printf_P(PSTR("no disk images mounted\n"));
        return;
    }
    if (argc != 3) {
        printf_P(PSTR("usage: mount [drive filename]\n"));
        return;
    }
    int8_t drive = image_drive(argv[1]);
    if (drive >= 0)
        floppy_mount(drive, argv[2]);
}

void cli_unmount(int argc, char* argv[])
{
    (void)argc;
    int8_t drive = image_drive(argv[1]);
    if (drive >= 0)
        floppy_unmount(drive);
}

#if DEBUG_BDOS
void cli_bdosdbg(int argc, char* argv[])
{
    if (argc == 2) {
        int8_t mode = find_pgm_string(argv[1], PSTR("off\0on\0"), 2); /* Off, on, or invalid. */
        if (mode >= 0)
            bdos_debug = mode;
    }
    printf_P(PSTR("bdos debug is %S\n"), bdos_debug ? PSTR("enabled") : PSTR("disabled"));
}
#endif

void cli_share(int argc, char* argv[])
{
    if (argc == 1) {
        cpnet_list_mounts();
        return;
    }
    int8_t drv = parse_drive(argv[1]);
    if (argc == 2) {
        if (drv >= 0)
            cpnet_mount(drv, ".", false);
        else
            cpnet_mount(0, argv[1], false);
        return;
    }
    if (drv < 0 || (argc == 4 && strcasecmp_P(argv[3], PSTR("ro")) != 0)) {
        printf_P(PSTR("usage: share [drive] [directory] [ro]\n"));
        return;
    }
    cpnet_mount(drv, argv[2], argc == 4);
}

void cli_netunmount(int argc, char* argv[])
{
    (void)argc;
    if (strcasecmp_P(argv[1], PSTR("all")) == 0) {
        cpnet_unmount_all();
        return;
    }
    int8_t drv = parse_drive(argv[1]);
    if (drv < 0) {
        printf_P(PSTR("usage: netunmount <drive|all>\n"));
        return;
    }
    cpnet_unmount(drv);
}

#if DEBUG_CPNET
void cli_netdbg(int argc, char* argv[])
{
    if (argc == 2) {
        int8_t mode = find_pgm_string(argv[1], PSTR("off\0on\0"), 2); /* Off, on, or invalid. */
        if (mode >= 0)
            cpnet_debug = mode;
    }
    printf_P(PSTR("cpnet debug is %S\n"), cpnet_debug ? PSTR("enabled") : PSTR("disabled"));
}
#endif

/** Load an entire CP/M image into its allowed region of banked Z80 memory.
 * @param name Image path on FAT.
 * @param first_address First permitted address, also used for a headerless image.
 * @param end_address Exclusive upper address bound.
 * @param address_header Read a two-byte little-endian start address before the payload.
 * @return Load address on success or UINT32_MAX on failure. A transfer or
 * close failure can leave data already written to Z80 memory.
 */
static uint32_t load_cpm_image(const char* name, uint32_t first_address, uint32_t end_address, bool address_header)
{
    FIL file; /* Input opened and closed by this helper. */
    if (f_open(&file, name, FA_READ) != FR_OK)
        return UINT32_MAX;

    uint8_t buf[128];              /* Address header and subsequent transfer scratch. */
    UINT bytes;                    /* Actual bytes received for the address header. */
    uint32_t start = first_address; /* Effective payload start address. */
    uint32_t length = f_size(&file); /* Payload length after subtracting any header. */
    bool valid = true;              /* Header, range and complete transfer checks. */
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
    FRESULT closed = f_close(&file); /* Close status contributes to overall success. */
    return valid && closed == FR_OK ? start : UINT32_MAX;
}

uint8_t cli_runcom(int argc, char* argv[])
{
    char filename[MAXBUF]; /* Candidate path with the .com extension. */
    if (!filename_with_suffix(filename, sizeof filename, argv[0], PSTR(".com")))
        return 0;
    FILINFO program; /* File attributes and byte length from the initial lookup. */
    if (f_stat(filename, &program) == FR_OK && !(program.fattrib & AM_DIR)) {
        char tail[BDOS_COMMAND_TAIL_SIZE]; /* Encoded CP/M command tail installed by bdos_init(). */
        if (!bdos_build_command_tail(argc, argv, tail)) {
            printf_P(PSTR("CP/M command tail is too long\n"));
            return 1;
        }
        if (program.fsize == 0 || program.fsize > 0xff00UL) {
            printf_P(PSTR("COM file has an invalid size\n"));
            return 1;
        }
        /* runtime is the first BDOS path found, using current directory before root. */
        const char* runtime = NULL;
        if (f_stat("bdos.bin", NULL) == FR_OK) {
            runtime = "bdos.bin";
        } else if (f_stat("/bdos.bin", NULL) == FR_OK) {
            runtime = "/bdos.bin";
        }
        uint32_t start = 0x100;            /* Reset destination, redirected to the runtime if loaded. */
        uint32_t program_end = 0x10000UL;  /* Exclusive COM limit, lowered to protect the runtime. */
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
