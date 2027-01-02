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
 * | cli_boot() | Mount 1–8 floppies on A–H, discover I–L, and boot unit 0 |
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
#include "diskio.h"

#include "bdos/bdos.h"
#include "control.h"
#include "dma.h"
#include "fat/fat.h"
#include "simh/image.h"
#include "simh/floppy.h"
#include "simh/acia.h"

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
    z80_end_session();
    for (uint8_t i = 1; i < argc; ++i)
        if (!simh_floppy_mount(i - 1, argv[i]))
            return;
    if (simh_floppy_bootload()) {
#if FEAT_SIMH_HDSK
        simh_image_discover(SIMH_DISCOVER_ALTAIR);
#endif
        z80_reset_loaded(0);
        z80_run();
    }
}
#endif

#if FEAT_HARD_DISK
/** @brief Stream the validated ROM, releasing the sector buffer before guest execution.
 * @param file Open ROM file positioned at offset zero.
 * @param size Validated image size in bytes.
 * @return Transfer result.
 */
static NOINLINE FRESULT stream_rom(FIL* file, uint32_t size)
{
    uint8_t scratch[512];
    return mem_stream_from_file(file, mem_write_banked, 0, size,
                                scratch, sizeof scratch, true, true, NULL);
}

/** @brief Classification returned by identify_rom(). */
enum {
    ROM_UNKNOWN, /**< No recognized RomWBW z80ctrl header or marker. */
    ROM_BAD_REV, /**< Native Z8CI marker with an unsupported revision. */
    ROM_NATIVE,  /**< Native RomWBW ROM matching CONTROL_REVISION. */
    ROM_SIMH     /**< SBC_simh_z80ctrl ROM using SIMH FDh hard disks. */
};

/** @brief Identify a RomWBW image from its page-zero signature and Z8CI marker.
 * @param file Open ROM file handle.
 * @param[out] revision Reported Z8CI revision when returning ROM_BAD_REV.
 * @return ROM_NATIVE, ROM_SIMH, ROM_BAD_REV, or ROM_UNKNOWN.
 */
static NOINLINE uint8_t identify_rom(FIL* file, uint8_t* revision)
{
    uint8_t header[0x90]; /* Bytes 0x70..0xFF: ROM_SIG, NAME string, and Z8CI marker. */
    UINT count = 0;
    FRESULT fr = f_lseek(file, 0x70);
    if (fr == FR_OK)
        fr = f_read(file, header, sizeof header, &count);
    if (fr != FR_OK || count != sizeof header)
        return ROM_UNKNOWN;
#if FEAT_SIMH_HDSK
    if (header[0] == 0x76 && header[1] == 0xb5 && memchr(header + 0x10, '\0', 0x7b)) {
        const char* name = (const char*)(header + 0x10);
        if (!strncmp_P(name, PSTR("ROMWBW "), 7) && strstr_P(name, PSTR("simh_z80ctrl")))
            return ROM_SIMH;
    }
#endif
    if (!memcmp_P(header + 0x8b, PSTR("Z8CI"), 4)) {
        *revision = header[0x8f];
        return header[0x8f] == CONTROL_REVISION ? ROM_NATIVE : ROM_BAD_REV;
    }
    return ROM_UNKNOWN;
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
    FIL file;
    if (f_open(&file, rom, FA_READ) != FR_OK) {
        printf_P(PSTR("cannot open ROM: %s\n"), rom);
        return;
    }
    uint32_t size = f_size(&file);
    uint8_t revision = 0;
    uint8_t kind = identify_rom(&file, &revision);
    if (kind != ROM_NATIVE && kind != ROM_SIMH) {
        printf_P(PSTR("%s requires control interface revision %u"), rom, CONTROL_REVISION);
        if (kind == ROM_BAD_REV)
            printf_P(PSTR(" (ROM revision %u)"), revision);
        putchar('\n');
        ffw_close(&file);
        return;
    }
    /* Complete images for RCZ80_z80ctrl_ram and RCZ80_z80ctrl. */
    if (!((mem_type == MEM_512K_RAM && size == 384UL * 1024) ||
          (mem_type == MEM_512K_ROM_RAM && size == 512UL * 1024))) {
        puts_P(PSTR("incorrect RomWBW ROM size for detected memory"));
        ffw_close(&file);
        return;
    }
    if (ffw_seek(&file, 0) != FR_OK) {
        ffw_close(&file);
        return;
    }
    z80_end_session();
    simh_image_discover(kind == ROM_SIMH ? SIMH_DISCOVER_ROMWBW_SIMH : SIMH_DISCOVER_ROMWBW);
    FRESULT fr = stream_rom(&file, size);
    FRESULT closed = ffw_close(&file);
    if (fr == FR_OK && closed == FR_OK) {
        z80_reset_loaded(0);
        simh_image_lock(true);
        z80_run();
    } else
        puts_P(PSTR("incomplete RomWBW ROM load"));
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
    char c = toupper((unsigned char)arg[0]);
    if (c >= 'A' && c < 'A' + SIMH_IMAGE_COUNT && (!arg[1] || (arg[1] == ':' && !arg[2])))
        return c - 'A';
    /* Existing image scripts may use decimal spellings such as 01. */
    uint32_t number;
    if (parse_dec(arg, SIMH_IMAGE_COUNT - 1, &number))
        return number;
#if FEAT_SIMH_HDSK
    puts_P(PSTR("drive must be A-L or 0-11"));
#else
    puts_P(PSTR("drive must be A-H or 0-7"));
#endif
    return -1;
}

