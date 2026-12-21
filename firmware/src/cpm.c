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
 * | cli_boot() | Boot the AltairZ80 or original Altair image mounted in unit 0 |
 * | cli_romwbw() | Load the ROM image at address zero |
 * | cli_runcom() | Load a CP/M program at 0100h and prepare its command tail and FCBs |
 *
 * The standalone CP/M path looks for zsdos.bin in the current directory
 * and SD root. It loads the matching ZSDOS runtime above the program and
 * starts at the entry point in the runtime header.
 */

#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ff.h"

#include "bdos.h"
#include "dma.h"
#include "cpnet.h"
#include "diskimg.h"
#include "floppy.h"
#include "acia.h"

#include "memory.h"
#include "memstream.h"
#include "z80.h"

#include "ffwrap.h"
#include "compiler.h"
#include "harvard.h"
#include "strutil.h"

#include "z80ctrl.h"

#if FEAT_SIMH_FLOPPY
void cli_boot(int argc, char* argv[])
{
    if (argc == 2 && !floppy_mount(0, argv[1]))
        return;
    if (floppy_bootload()) {
        z80_reset(0);
        z80_run();
    }
}
#endif

#if FEAT_ROMWBW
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
    diskimg_init();
    /* HBIOS assumes every successful transfer on HDSK0/1 is 512 bytes. */
    for (uint8_t unit = 1; unit <= 2; ++unit) {
        const diskimg_slot_t* slot = diskimg_get(unit);
        bool compatible = slot->format == DISKIMG_FMT_RAW512_HD;
#if FEAT_SIMH_HDSK_ALTAIR
        compatible = compatible && !slot->hdsk_simh;
#endif
        if (slot->mounted && !compatible) {
            printf_P(PSTR("romwbw requires a 512-byte hard disk or an empty slot at %c:\n"), 'A' + unit);
            return;
        }
    }
    if (mem_loadbin(mem_write_banked, rom, 0, 0, 0) != UINT32_MAX) {
        z80_reset(0);
        z80_run();
    }
}
#endif

/** @brief Packed ACIA direction names for @ref cli_attach. */
static const char attach_dirs[] PROGMEM = "w\0r\0rw\0";
/** @brief Packed ACIA target names for @ref cli_attach. */
static const char attach_targets[] PROGMEM = "none\0uart0\0uart1\0";

void cli_attach(int argc, char* argv[])
{
    if (argc == 1) {
        acia_list();
        return;
    }
    uint32_t port;
    if (argc == 4 && parse_dec(argv[1], ACIA_COUNT - 1, &port)) {
        int8_t dir = find_pgm_string(argv[2], attach_dirs, 3);
        int8_t target = find_pgm_string(argv[3], attach_targets, 3);
        if (dir >= 0 && (dir != 2 || target >= 0)) {
            uint8_t mode = target < 0 ? ACIA_FILE : target;
            if (dir != ACIA_INPUT && !acia_attach(port, ACIA_OUTPUT, mode, argv[3]))
                return;
            if (dir != ACIA_OUTPUT)
                acia_attach(port, ACIA_INPUT, mode, argv[3]);
            return;
        }
    }
    puts_P(PSTR("usage: attach [0-3 r|w|rw uart0|uart1|none|file]"));
}

#if FEAT_DISK_IMAGES || FEAT_CPM_FAT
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
#endif

#if FEAT_DISK_IMAGES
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
        puts_P(PSTR("drive must be A-H or 0-7"));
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
#if FEAT_SIMH_HDSK_ALTAIR
            if (slot->hdsk_simh) {
                printf_P(PSTR("%c: %s (%S) HDSK SIMH\n"), 'A' + i, name,
                         slot->readonly ? PSTR("R/O") : PSTR("R/W"));
            } else
#endif
            printf_P(PSTR("%c: %s (%S)\n"), 'A' + i, name,
                     slot->readonly ? PSTR("R/O") : PSTR("R/W"));
            any = true;
        }
        if (!any)
            puts_P(PSTR("no disk images mounted"));
        return;
    }
    if (argc != 3
#if FEAT_SIMH_HDSK_ALTAIR
        && argc != 4
#endif
       ) {
#if FEAT_SIMH_HDSK_ALTAIR
        puts_P(PSTR("usage: mount [drive filename [simh]]"));
#else
        puts_P(PSTR("usage: mount [drive filename]"));
#endif
        return;
    }
    int8_t drive = image_drive(argv[1]);
    if (drive < 0)
        return;
#if FEAT_SIMH_HDSK_ALTAIR
    if (argc == 4) {
        if (!strcasecmp_P(argv[3], PSTR("simh")))
            diskimg_mount(drive, argv[2], DISKIMG_MNT_SIMH);
        else
            puts_P(PSTR("HDSK geometry must be simh"));
        return;
    }
#endif
#if FEAT_SIMH_FLOPPY
    floppy_mount(drive, argv[2]);
#else
    diskimg_mount(drive, argv[2], 0);
#endif
}