void cli_mount(int argc, char* argv[])
{
    if (argc == 1) {
        bool any = false;
        for (uint8_t i = 0; i < SIMH_IMAGE_COUNT; ++i) {
            const simh_image_t* slot = simh_image_get(i);
            if (!slot->mounted)
                continue;
            char name[13];
            if (f_getshortname(&slot->fp, name) != FR_OK)
                strcpy_P(name, PSTR("?"));
#if FEAT_SIMH_HDSK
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
    if (argc != 3 && !(FEAT_SIMH_HDSK && argc == 4)) {
#if FEAT_SIMH_HDSK
        puts_P(PSTR("usage: mount [drive filename [128|512]]"));
#else
        puts_P(PSTR("usage: mount [drive filename]"));
#endif
        return;
    }
    int8_t drive = image_drive(argv[1]);
    if (drive < 0)
        return;
#if FEAT_SIMH_HDSK
    if (argc == 4) {
        uint8_t mode;
        if (!strcmp_P(argv[3], PSTR("128")))
            mode = SIMH_MOUNT_128;
        else if (!strcmp_P(argv[3], PSTR("512")))
            mode = SIMH_MOUNT_512;
        else {
            puts_P(PSTR("HDSK sector size must be 128 or 512"));
            return;
        }
        if (mode == SIMH_MOUNT_128 && drive < SIMH_HDSK_FIRST) {
            puts_P(PSTR("128-byte HDSK requires drive I-L"));
            return;
        }
        simh_image_mount(drive, argv[2], mode);
        return;
    }
#endif
#if FEAT_SIMH_FLOPPY
    if (drive < SIMH_DRIVE_COUNT) {
        simh_floppy_mount(drive, argv[2]);
        return;
    }
#endif
    simh_image_mount(drive, argv[2], 0);
}

void cli_unmount(int argc, char* argv[])
{
    (void)argc;
    int8_t drive = image_drive(argv[1]);
    if (drive < 0)
        return;
    simh_image_unmount(drive);
}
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
        bdos_list_shares();
        return;
    }
    int8_t drv = parse_drive(argv[1]);
    if (argc == 2) {
        if (drv >= 0)
            bdos_share(drv, ".", false);
        else
            bdos_share(0, argv[1], false);
        return;
    }
    if (drv < 0 || (argc == 4 && strcasecmp_P(argv[3], PSTR("ro")) != 0)) {
        puts_P(PSTR("usage: share [drive] [directory] [ro]"));
        return;
    }
    bdos_share(drv, argv[2], argc == 4);
}