void cli_unmount(int argc, char* argv[])
{
    (void)argc;
    int8_t drive = image_drive(argv[1]);
    if (drive < 0)
        return;
#if FEAT_SIMH_FLOPPY
    floppy_unmount(drive);
#else
    diskimg_unmount(drive);
#endif
}
#endif

#if FEAT_BDOS_FAT
#if FEAT_BDOS_FAT_PATH
/** @brief Absolute FAT directories in utility search order. */
static char utility_dirs[BDOS_PATH_COUNT][CPMFS_ROOT_MAX];
/** @brief Number of directories configured by the monitor's path command. */
static uint8_t utility_count;

const char* bdos_path(uint8_t index)
{
    return index < utility_count ? utility_dirs[index] : NULL;
}

/** @brief Canonicalize an absolute FAT 8.3 directory path in place.
 * @param[in,out] path NUL-terminated path in the mutable command line.
 * @return True if normalized within CPMFS_ROOT_MAX bytes. Discard the path on failure.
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
        char canonical[13];
        uint8_t name[11];
        if (!fcb_short_name(part, name, canonical))
            return false;
        size_t len = strlen(canonical);
        if (used > 1)
            path[used++] = '/';
        if (used + len >= CPMFS_ROOT_MAX)
            return false;
        memcpy(path + used, canonical, len);
        used += len;
    }
    path[used] = 0;
    return true;
}

void cli_path(int argc, char* argv[])
{
    if (argc == 1) {
        for (uint8_t i = 0; i < utility_count; ++i) {
            if (i)
                putchar(';');
            fputs(utility_dirs[i], stdout);
        }
        if (!utility_count)
            putchar(';');
        putchar('\n');
        return;
    }

    /* Validate the whole replacement before changing the active path. */
    char* dirs[BDOS_PATH_COUNT];
    uint8_t count = 0;
    char* next = argv[1];
    char* dir;
    while ((dir = strsep_P(&next, PSTR(";"))) != NULL) {
        if (!*dir)
            continue;
        if (count == BDOS_PATH_COUNT || !normalize_directory(dir)) {
            puts_P(PSTR("invalid CP/M search path"));
            return;
        }
        dirs[count++] = dir;
    }
    for (uint8_t i = 0; i < count; ++i)
        strcpy(utility_dirs[i], dirs[i]);
    utility_count = count;
}

#else
const char* bdos_path(uint8_t index)
{
    (void)index;
    return NULL;
}
#endif

#if FEAT_BDOS_FAT_INITIAL_USER
void cli_cpmuser(int argc, char* argv[])
{
    if (argc == 2) {
        uint32_t user;
        if (!parse_uint(argv[1], 10, 31, &user)) {
            puts_P(PSTR("usage: cpmuser [0-31]"));
            return;
        }
        bdos_initial_user = user;
    }
    printf_P(PSTR("CP/M user %u\n"), bdos_initial_user);
}

#endif
#endif

#if FEAT_DEBUG_BDOS
/** @brief Packed mode names for @ref cli_bdosdbg. */
static const char bdosdbg_modes[] PROGMEM = "off\0on\0";

void cli_bdosdbg(int argc, char* argv[])
{
    if (argc == 2) {
        int8_t mode = find_pgm_string(argv[1], bdosdbg_modes, 2); /* Off, on, or invalid. */
        if (mode >= 0)
            bdos_debug = mode;
    }
    printf_P(PSTR("bdos debug is %S\n"), bdos_debug ? PSTR("enabled") : PSTR("disabled"));
}
#endif

#if FEAT_CPM_FAT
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
        puts_P(PSTR("usage: share [drive] [directory] [ro]"));
        return;
    }
    cpnet_mount(drv, argv[2], argc == 4);
}

void cli_unshare(int argc, char* argv[])
{
    (void)argc;
    if (strcasecmp_P(argv[1], PSTR("all")) == 0) {
        cpnet_unmount_all();
        return;
    }
    int8_t drv = parse_drive(argv[1]);
    if (drv < 0) {
        puts_P(PSTR("usage: unshare <drive|all>"));
        return;
    }
    cpnet_unmount(drv);
}
#endif

#if FEAT_BDOS_FAT
/** @brief Load a CP/M image using a caller-supplied transfer buffer.
 * Kept NOINLINE so the buffer stays off this worker's stack frame.
 * @param name Image path on FAT.
 * @param first_address First permitted address, also used for a headerless image.
 * @param end_address Exclusive upper address bound.
 * @param runtime Whether the image starts with a versioned BDOS runtime header.
 * @param buf Caller-supplied 128-byte transfer buffer.
 * @return Load address on success or UINT32_MAX on failure.
 */