void cli_unshare(int argc, char* argv[])
{
    (void)argc;
    if (strcasecmp_P(argv[1], PSTR("all")) == 0) {
        bdos_unshare_all();
        return;
    }
    int8_t drv = parse_drive(argv[1]);
    if (drv < 0) {
        puts_P(PSTR("usage: unshare <drive|all>"));
        return;
    }
    bdos_unshare(drv);
}
#endif

/** @brief SD media tracking flags for @ref media_state. */
enum {
    MEDIA_MOUNTED = 1, /**< Card was observed mounted and ready. */
    MEDIA_CHANGED = 2, /**< Card was dropped and awaits remount notice. */
};

/** @brief Current SD card mount/change state flags. */
static uint8_t media_state;

/** @brief Discard all cached disk, CP/M, native FAT, and ACIA handles without flushing. */
static void drop_stale_media(void)
{
    simh_image_drop_all();
#if FEAT_CPM_FAT
    bdos_drop_cache();
    bdos_drop_shares();
#endif
    fat_drop_all();
    acia_drop_files();
}

/** @brief Poll SD card readiness and drop stale state or announce remount.
 * @param probe True to issue CTRL_PROBE when the card appears initialized.
 */
static void check_media(bool probe)
{
    DSTATUS st = disk_status(DRV_MMC);
    bool unready = (st & STA_NOINIT) != 0;
    if (!unready && probe && disk_ioctl(DRV_MMC, CTRL_PROBE, NULL) != RES_OK) {
        media_state |= MEDIA_MOUNTED;
        unready = true;
    }
    if (unready) {
        if (media_state & MEDIA_MOUNTED) {
            drop_stale_media();
            media_state = MEDIA_CHANGED;
        }
    } else if (media_state & MEDIA_CHANGED) {
        puts_P(PSTR("SD card remounted"));
        media_state = MEDIA_MOUNTED;
    } else {
        media_state |= MEDIA_MOUNTED;
    }
}

void cli_check_media_before(void)
{
    check_media(true);
}

void cli_check_media_after(void)
{
    check_media(false);
}

void cli_sync(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    simh_image_sync_all(true);
#if FEAT_CPM_FAT
    ffw_check(bdos_close_cache(), PSTR("syncing CP/M files"), NULL, NULL);
#endif
    ffw_check(fat_sync_all(), PSTR("syncing native files"), NULL, NULL);
    acia_sync();
    ffw_check(ffw_sync(), PSTR("syncing disk"), NULL, NULL);
}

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
            valid = start == 0xf0fd && start + length >= 0xff33UL;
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

void cli_runcom(int argc, char* argv[], const char* filename, uint32_t size)
{
    char tail[BDOS_COMMAND_TAIL_SIZE]; /* Encoded CP/M command tail installed by bdos_init(). */
    if (!bdos_build_command_tail(argc, argv, tail)) {
        puts_P(PSTR("CP/M command tail is too long"));
        return;
    }
    if (size == 0 || size > 0xff00UL) {
        puts_P(PSTR("COM file has an invalid size"));
        return;
    }
    uint32_t program_end = 0x100 + size;
    /* runtime is the first BDOS path found, using current directory before root. */
    FILINFO info;
    const char* runtime = NULL;
    if (regular_file("zsdos.bin", &info)) {
        runtime = "zsdos.bin";
    } else if (regular_file("/zsdos.bin", &info)) {
        runtime = "/zsdos.bin";
    }
    if (!runtime) {
        puts_P(PSTR("missing zsdos.bin"));
        return;
    }
    z80_end_session();
    FRESULT root_result = bdos_capture_launch_root();
    if (root_result != FR_OK) {
        printf_P(PSTR("cannot use the current directory as CP/M drive A: %S\n"), ffw_error(root_result));
        return;
    }
    uint32_t start = load_cpm_image(runtime, program_end, 0x10000UL, true);
    if (start == UINT32_MAX) {
        printf_P(PSTR("incompatible, unreadable or oversized ZSDOS runtime: %s\n"), runtime);
        return;
    }
    if (load_cpm_image(filename, 0x100, start, false) == UINT32_MAX) {
        puts_P(PSTR("cannot load COM program"));
        return;
    }
    z80_reset_loaded(start);
    bdos_init(argc, argv, tail);
    z80_run();
    putchar('\n');
}
#endif