static NOINLINE uint32_t load_cpm_image_buf(const char* name, uint32_t first_address,
                                            uint32_t end_address, bool runtime, uint8_t buf[128])
{
    FIL file; /* Input opened and closed by this helper. */
    if (f_open(&file, name, FA_READ) != FR_OK)
        return UINT32_MAX;

    UINT bytes;                    /* Actual bytes received for the address header. */
    uint32_t start = first_address; /* Effective payload start address. */
    uint32_t length = f_size(&file); /* Payload length after subtracting any header. */
    bool valid = true;              /* Header, range and complete transfer checks. */
    if (runtime) {
        valid = length > BDOS_HEADER_SIZE &&
            f_read(&file, buf, BDOS_HEADER_SIZE, &bytes) == FR_OK && bytes == BDOS_HEADER_SIZE &&
            memcmp_P(buf, PSTR(BDOS_SIGNATURE), sizeof(BDOS_SIGNATURE) - 1) == 0;
        if (valid) {
            start = buf[5] | ((uint16_t)buf[6] << 8);
            length -= BDOS_HEADER_SIZE;
            valid = start < DMA_MAILBOX_ADDR &&
                start + length >= DMA_MAILBOX_ADDR + sizeof(bdos_mailbox_t);
        }
    }
    valid = valid && start >= first_address && start < end_address &&
        length > 0 && length <= end_address - start;

    if (valid)
        valid = mem_stream_from_file(&file, mem_write_banked, start, length, buf, 128, true, false, NULL) == FR_OK;
    FRESULT closed = f_close(&file); /* Close status contributes to overall success. */
    return valid && closed == FR_OK ? start : UINT32_MAX;
}

/** Load an entire CP/M image into its allowed region of banked Z80 memory.
 * @param name Image path on FAT.
 * @param first_address First permitted address, also used for a headerless image.
 * @param end_address Exclusive upper address bound.
 * @param runtime Whether the image starts with a versioned BDOS runtime header.
 * @return Load address on success or UINT32_MAX on failure. A transfer or
 * close failure can leave data already written to Z80 memory.
 */
static NOINLINE uint32_t load_cpm_image(const char* name, uint32_t first_address, uint32_t end_address, bool runtime)
{
    uint8_t buf[128]; /* Address header and subsequent transfer scratch. */
    return load_cpm_image_buf(name, first_address, end_address, runtime, buf);
}

/** @brief Test whether a FAT path refers to an existing regular file.
 * @param path FAT path to inspect.
 * @param[out] info Metadata populated when the file exists.
 * @return True when f_stat() succeeds and the entry is not a directory.
 */
static bool regular_file(const char* path, FILINFO* info)
{
    return f_stat(path, info) == FR_OK && !(info->fattrib & AM_DIR);
}

uint8_t cli_runcom(int argc, char* argv[], bool search_path)
{
    char filename[MAXBUF]; /* Candidate path with the .com extension. */
    if (!filename_with_suffix(filename, sizeof filename, argv[0], PSTR(".com")))
        return 0;
    FILINFO program; /* File attributes and byte length from the initial lookup. */
    if (search_path) {
#if FEAT_BDOS_FAT_PATH
        if (strpbrk(filename, "/\\:"))
            return 0;
        char name[13];
        if (strlen(filename) >= sizeof name)
            return 0;
        strcpy(name, filename);
        uint8_t i;
        for (i = 0; i < utility_count; ++i) {
            const char* dir = utility_dirs[i];
            strcpy(filename, dir);
            if (dir[1])
                strcat(filename, "/");
            strcat(filename, name);
            if (regular_file(filename, &program))
                break;
        }
        if (i == utility_count)
            return 0;
#else
        return 0;
#endif
    } else if (!regular_file(filename, &program)) {
        return 0;
    }
    char tail[BDOS_COMMAND_TAIL_SIZE]; /* Encoded CP/M command tail installed by bdos_init(). */
    if (!bdos_build_command_tail(argc, argv, tail)) {
        puts_P(PSTR("CP/M command tail is too long"));
        return 1;
    }
    if (program.fsize == 0 || program.fsize > 0xff00UL) {
        puts_P(PSTR("COM file has an invalid size"));
        return 1;
    }
    uint32_t program_end = 0x100 + program.fsize;
    /* runtime is the first BDOS path found, using current directory before root. */
    const char* runtime = NULL;
    if (regular_file("zsdos.bin", &program)) {
        runtime = "zsdos.bin";
    } else if (regular_file("/zsdos.bin", &program)) {
        runtime = "/zsdos.bin";
    }
    if (!runtime) {
        puts_P(PSTR("missing zsdos.bin"));
        return 1;
    }
    FRESULT root_result = bdos_capture_launch_root();
    if (root_result != FR_OK) {
        printf_P(PSTR("cannot use the current directory as CP/M drive A: %S\n"), ffw_error(root_result));
        return 1;
    }
    uint32_t start = load_cpm_image(runtime, program_end, 0x10000UL, true);
    if (start == UINT32_MAX) {
        printf_P(PSTR("incompatible, unreadable or oversized ZSDOS runtime: %s\n"), runtime);
        return 1;
    }
    if (load_cpm_image(filename, 0x100, start, false) == UINT32_MAX) {
        puts_P(PSTR("cannot load COM program"));
        return 1;
    }
    bdos_init(argc, argv, tail);
    z80_reset(start);
    z80_run();
    bdos_finish();
    putchar('\n');
    return 1;
}
#endif
