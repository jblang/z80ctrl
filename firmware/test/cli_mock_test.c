#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdarg.h>
#include <string.h>

#include "bdos/bdos.h"
#include "searchpath.h"
#include "simh/floppy.h"
#include "simh/image.h"
#include "ff.h"
#include "diskio.h"
#include "memory.h"
#include "simh/acia.h"
#include "strutil.h"
#include "tms9918.h"
#include "z80.h"
#include "z80ctrl.h"
#include "dma.h"
#include "console_mock.h"
#include "term.h"
#include "ihex.h"

static uart_rx_hook_t rx_hook;

void uart_set_rx_hook(uart_rx_hook_t hook, void* context)
{
    assert(!context && !!hook != !!rx_hook);
    rx_hook = hook;
}

uint32_t base_addr;
mem_type_t mem_type = MEM_512K_RAM;
uint8_t screenwidth = 80;
uint8_t screenheight = 24;
const char z80ctrl_banner[] = "test";
const char z80ctrl_copyright[] = "test";

static bool com_present, prg_present, mount_ok, bootload_ok;
static int8_t fail_mount_drive;
static unsigned probes, launches, loads, reads, writes, bootloads, discoveries, session_ends;
static unsigned builtins, builtin_argc;
static unsigned net_mounts, net_unmounts, net_unmount_alls, net_lists;
static unsigned image_syncs, image_drops, share_drops, disk_syncs, disk_probes;
static DSTATUS mock_disk_status;
static DRESULT mock_probe_result;
static bool help_has_about, help_has_quit, help_has_reset, help_has_type, help_has_cat;
static bool help_has_attrib, help_has_chmod, help_has_df, help_has_sync, help_has_touch;
static bool help_has_deltree, help_has_vol, help_has_label;
static bool help_has_echo, help_has_pause, help_has_defecho, help_has_rem, help_has_do;
static int captured_script_argc;
static char captured_script_args[4][MAXBUF];
static unsigned remount_notices;
static uint8_t net_drive;
static bool net_readonly;
static simh_image_t image_slots[SIMH_IMAGE_COUNT];
static char image_names[SIMH_IMAGE_COUNT][13];
static char net_path[MAXBUF];
static uint32_t reset_address;
static uint32_t program_size, runtime_size, rom_size, image_bytes;
static uint16_t runtime_address;
static bool runtime_open, image_open, prg_open, fail_runtime_load, fail_program_load;
static uint8_t memory[65536];
static char paths[32][MAXBUF];
static bool stale_runtime, shadow_dirs, rom_open;
enum { ROM_MOCK_NATIVE, ROM_MOCK_BAD, ROM_MOCK_SIMH };
static bool fail_rom_close;
static uint8_t rom_mock;
static uint8_t last_discover_mode;
static const char* library_com;
static const char* library_prg;
static const char* script;

static char loaded[MAXBUF], builtin_arg[MAXBUF];
static const char* last_message;
static char last_usage[MAXBUF];
static char last_puts[MAXBUF];
static char help_copy_usage[32], help_del_usage[32], help_dump_usage[32], help_type_usage[32], help_loadbin_usage[48];
static char help_detail_usage[96], help_detail_desc[96];
static unsigned help_detail_lines;
static uint8_t captured_prg_argc;
static char captured_prg_args[4][MAXBUF];

static void reset(void)
{
    term_cancelled = false;
    com_present = prg_present = false;
    mount_ok = true;
    bootload_ok = true;
    fail_mount_drive = -1;
    probes = launches = loads = reads = writes = bootloads = discoveries = session_ends = 0;
    builtins = builtin_argc = 0;
    net_mounts = net_unmounts = net_unmount_alls = net_lists = 0;
    image_syncs = image_drops = share_drops = disk_syncs = disk_probes = 0;
    remount_notices = 0;
    mock_disk_status = 0;
    mock_probe_result = RES_OK;
    help_has_about = help_has_quit = help_has_reset = help_has_type = help_has_cat = false;
    help_has_attrib = help_has_chmod = help_has_df = help_has_sync = help_has_touch = false;
    help_has_deltree = help_has_vol = help_has_label = false;
    help_has_echo = help_has_pause = help_has_defecho = help_has_rem = help_has_do = false;
    help_detail_usage[0] = help_detail_desc[0] = '\0';
    help_detail_lines = 0;
    captured_script_argc = 0;
    memset(captured_script_args, 0, sizeof captured_script_args);
    base_addr = reset_address = 0;
    program_size = 32;
    rom_size = 384UL * 1024;
    fail_rom_close = false;
    rom_mock = ROM_MOCK_NATIVE;
    last_discover_mode = UINT8_MAX;
    stale_runtime = false;
    library_com = library_prg = script = NULL;
    shadow_dirs = false;
    runtime_address = 0xf0fd;
    runtime_size = BDOS_HEADER_SIZE + 0xff33 - runtime_address;
    image_bytes = 0;
    rom_open = runtime_open = image_open = prg_open = fail_runtime_load = fail_program_load = false;
    last_message = NULL;
    captured_prg_argc = 0;
    memset(captured_prg_args, 0, sizeof captured_prg_args);
}

FRESULT f_getcwd(TCHAR* path, UINT len)
{
    if (len < 2)
        return FR_NOT_ENOUGH_CORE;
    strcpy(path, "/");
    return FR_OK;
}

FRESULT f_stat(const TCHAR* path, FILINFO* info)
{
    assert(probes < sizeof paths / sizeof paths[0]);
    assert(strlen(path) < sizeof paths[0]);
    strcpy(paths[probes++], path);
    if (shadow_dirs && (!strcasecmp(path, "demo.prg") || !strcmp(path, "zsdos.bin"))) {
        *info = (FILINFO){ .fattrib = AM_DIR };
        return FR_OK;
    }
    if ((com_present && !strcasecmp(path, "Demo.com")) ||
        (library_com && !strcasecmp(path, library_com)) ||
        ((com_present || library_com) && (!strcmp(path, "zsdos.bin") || !strcmp(path, "/zsdos.bin")))) {
        if (info != NULL)
            *info = (FILINFO){ .fsize = program_size };
        return FR_OK;
    }
    if ((prg_present && !strcasecmp(path, "Demo.prg")) ||
        (library_prg && !strcasecmp(path, library_prg)) ||
        (script && !strcasecmp(path, script))) {
        *info = (FILINFO){0};
        return FR_OK;
    }
    return FR_NO_FILE;
}

static void record_load(const char* name)
{
    assert(strlen(name) < sizeof loaded);
    strcpy(loaded, name);
    loads++;
}

FRESULT f_open(FIL* file, const TCHAR* path, BYTE mode)
{
    assert(mode == FA_READ && !image_open);
    record_load(path);
    rom_open = strstr(path, ".rom") != NULL;
    runtime_open = !strcmp(path, "zsdos.bin") || !strcmp(path, "/zsdos.bin");
    const char* suffix = strrchr(path, '.');
    prg_open = suffix && !strcasecmp(suffix, ".prg");
    assert(rom_open || runtime_open || prg_open ||
           (library_com && !strcasecmp(path, library_com)) || !strcasecmp(path, "demo.com"));
    *file = (FIL){ .obj.objsize = rom_open ? rom_size : runtime_open ? runtime_size : program_size };
    image_open = true;
    return FR_OK;
}

FRESULT f_lseek(FIL* file, FSIZE_t pos) { file->fptr = pos; return FR_OK; }
FRESULT f_sync(FIL* file) { (void)file; return FR_OK; }

FRESULT f_read(FIL* file, void* data, UINT len, UINT* read)
{
    assert(image_open && len <= f_size(file) - f_tell(file));
    if (rom_open && f_tell(file) == 0x70) {
        assert(len == 0x90);
        uint8_t* header = data;
        memset(header, 0xff, len);
        if (rom_mock == ROM_MOCK_NATIVE) {
            memcpy(header + 0x8b, "Z8CI\x02", 5);
        } else if (rom_mock == ROM_MOCK_SIMH) {
            header[0] = 0x76;
            header[1] = 0xb5;
            strcpy((char*)header + 0x10, "ROMWBW v3.7.0, SBC_simh_z80ctrl, 2026-12-30");
        }
        *read = len;
    } else if (runtime_open && f_tell(file) == 0) {
        assert(len == BDOS_HEADER_SIZE);
        uint8_t* header = data;
        memcpy(header, BDOS_SIGNATURE, 5);
        if (stale_runtime)
            header[4] = 5; /* Runtime using the old serial ports. */
        header[5] = runtime_address;
        header[6] = runtime_address >> 8;
        *read = len;
    } else if (prg_open && f_tell(file) == 0) {
        const uint8_t header[] = {PRG_MAGIC, 0x10, 0x34, 0x12, 0, 0x20, 0x76};
        assert(len >= sizeof header);
        memset(data, 0x42, len);
        memcpy(data, header, sizeof header);
        *read = fail_program_load ? len - 1 : len;
    } else {
        memset(data, 0x42, len);
        *read = (runtime_open ? fail_runtime_load : fail_program_load) ? len - 1 : len;
    }
    file->fptr += *read;
    return FR_OK;
}

FRESULT f_close(FIL* file)
{
    assert(image_open);
    image_open = false;
    return rom_open && fail_rom_close ? FR_DISK_ERR : FR_OK;
}

uint32_t mem_loadbin(mem_writefunc_t write, char* name, uint32_t start, uint32_t offset, uint32_t len)
{
    assert(write == mem_write_banked);
    record_load(name);
    if (fail_program_load)
        return UINT32_MAX;
    return start >= 0 ? (uint32_t)start : 0x1234;
}

void mem_write(uint32_t addr, const void* buf, uint32_t len)
{
    assert(addr + len <= sizeof memory);
    memcpy(memory + addr, buf, len);
    if (image_open && prg_open)
        image_bytes += len;
    else
        writes += len;
}

void mem_write_banked(uint32_t addr, const void* buf, uint32_t len)
{
    if (image_open) {
        if (rom_open) {
            assert(addr + len <= rom_size);
            image_bytes += len;
            return;
        }
        assert(addr + base_addr + len <= sizeof memory);
        memcpy(memory + addr + base_addr, buf, len);
        image_bytes += len;
    } else {
        mem_write(addr + base_addr, buf, len);
    }
}

void mem_read_banked(uint32_t addr, void* buf, uint32_t len)
{
    assert(addr + len <= sizeof memory);
    memcpy(buf, memory + addr, len);
    reads += len;
}

int printf_P(const char* format, ...)
{
    last_message = format;
    if (!strcmp(format, "%S")) {
        va_list args;
        va_start(args, format);
        last_message = va_arg(args, const char*);
        va_end(args);
    } else if (!strcmp(format, "%s\n")) {
        va_list args;
        va_start(args, format);
        snprintf(last_puts, sizeof last_puts, "%s\n", va_arg(args, const char*));
        va_end(args);
        last_message = last_puts;
        if (!strcmp(last_puts, "SD card remounted\n"))
            remount_notices++;
    } else if (!strcmp(format, "usage: %S %S\n")) {
        va_list args;
        va_start(args, format);
        const char* name = va_arg(args, const char*);
        const char* usage = va_arg(args, const char*);
        snprintf(last_usage, sizeof last_usage, "%s %s", name, usage);
        va_end(args);
    } else if (!strcmp(format, "%S\n")) {
        va_list args;
        va_start(args, format);
        const char* line = va_arg(args, const char*);
        va_end(args);
        if (!rx_hook) {
            if (help_detail_lines == 0)
                snprintf(help_detail_usage, sizeof help_detail_usage, "%s", line);
            else
                snprintf(help_detail_desc, sizeof help_detail_desc, "%s", line);
            help_detail_lines++;
        }
    } else if (!strcmp(format, "%S %S\n") || !strcmp(format, "%S\t%S\n")) {
        va_list args;
        va_start(args, format);
        const char* name = va_arg(args, const char*);
        const char* second = va_arg(args, const char*);
        va_end(args);
        if (!rx_hook) {
            snprintf(help_detail_usage, sizeof help_detail_usage, "%s %s", name, second);
            help_detail_lines++;
            return 0;
        }
        help_has_about |= !strcmp(name, "about");
        help_has_quit |= !strcmp(name, "quit");
        help_has_reset |= !strcmp(name, "reset");
        help_has_type |= !strcmp(name, "type");
        help_has_cat |= !strcmp(name, "cat");
        help_has_attrib |= !strcmp(name, "attrib");
        help_has_chmod |= !strcmp(name, "chmod");
        help_has_df |= !strcmp(name, "df");
        help_has_sync |= !strcmp(name, "sync");
        help_has_touch |= !strcmp(name, "touch");
        help_has_deltree |= !strcmp(name, "deltree");
        help_has_vol |= !strcmp(name, "vol");
        help_has_label |= !strcmp(name, "label");
        help_has_echo |= !strcmp(name, "echo");
        help_has_pause |= !strcmp(name, "pause");
        help_has_defecho |= !strcmp(name, "defecho");
        help_has_rem |= !strcmp(name, "rem");
        help_has_do |= !strcmp(name, "do");
        if (!strcmp(format, "%S %S\n")) {
            if (!strcmp(name, "copy"))
                snprintf(help_copy_usage, sizeof help_copy_usage, "%s", second);
            else if (!strcmp(name, "del"))
                snprintf(help_del_usage, sizeof help_del_usage, "%s", second);
            else if (!strcmp(name, "dump"))
                snprintf(help_dump_usage, sizeof help_dump_usage, "%s", second);
            else if (!strcmp(name, "type"))
                snprintf(help_type_usage, sizeof help_type_usage, "%s", second);
            else if (!strcmp(name, "loadbin"))
                snprintf(help_loadbin_usage, sizeof help_loadbin_usage, "%s", second);
        }
    }
    return 0;
}

void cli_exec(const char* filename, int argc, char* argv[])
{
    assert(script && !strcasecmp(filename, script));
    captured_script_argc = argc;
    for (int i = 0; i < argc && i < 4; i++)
        strcpy(captured_script_args[i], argv[i]);
    record_load(filename);
}

void z80_end_session(void) { session_ends++; }
void z80_reset(uint32_t addr) { reset_address = addr; z80_end_session(); }
void z80_reset_loaded(uint32_t addr) { reset_address = addr; }
void mem_bank_native(uint8_t banks) { assert(banks == 0x10); }
void z80_reset_prg(uint16_t addr, uint8_t banks)
{
    assert(banks == 0x10);
    z80_reset_loaded(addr);
}
void simh_image_lock(bool locked) { (void)locked; }
void z80_run(void)
{
    launches++;
    if (prg_open && reset_address == 0x1234) {
        captured_prg_argc = memory[0x2000];
        const char* arg = (const char*)memory + 0x2001;
        for (uint8_t i = 0; i < captured_prg_argc && i < 4; i++) {
            strcpy(captured_prg_args[i], arg);
            arg += strlen(arg) + 1;
        }
    }
}
void simh_image_discover(uint8_t mode) { discoveries++; last_discover_mode = mode; }
const simh_image_t* simh_image_get(uint8_t drive) { return &image_slots[drive]; }

FRESULT f_getshortname(const FIL* fp, TCHAR name[13])
{
    for (uint8_t i = 0; i < SIMH_IMAGE_COUNT; ++i)
        if (&image_slots[i].fp == fp) {
            strcpy(name, image_names[i]);
            return FR_OK;
        }
    return FR_INVALID_OBJECT;
}

bool simh_image_mount(uint8_t drive, const char* name, uint8_t flags)
{
#if FEAT_SIMH_HDSK
    assert(flags == 0 || flags == SIMH_MOUNT_128 || flags == SIMH_MOUNT_512);
#else
    assert(flags == 0);
#endif
    assert(drive < SIMH_IMAGE_COUNT);
    if (mount_ok && (int8_t)drive != fail_mount_drive) {
        image_slots[drive].mounted = 1;
#if FEAT_SIMH_HDSK
        image_slots[drive].hdsk_simh = flags == SIMH_MOUNT_128 || (!flags && drive >= SIMH_HDSK_FIRST);
#endif
        snprintf(image_names[drive], sizeof image_names[drive], "%s", name);
        return true;
    }
    return false;
}
uint8_t simh_floppy_mount(uint8_t drive, const char* name)
{
    return simh_image_mount(drive, name, 0);
}
FRESULT simh_image_unmount(uint8_t drive)
{
    assert(drive < SIMH_IMAGE_COUNT);
    image_slots[drive].mounted = 0;
    return FR_OK;
}
void simh_floppy_unmount(uint8_t drive) { simh_image_unmount(drive); }
int simh_floppy_bootload(void) { bootloads++; return bootload_ok; }
static unsigned listed, attached;
void acia_list(void) { listed++; }
bool acia_attach(uint8_t port, uint8_t dir, uint8_t mode, const char* filename)
{
    assert(port == 3);
    if (mode == ACIA_FILE)
        assert(dir == ACIA_INPUT && !strcmp(filename, "TEXT.TXT"));
    else
        assert(mode == ACIA_UART1 && dir <= ACIA_INPUT);
    attached++;
    return true;
}
bool bdos_share(uint8_t drive, const char* path, bool readonly)
{
    net_mounts++;
    net_drive = drive;
    net_readonly = readonly;
    strcpy(net_path, path);
    return true;
}
void bdos_unshare(uint8_t drive) { net_unmounts++; net_drive = drive; }
void bdos_unshare_all(void) { net_unmount_alls++; }
void bdos_list_shares(void) { net_lists++; }
void bdos_drop_shares(void) { share_drops++; }
void simh_image_sync_all(bool flush_floppy) { assert(flush_floppy); image_syncs++; }
void simh_image_drop_all(void) { image_drops++; }
DSTATUS disk_status(BYTE pdrv) { (void)pdrv; return mock_disk_status; }
DRESULT disk_sync(BYTE pdrv) { (void)pdrv; disk_syncs++; return RES_OK; }
DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void* buff)
{
    (void)pdrv;
    (void)buff;
    if (cmd == CTRL_PROBE) {
        disk_probes++;
        if (mock_probe_result != RES_OK)
            mock_disk_status |= STA_NOINIT;
        return mock_probe_result;
    }
    return RES_PARERR;
}
bool simh_image_has_file(const FIL* file) { (void)file; return false; }
void tms_read(uint32_t addr, void* buf, uint32_t len) { assert(0); }
void tms_write(uint32_t addr, const void* buf, uint32_t len) { assert(0); }

void cli_rx(int argc, char* argv[])
{
    assert(!rx_hook);
    assert(!strcmp(argv[0], "rx") && !argv[argc]);
    assert(argc == 1 || (argc == 2 && !strcmp(argv[1], "NOTE.TXT")));
    builtins++;
}

void cli_sx(int argc, char* argv[])
{
    assert(!rx_hook);
    assert(argc == 2 && !strcmp(argv[0], "sx") && !argv[2]);
    assert(!strcmp(argv[1], "NOTE.TXT"));
    builtins++;
}

void cli_rz(int argc, char* argv[])
{
    assert(!rx_hook);
    assert(argc == 1 && !strcmp(argv[0], "rz") && !argv[1]);
    builtins++;
}

void cli_sz(int argc, char* argv[])
{
    assert(!rx_hook);
    assert(argc == 3 && !strcmp(argv[0], "sz") && !argv[3]);
    assert(!strcmp(argv[1], "A.COM") && !strcmp(argv[2], "/DIR/B.BIN"));
    builtins++;
}

void cli_type(int argc, char* argv[])
{
    assert(!strcmp(argv[0], "type") || !strcmp(argv[0], "cat") || !strcmp(argv[0], "more"));
    assert(argc == 3 && !argv[3]);
    assert(!strcmp(argv[1], "A.txt") && !strcmp(argv[2], "/DIR/B.BIN"));
    builtins++;
}

void cli_quit(int argc, char* argv[])
{
    assert(argc == 1 && !strcmp(argv[0], "quit") && argv[1] == NULL);
    builtins++;
}

void cli_ascii(int argc, char* argv[])
{
    builtins++;
    builtin_argc = argc;
    assert(strcmp(argv[0], "ascii") == 0 && argv[argc] == NULL);
    if (argc >= 2)
        strcpy(builtin_arg, argv[1]);
}

void cli_break(int argc, char* argv[])
{
    assert(argc == 3);
    assert((!strcmp(argv[1], "reset") && !strcmp(argv[2], "off")) ||
           (!strcmp(argv[1], "key") && !strcmp(argv[2], "^]")));
    builtins++;
}

void cli_watch(int argc, char* argv[])
{
    assert(argc == 3 && !strcmp(argv[2], "off"));
    assert(!strcmp(argv[1], "halt") || !strcmp(argv[1], "reset") ||
           !strcmp(argv[1], "int") || !strcmp(argv[1], "nmi"));
    builtins++;
}

void cli_ioxread(int argc, char* argv[])
{
    assert(argc == 2 && !strcmp(argv[1], "23"));
    builtins++;
}

void cli_ioxwrite(int argc, char* argv[])
{
    assert(argc == 3 && !strcmp(argv[1], "25") && !strcmp(argv[2], "80"));
    builtins++;
}

/* The dispatch table also references monitor features outside these tests. */
#define UNUSED_COMMAND(name) void cli_##name(int argc, char* argv[]) { assert(0); }
UNUSED_COMMAND(survey)
UNUSED_COMMAND(baud)
UNUSED_COMMAND(bus)
UNUSED_COMMAND(chdir)
#if FEAT_BENCHMARK
UNUSED_COMMAND(bench)
#endif
#if FEAT_RTC
UNUSED_COMMAND(date)
#endif
UNUSED_COMMAND(clkdiv)
UNUSED_COMMAND(cls)
UNUSED_COMMAND(coleco)
UNUSED_COMMAND(copy)
UNUSED_COMMAND(debug)
UNUSED_COMMAND(del)
UNUSED_COMMAND(defecho)
UNUSED_COMMAND(echo)
UNUSED_COMMAND(rem)
#if FEAT_RECURSIVE
UNUSED_COMMAND(deltree)
#endif
#if FEAT_VOL_LABEL
UNUSED_COMMAND(vol)
UNUSED_COMMAND(label)
#endif
UNUSED_COMMAND(dir)
UNUSED_COMMAND(attrib)
UNUSED_COMMAND(chmod)
UNUSED_COMMAND(df)
UNUSED_COMMAND(touch)
UNUSED_COMMAND(disasm)
UNUSED_COMMAND(esc)
UNUSED_COMMAND(in)
UNUSED_COMMAND(loadbin)
UNUSED_COMMAND(loadhex)
UNUSED_COMMAND(mkdir)
UNUSED_COMMAND(out)
UNUSED_COMMAND(pwd)
UNUSED_COMMAND(ren)
UNUSED_COMMAND(reset)
UNUSED_COMMAND(run)
UNUSED_COMMAND(savebin)
UNUSED_COMMAND(savehex)
UNUSED_COMMAND(screen)
UNUSED_COMMAND(step)
UNUSED_COMMAND(tmsreg)
UNUSED_COMMAND(tmslbin)

static void dispatch(const char* text)
{
    char line[MAXBUF];
    assert(strlen(text) < sizeof line);
    strcpy(line, text);
    cli_dispatch(line);
    assert(!rx_hook);
}

static void check_dispatch(void)
{
    reset();
    dispatch("");
    dispatch("  \t\r\n");
    assert(probes == 0 && builtins == 0 && last_message == NULL);
    dispatch("AsCiI MiXeD");
    assert(probes == 0 && builtins == 1 && builtin_argc == 2);
    assert(strcmp(builtin_arg, "MiXeD") == 0);
    dispatch("ascii");
    assert(builtins == 1 && strncmp(last_message, "usage:", 6) == 0);
    dispatch("base 0 1");
    assert(base_addr == 0 && strncmp(last_message, "usage:", 6) == 0);
    dispatch("about features extra");
    assert(strncmp(last_message, "usage:", 6) == 0);
    dispatch("about bogus");
    assert(strcmp(last_message, "usage: about [features]\n") == 0);
    dispatch("about");
    assert(last_message != NULL && strstr(last_message, "about features") != NULL);
    dispatch("about FEATURES");
    assert(last_message != NULL);
    {
        char prev[64] = "";
        const char* p = last_message;
        while (*p != '\0') {
            const char* nl = strchr(p, '\n');
            assert(nl != NULL);
            size_t len = (size_t)(nl - p);
            char cur[64];
            assert(len > 0 && len < sizeof cur);
            memcpy(cur, p, len);
            cur[len] = '\0';
            if (prev[0] != '\0')
                assert(strcmp(prev, cur) < 0);
            memcpy(prev, cur, len + 1);
            p = nl + 1;
        }
    }
    assert(strstr(last_message, "romwbw\n") == NULL);
    assert((strstr(last_message, "fastseek\n") != NULL) == FEAT_FASTSEEK);
    assert(FF_USE_FASTSEEK == FEAT_FASTSEEK);
    assert((strstr(last_message, "simh_floppy\n") != NULL) == FEAT_SIMH_FLOPPY);
    assert((strstr(last_message, "simh_hdsk\n") != NULL) == FEAT_SIMH_HDSK);
    assert((strstr(last_message, "bdos_fat\n") != NULL) == FEAT_BDOS_FAT);
    assert((strstr(last_message, "block_disk\n") != NULL) == FEAT_BLOCK_DISK);
    assert((strstr(last_message, "cpnet_fat\n") != NULL) == FEAT_CPNET_FAT);
    assert((strstr(last_message, "recursive\n") != NULL) == FEAT_RECURSIVE);
    assert((strstr(last_message, "dir_sort\n") != NULL) == FEAT_DIR_SORT);
    assert((strstr(last_message, "disasm\n") != NULL) == FEAT_DISASM);
    assert((strstr(last_message, "fastseek\n") != NULL) == FEAT_FASTSEEK);
    assert((strstr(last_message, "force_delete\n") != NULL) == FEAT_FORCE_DELETE);
    assert((strstr(last_message, "xymodem\n") != NULL) == FEAT_XYMODEM);
    assert((strstr(last_message, "zmodem\n") != NULL) == FEAT_ZMODEM);
    assert((strstr(last_message, "intel_hex\n") != NULL) == FEAT_INTEL_HEX);
    assert((strstr(last_message, "tms9918\n") != NULL) == FEAT_TMS9918);
    assert((strstr(last_message, "banking\n") != NULL) == FEAT_BANKING);
    assert((strstr(last_message, "debug_bdos\n") != NULL) == (FEAT_CPM_FAT && FEAT_DEBUG_BDOS));
    assert((strstr(last_message, "native_fat\n") != NULL) == FEAT_NATIVE_FAT);
    assert((strstr(last_message, "script_flow\n") != NULL) == FEAT_SCRIPT_FLOW);
    assert((strstr(last_message, "search_path\n") != NULL) == FEAT_SEARCH_PATH);
    assert((strstr(last_message, "simh_pseudo\n") != NULL) == FEAT_SIMH_PSEUDO);
    assert((strstr(last_message, "vol_label\n") != NULL) == FEAT_VOL_LABEL);
    assert(FF_USE_LABEL == FEAT_VOL_LABEL);
    dispatch("x");
    assert(probes == (FEAT_BDOS_FAT ? 5 : 4) && loads == 0 && writes == 0);
    if (FEAT_BDOS_FAT)
        assert(strcmp(paths[0], "x.com") == 0);
    assert(!strcmp(paths[probes - 4], "x.prg") && !strcmp(paths[probes - 3], "x.z8c") &&
           !strcmp(paths[probes - 2], "x.sub") && !strcmp(paths[probes - 1], "x.bat"));
    assert(strncmp(last_message, "unknown command", 15) == 0);

    reset();
    dispatch("ioxrd 23");
    dispatch("ioxwr 25 80");
    assert(builtins == 2 && probes == 0);

    reset();
    dispatch("TyPe A.txt /DIR/B.BIN");
    dispatch("CAT A.txt /DIR/B.BIN");
    dispatch("MORE A.txt /DIR/B.BIN");
    assert(builtins == 3 && probes == 0);

    reset();
    char line[2 * MAXARGS + 8] = "ascii";
    char* end = line + strlen(line);
    for (int i = 1; i < MAXARGS - 1; i++) {
        *end++ = ' ';
        *end++ = 'z';
    }
    *end = '\0';
    char full[sizeof line];
    strcpy(full, line);
    strcat(full, " z");
    cli_dispatch(line);
    assert(builtins == 1 && builtin_argc == MAXARGS - 1);
    cli_dispatch(full);
    assert(builtins == 1 && probes == 0);
    assert(strcmp(last_message, "too many command arguments\n") == 0);
}

static void check_trace_commands(void)
{
    reset();
    dispatch("watch halt off");
    dispatch("watch reset off");
    dispatch("watch int off");
    dispatch("watch nmi off");
    assert(builtins == 4 && probes == 0);
    dispatch("break reset off");
    dispatch("break key ^]");
    assert(builtins == 6 && probes == 0);

    reset();
    dispatch("bdosdbg on");
#if FEAT_DEBUG_BDOS
    assert(bdos_debug == 1);
    dispatch("bdosdbg off");
    assert(bdos_debug == 0);
#else
    assert(!strncmp(last_message, "unknown command", 15));
#endif
}

static void check_image_mounts(void)
{
    reset();
    dispatch("mount");
    if (!FEAT_DISK_IMAGES) {
        assert(!strncmp(last_message, "unknown command", 15));
        dispatch("unmount A:");
        assert(!strncmp(last_message, "unknown command", 15));
        return;
    }
    assert(!strcmp(last_message, "no disk images mounted\n"));
    dispatch("mount B: DATA.DSK");
    dispatch("mount h END.IMG");
    dispatch("mount 00 BOOT.DSK");
    assert(!strcmp(image_names[1], "DATA.DSK") && !strcmp(image_names[7], "END.IMG"));
    assert(!strcmp(image_names[0], "BOOT.DSK"));
    dispatch("mount");
    assert(!strcmp(last_message, "%c: %s (%S)\n"));
#if FEAT_SIMH_HDSK
    dispatch("mount I: I.DSK");
    assert(image_slots[8].hdsk_simh);
    dispatch("mount");
    assert(!strcmp(last_message, "%c: %s (%S) HDSK SIMH\n"));
    dispatch("mount I: I.DSK 512");
    assert(!image_slots[8].hdsk_simh);
    dispatch("mount");
    assert(!strcmp(last_message, "%c: %s (%S)\n"));
    dispatch("mount I: I.DSK 128");
    assert(image_slots[8].hdsk_simh);
    dispatch("mount I: WRONG.IMG 256");
    assert(!strcmp(last_message, "HDSK sector size must be 128 or 512\n"));
    assert(image_slots[8].hdsk_simh && !strcmp(image_names[8], "I.DSK"));
    dispatch("mount I: WRONG.IMG simh");
    assert(!strcmp(last_message, "HDSK sector size must be 128 or 512\n"));
    assert(image_slots[8].hdsk_simh && !strcmp(image_names[8], "I.DSK"));
    dispatch("mount A: WRONG.IMG 128");
    assert(!strcmp(last_message, "128-byte HDSK requires drive I-L\n"));
    assert(!strcmp(image_names[0], "BOOT.DSK"));
    dispatch("mount A: BLOCK.IMG 512");
    assert(!image_slots[0].hdsk_simh && !strcmp(image_names[0], "BLOCK.IMG"));
    dispatch("mount l L.DSK");
    dispatch("mount 11 END.IMG");
    assert(!strcmp(image_names[8], "I.DSK") && !strcmp(image_names[11], "END.IMG"));
    dispatch("mount M: NO.DSK");
    assert(!strcmp(last_message, "drive must be A-L or 0-11\n"));
    dispatch("unmount 12");
    assert(!strcmp(last_message, "drive must be A-L or 0-11\n"));
    dispatch("unmount I:");
    dispatch("unmount 11");
#else
    dispatch("mount B: DATA.DSK 512");
    assert(!strncmp(last_message, "usage:", 6));
    dispatch("mount I: NO.DSK");
    assert(!strcmp(last_message, "drive must be A-H or 0-7\n"));
    dispatch("unmount 8");
    assert(!strcmp(last_message, "drive must be A-H or 0-7\n"));
#endif
    dispatch("mount B:");
    assert(!strncmp(last_message, "usage:", 6));
    dispatch("unmount b");
    dispatch("unmount 7");
    dispatch("unmount A:");
    dispatch("mount");
    assert(!strcmp(last_message, "no disk images mounted\n"));
}

static void check_net_exports(void)
{
    reset();
    dispatch("share");
    if (!FEAT_CPM_FAT) {
        assert(!strncmp(last_message, "unknown command", 15));
        dispatch("unshare all");
        assert(!strncmp(last_message, "unknown command", 15));
        return;
    }
    assert(net_lists == 1 && net_mounts == 0);

    dispatch("share /SHARE");
    assert(net_mounts == 1 && net_drive == 0 && strcmp(net_path, "/SHARE") == 0 && !net_readonly);
    dispatch("share c:");
    assert(net_mounts == 2 && net_drive == 2 && strcmp(net_path, ".") == 0 && !net_readonly);
    dispatch("share 7 /PUBLIC ro");
    assert(net_mounts == 3 && net_drive == 7 && strcmp(net_path, "/PUBLIC") == 0 && net_readonly);

    dispatch("share A: /SHARE rw");
    assert(net_mounts == 3 && strncmp(last_message, "usage:", 6) == 0);
    dispatch("share I: /SHARE");
    assert(net_mounts == 3 && strncmp(last_message, "usage:", 6) == 0);

    dispatch("unshare I:");
    assert(!strcmp(last_message, "usage: unshare <drive|all>\n"));
    assert(net_unmounts == 0 && net_unmount_alls == 0);
    dispatch("unshare h:");
    assert(net_unmounts == 1 && net_drive == 7);
    dispatch("unshare all");
    assert(net_unmount_alls == 1);
}

/* Exercise the same path and script rules in builds with and without CP/M. */
static void check_search_path(void)
{
    reset();
    dispatch(";comment");
    dispatch("  ; indented comment");
    assert(!probes && !builtins && !loads);

    reset();
    script = "Demo.Z8C";
    dispatch("do demo.z8c arg1");
    if (FEAT_SCRIPT_FLOW) {
        assert(loads == 1 && !strcasecmp(loaded, "demo.z8c"));
        assert(captured_script_argc == 2 && !strcmp(captured_script_args[0], "demo.z8c") &&
               !strcmp(captured_script_args[1], "arg1"));
    } else {
        assert(!loads && !strncmp(last_message, "unknown command", 15));
    }
    reset();
    script = "Demo.Z8C";
    dispatch("DeMo");
    assert(loads == 1 && !strcmp(loaded, "DeMo.z8c") && captured_script_argc == 1);
    dispatch("demo.z8c extra");
    assert(loads == 2 && captured_script_argc == 2 &&
           !strcmp(captured_script_args[0], "demo.z8c") &&
           !strcmp(captured_script_args[1], "extra"));
    prg_present = true;
    dispatch("demo");
    assert(launches == 1 && session_ends == 1 && !strcmp(loaded, "demo.prg"));
    dispatch("DeMo.Z8C");
    assert(loads == 4 && !strcmp(loaded, "DeMo.Z8C"));

    reset();
    script = "Demo.SUB";
    dispatch("demo");
    assert(loads == 1 && !strcasecmp(loaded, "demo.sub"));
    reset();
    script = "Demo.BAT";
    dispatch("demo");
    assert(loads == 1 && !strcasecmp(loaded, "demo.bat"));

    reset();
    prg_present = fail_program_load = true;
    script = "demo.z8c";
    dispatch("demo");
    assert(!launches && loads == 1 && !strcmp(loaded, "demo.prg"));

    reset();
    dispatch("path /one;/two");
    if (!FEAT_SEARCH_PATH) {
        assert(!searchpath_get(0) && !strncmp(last_message, "unknown command", 15));
        return;
    }
    assert(!strcmp(searchpath_get(0), "/ONE") && !strcmp(searchpath_get(1), "/TWO"));
    dispatch("path /valid;/toolong99");
    dispatch("path /bad.*");
    dispatch("path /a.b.c");
    assert(!strcmp(searchpath_get(0), "/ONE") && !strcmp(searchpath_get(1), "/TWO"));

    reset();
    script = "/ONE/DEMO.Z8C";
    library_prg = "/TWO/DEMO.PRG";
    library_com = "/TWO/DEMO.COM";
    dispatch("demo");
    assert(!launches && loads == 1 && !strcasecmp(loaded, script));
    dispatch("DeMo.PrG MiXeD");
    assert(launches == 1 && !strcasecmp(loaded, library_prg));
    assert(!strcmp(captured_prg_args[0], "DeMo.PrG") && !strcmp(captured_prg_args[1], "MiXeD"));
    script = "DEMO.Z8C";
    dispatch("demo");
    assert(launches == 1 && loads == 3 && !strcasecmp(loaded, script));

    reset();
    script = "/ONE/DEMO.Z8C";
    dispatch("./demo");
    assert(!loads && probes == (FEAT_BDOS_FAT ? 5 : 4));
    dispatch("/One/demo");
    assert(loads == 1 && !strcasecmp(loaded, script));

    reset();
    dispatch("path /;/.bad");
    assert(!strcmp(searchpath_get(0), "/ONE"));
    dispatch("path /;/BIN.123");
    library_prg = "/DEMO.PRG";
    dispatch("demo");
    assert(launches == 1 && !strcasecmp(loaded, library_prg));
    dispatch("path ;");
    assert(!searchpath_get(0));
}

static void check_programs(void)
{
    reset();
    last_usage[0] = '\0';
    dispatch("boot");
    assert(bootloads == 0 && discoveries == 0 && launches == 0);
    if (FEAT_SIMH_FLOPPY)
        assert(!strncmp(last_usage, "boot ", 5));
    else
        assert(!strncmp(last_message, "unknown command", 15));
    reset();
    last_usage[0] = '\0';
    dispatch("boot a b c d e f g h i");
    assert(bootloads == 0 && discoveries == 0 && launches == 0);
    if (FEAT_SIMH_FLOPPY)
        assert(!strncmp(last_usage, "boot ", 5));
    else
        assert(!strncmp(last_message, "unknown command", 15));
    reset();
    mount_ok = false;
    dispatch("boot repl.dsk");
    assert(bootloads == 0 && discoveries == 0 && launches == 0);
    reset();
    fail_mount_drive = 1;
    dispatch("boot a.dsk b.dsk");
    assert(bootloads == 0 && discoveries == 0 && launches == 0);
    reset();
    bootload_ok = false;
    dispatch("boot repl.dsk");
    assert(bootloads == FEAT_SIMH_FLOPPY && discoveries == 0 && launches == 0);
    reset();
    memset(image_names, 0, sizeof image_names);
    dispatch("boot repl.dsk");
    assert(bootloads == FEAT_SIMH_FLOPPY && launches == FEAT_SIMH_FLOPPY);
    if (FEAT_SIMH_FLOPPY) {
        assert(!strcmp(image_names[0], "repl.dsk"));
        assert(discoveries == FEAT_SIMH_HDSK);
#if FEAT_SIMH_HDSK
        assert(last_discover_mode == SIMH_DISCOVER_ALTAIR);
#endif
    } else {
        assert(discoveries == 0 && !strncmp(last_message, "unknown command", 15));
    }
    reset();
    memset(image_names, 0, sizeof image_names);
    dispatch("boot a.dsk b.dsk c.dsk");
    if (FEAT_SIMH_FLOPPY) {
        assert(bootloads == 1 && launches == 1 && discoveries == FEAT_SIMH_HDSK);
        assert(!strcmp(image_names[0], "a.dsk") && !strcmp(image_names[1], "b.dsk") &&
               !strcmp(image_names[2], "c.dsk"));
#if FEAT_SIMH_HDSK
        assert(last_discover_mode == SIMH_DISCOVER_ALTAIR);
#endif
    }
    reset();
    memset(image_names, 0, sizeof image_names);
    dispatch("boot a.dsk b.dsk c.dsk d.dsk e.dsk f.dsk g.dsk h.dsk");
    if (FEAT_SIMH_FLOPPY) {
        assert(bootloads == 1 && launches == 1 && discoveries == FEAT_SIMH_HDSK);
        for (uint8_t i = 0; i < 8; i++)
            assert(image_names[i][0] == 'a' + i && !strcmp(image_names[i] + 1, ".dsk"));
#if FEAT_SIMH_HDSK
        assert(last_discover_mode == SIMH_DISCOVER_ALTAIR);
#endif
    }

    reset();
    memset(image_slots, 0, sizeof image_slots);
    dispatch("romwbw");
    assert(discoveries == FEAT_HARD_DISK);
#if FEAT_HARD_DISK
        assert(launches == 1 && session_ends == 1 && !strcmp(loaded, "/romwbw/romwbw.rom"));
        assert(last_discover_mode == SIMH_DISCOVER_ROMWBW);
        assert(image_bytes == rom_size);
        image_slots[1] = (simh_image_t){ .mounted = 1, .format = SIMH_IMAGE_HDSK };
        dispatch("romwbw custom.rom");
        assert(launches == 2 && session_ends == 2 && !strcmp(loaded, "custom.rom"));
        /* Floppies in A-H are silently ignored by RomWBW. */
        image_slots[2] = (simh_image_t){ .mounted = 1, .format = SIMH_IMAGE_ALTAIRZ80 };
        dispatch("romwbw");
        assert(launches == 3 && (!last_message || !strstr(last_message, "incompatible geometry")));
        unsigned prev_launches = launches, prev_discoveries = discoveries, prev_ends = session_ends;
        rom_size = 256;
        dispatch("romwbw");
        assert(launches == prev_launches && discoveries == prev_discoveries && session_ends == prev_ends);
        rom_size = 384UL * 1024;
        fail_rom_close = true;
        dispatch("romwbw");
        assert(launches == prev_launches);
        fail_rom_close = false;
    rom_mock = ROM_MOCK_NATIVE;
    last_discover_mode = UINT8_MAX;
        fail_program_load = true;
        dispatch("romwbw");
        assert(launches == prev_launches);
        fail_program_load = false;
        mem_type = MEM_512K_ROM_RAM;
        rom_size = 512UL * 1024;
        dispatch("romwbw");
        assert(launches == prev_launches + 1);
        rom_size = 384UL * 1024;
        dispatch("romwbw");
        assert(launches == prev_launches + 1);
        mem_type = MEM_512K_RAM;
        rom_mock = ROM_MOCK_BAD;
        prev_launches = launches;
        prev_discoveries = discoveries;
        prev_ends = session_ends;
        dispatch("romwbw");
        assert(launches == prev_launches && discoveries == prev_discoveries && session_ends == prev_ends);
        rom_mock = ROM_MOCK_SIMH;
        dispatch("romwbw simh.rom");
#if FEAT_SIMH_HDSK
        assert(launches == prev_launches + 1 && discoveries == prev_discoveries + 1 &&
               session_ends == prev_ends + 1 && !strcmp(loaded, "simh.rom") &&
               last_discover_mode == SIMH_DISCOVER_ROMWBW_SIMH);
        rom_size = 256;
        prev_launches = launches;
        prev_discoveries = discoveries;
        prev_ends = session_ends;
        dispatch("romwbw simh.rom");
        assert(launches == prev_launches && discoveries == prev_discoveries && session_ends == prev_ends);
#else
        assert(launches == prev_launches && discoveries == prev_discoveries && session_ends == prev_ends);
#endif
        rom_size = 384UL * 1024;
        rom_mock = ROM_MOCK_NATIVE;
        last_usage[0] = '\0';
        dispatch("romwbw custom.rom extra");
        assert(launches == prev_launches && !strncmp(last_usage, "romwbw ", 7));
#else
        assert(!launches && !loads && !strncmp(last_message, "unknown command", 15));
#endif

    reset();
    com_present = prg_present = true;
    if (!FEAT_BDOS_FAT) {
        dispatch("DeMo MiXeD");
        assert(launches == 1 && probes == 1 && !strcmp(loaded, "DeMo.prg"));
        assert(captured_prg_argc == 2 && !strcmp(captured_prg_args[1], "MiXeD"));
        dispatch("Demo.com");
        assert(launches == 1 && !strncmp(last_message, "unknown command", 15));
        dispatch("cpmuser");
        assert(!strncmp(last_message, "unknown command", 15));
        return;
    }
    dispatch("DeMo A:Foo.TxT MiXeD");
    assert(launches == 1 && session_ends == 1 && probes == 2 && loads == 2 && reset_address == runtime_address);
    assert(image_bytes == runtime_size - BDOS_HEADER_SIZE + program_size &&
        memory[runtime_address] == 0x42 && memory[0x100] == 0x42);
    assert(strcmp(paths[0], "DeMo.com") == 0 && strcmp(loaded, "DeMo.com") == 0);
    assert(memory[0x5c] == 1 && memcmp(memory + 0x5d, "FOO     TXT", 11) == 0);
    const char tail[] = " A:Foo.TxT MiXeD";
    assert(memory[0x80] == sizeof tail - 1);
    assert(memcmp(memory + 0x81, tail, sizeof tail) == 0);

    reset();
    com_present = true;
    dispatch("demo notes.txt");
    assert(launches == 1 && memory[0x80] == 10);
    assert(memcmp(memory + 0x81, " notes.txt", 11) == 0);

    reset();
    com_present = true;
    dispatch("dEmO.CoM");
    assert(launches == 1 && strcmp(paths[0], "dEmO.CoM") == 0);
    assert(memory[0x80] == 0 && memory[0x81] == 0);

    reset();
    prg_present = true;
    dispatch("DeMo MiXeD Second");
    assert(launches == 1 && probes == 2 && loads == 1 && writes == 19);
    assert(strcmp(paths[0], "DeMo.com") == 0 && strcmp(loaded, "DeMo.prg") == 0);
    assert(captured_prg_argc == 3 && memory[0x2000] == 3);
    assert(strcmp(captured_prg_args[0], "DeMo") == 0);
    assert(strcmp(captured_prg_args[1], "MiXeD") == 0);
    assert(strcmp(captured_prg_args[2], "Second") == 0);

    reset();
    com_present = stale_runtime = true;
    dispatch("demo");
    assert(!launches && !image_open && !image_bytes);
    reset();
    com_present = true;
    runtime_size = BDOS_HEADER_SIZE + 0xff32 - runtime_address;
    dispatch("demo");
    assert(!launches && loads == 1 && !image_bytes && !image_open);
    reset();
    library_com = "/TOOLS/DEMO.COM";
    shadow_dirs = true;
    if (!FEAT_SEARCH_PATH) {
        dispatch("path /TOOLS");
        assert(!strncmp(last_message, "unknown command", 15));
        dispatch("demo");
        assert(!launches && !searchpath_get(0));
    } else {
        assert(!searchpath_get(0));
        dispatch("path /zsdos;\\TEMP\\..\\tools/");
        assert(!strcmp(searchpath_get(0), "/ZSDOS") && !strcmp(searchpath_get(1), "/TOOLS") && !searchpath_get(2));
        dispatch("path /OK;relative");
        assert(!strcmp(last_message, "invalid search path\n"));
        dispatch("path /A;/B;/C;/D;/E");
        assert(!strcmp(searchpath_get(0), "/ZSDOS") && !strcmp(searchpath_get(1), "/TOOLS") && !searchpath_get(2));
        dispatch("demo");
        assert(launches == 1 && !strcasecmp(loaded, library_com));
        dispatch("path /one;/two;/three;/four");
        assert(!strcmp(searchpath_get(0), "/ONE") && !strcmp(searchpath_get(3), "/FOUR") && !searchpath_get(4));
        dispatch("path /12345678/12345678/12345678/12345678/12");
        assert(!strcmp(searchpath_get(0), "/12345678/12345678/12345678/12345678/12"));
        dispatch("path /12345678/12345678/12345678/12345678/123");
        assert(!strcmp(searchpath_get(0), "/12345678/12345678/12345678/12345678/12"));
        dispatch("path /tools");
        assert(!strcmp(searchpath_get(0), "/TOOLS") && !searchpath_get(1));
        dispatch("path ;");
        assert(!searchpath_get(0));
        library_com = "/ZSDOS/DEMO.COM";
        dispatch("demo");
        assert(launches == 1);
        dispatch("path /ZSDOS");
        dispatch("demo");
        assert(launches == 2 && !strcasecmp(loaded, library_com));
    }

    reset();
    com_present = true;
    program_size = 0;
    dispatch("demo");
    assert(launches == 0 && loads == 0 && writes == 0);

    reset();
    com_present = true;
    program_size = 0xf000;
    dispatch("demo");
    assert(launches == 0 && loads == 1 && writes == 0 && image_bytes == 0);

    reset();
    com_present = true;
    runtime_address = 0xfffc;
    dispatch("demo");
    assert(launches == 0 && loads == 1 && image_bytes == 0 && !image_open);

    reset();
    com_present = true;
    runtime_size = 2;
    dispatch("demo");
    assert(launches == 0 && loads == 1 && image_bytes == 0 && !image_open);

    reset();
    com_present = true;
    fail_runtime_load = true;
    dispatch("demo");
    assert(launches == 0 && loads == 1 && writes == 0 && image_bytes == 0 && !image_open);

    reset();
    com_present = true;
    fail_program_load = true;
    dispatch("demo");
    assert(launches == 0 && loads == 2 && writes == 0);
}

static void check_limits(void)
{
    char line[MAXBUF], arg[MAXBUF];
    if (FEAT_BDOS_FAT) {
        reset();
        com_present = true;
        memset(arg, 'X', 125);
        arg[125] = '\0';
        snprintf(line, sizeof line, "demo %.126s", arg);
        dispatch(line);
        assert(launches == 1 && memory[0x80] == 126 && memory[0x81] == ' ');
        assert(memcmp(memory + 0x82, arg, 125) == 0 && memory[0xff] == 0);

        reset();
        com_present = true;
        arg[125] = 'X';
        arg[126] = '\0';
        snprintf(line, sizeof line, "demo %.126s", arg);
        dispatch(line);
        assert(launches == 0 && loads == 0 && writes == 0 && probes == 1);
        assert(strcmp(last_message, "CP/M command tail is too long\n") == 0);
    }

    reset();
    prg_present = true;
    memset(arg, 'Y', 246);
    arg[246] = '\0';
    snprintf(line, sizeof line, "DeMo.PrG %.246s", arg);
    dispatch(line);
    assert(launches == 1 && strcmp(loaded, "DeMo.PrG") == 0);
    assert(captured_prg_argc == 2 && memory[0x2000] == 2);
    assert(strcmp(captured_prg_args[0], "DeMo.PrG") == 0);
    assert(strcmp(captured_prg_args[1], arg) == 0);

    reset();
    memset(arg, 'x', 251);
    arg[251] = '\0';
    assert(filename_with_suffix(line, sizeof line, arg, ".com"));
    assert(strlen(line) == 255 && strcmp(line + 251, ".com") == 0);
    arg[251] = 'x';
    arg[252] = '\0';
    assert(!filename_with_suffix(line, sizeof line, arg, ".com"));
    dispatch(arg);
    assert(probes == 0 && launches == 0 && writes == 0);
}

static void check_memory_arguments(void)
{
    reset();
    dispatch("poke");
    dispatch("poke 20 12 100");
    dispatch("poke fffff 1 2");
    dispatch("poke -0 ab");
    dispatch("fill 20 21 aaJunk");
    dispatch("fill 100000 100001 12");
    assert(reads == 0 && writes == 0);

    dispatch("pOKe 20 0xAB 00");
    assert(writes == 2 && memory[0x20] == 0xab && memory[0x21] == 0);
    dispatch("FiLL 20 21 AsC");
    assert(writes == 4 && memory[0x20] == 0 && memory[0x21] == 1);

    reset();
    mem_type = MEM_512K_RAM;
    base_addr = 1; // Validation must use the proposed address.
    dispatch("bAsE 0x20000");
    assert(base_addr == 0x20000);
    const char* invalid[] = {
        "base 0x", "base junk", "base 10000g", "base -10000",
        "base 20001", "base 80000", "base 100000", "base 100000000000000000000",
    };
    for (unsigned i = 0; i < sizeof invalid / sizeof invalid[0]; i++) {
        dispatch(invalid[i]);
        assert(base_addr == 0x20000);
    }
    dispatch("base +70000");
    assert(base_addr == 0x70000 && writes == 0);

    mem_type = MEM_512K_ROM_RAM;
    dispatch("base +F0000");
    assert(base_addr == 0xf0000 && writes == 0);
    dispatch("base 100000");
    assert(base_addr == 0xf0000 && writes == 0);

    mem_type = MEM_64K;
    dispatch("base 10000");
    assert(base_addr == 0xf0000 && writes == 0);
    dispatch("base 0");
    assert(base_addr == 0 && writes == 0);
    mem_type = MEM_512K_RAM;
}

static void check_hex_input(void)
{
    reset();
#if FEAT_INTEL_HEX
    dispatch("base 30000");
    dispatch(":020000040002F8");
    assert(base_addr == 0x20000);
    dispatch("base");
    dispatch("base 101");
    dispatch(":020000020100FB");
    assert(base_addr == 0x1000 && !writes);
    last_message = NULL;
    dispatch(":040000032000123493");
    dispatch(":0400000500021234AF");
    assert(base_addr == 0x1000 && !writes && !last_message && !launches);
#endif
    dispatch(":0312340012aBCd2D\r\n");
#if FEAT_INTEL_HEX
    assert(writes == 3 && !memcmp(memory + 0x2234, "\x12\xab\xcd", 3));
    dispatch(":00000001FF");
    assert(base_addr == 0x30000 && writes == 3 && !last_message && !probes && !launches);
    dispatch(":020000040001F9");
    dispatch("base 20000");
    dispatch(":020000040000FA");
    dispatch(":00000001FF");
    assert(base_addr == 0x20000);
    dispatch("base 0");
    const char* invalid[] = {
        ":031234000000002D", ":0312340012ABCD2D extra", ":02FFFF00ABCD88", ":0400000500000000F6",
    };
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; i++) {
        last_message = NULL;
        dispatch(invalid[i]);
        assert(last_message && !strncmp(last_message, "error:", 6));
        assert(writes == 3 && !probes && !launches);
    }

    dispatch(":020000040008F2");
    dispatch(":0101000001FD");
    assert(!base_addr && writes == 3);
    dispatch("base 0");
    dispatch(":0101000001FD");
    assert(writes == 4);

    /* A 34-byte record fits exactly. One more character must reject the entire line. */
    reset();
    char paste[96] = ":22000000";
    memset(paste + 9, '0', 68);
    strcpy(paste + 77, "DE\r");
    char line[TERM_LINE_SIZE];
    console = paste;
    assert(term_readline(stdin, line) == 79);
    cli_dispatch(line);
    assert(writes == 34 && !last_message && !probes);

    strcpy(paste + 79, "X\r\npoke 20 44\n");
    console = paste;
    assert(term_readline(stdin, line) == TERM_OVERFLOW);
    assert(writes == 34 && !probes);
    assert(term_readline(stdin, line) == 10);
    cli_dispatch(line);
    assert(writes == 35 && memory[0x20] == 0x44);
#else
    assert(!writes && !strncmp(last_message, "unknown command", 15));
#endif
}

static void check_line_input(void)
{
    reset();
    console = "x\b1\r\003";
    assert(term_getchar(stdin) == '1' && term_getchar(stdin) == '\n');
    assert(term_getchar(stdin) == -1 && term_cancelled);
    term_cancelled = false;
    char input[96] = "poke 20 77";
    memset(input + 10, ' ', 69);
    strcpy(input + 79, "extra\r\nOK\n");
    console = input;
    assert(term_getchar(stdin) == -1 && !term_cancelled);
    assert(term_getchar(stdin) == 'O' && term_getchar(stdin) == 'K');
    assert(term_getchar(stdin) == '\n');

    FILE* stream = tmpfile();
    assert(stream != NULL);
    for (int i = 0; i < MAXBUF - 1; i++)
        fputc('x', stream);
    fputs("\r\npoke 20 44", stream);
    for (int i = 0; i < MAXBUF; i++)
        fputc(' ', stream);
    fputs(" 55\npoke 30 77", stream);
    rewind(stream);

    char line[MAXBUF];
    assert(cli_readline(stream, line, sizeof line) == 1 && strlen(line) == MAXBUF - 1);
    assert(cli_readline(stream, line, sizeof line) == -1 && writes == 0);
    assert(cli_readline(stream, line, sizeof line) == 1);
    cli_dispatch(line);
    assert(writes == 1 && memory[0x30] == 0x77);
    assert(cli_readline(stream, line, sizeof line) == 0);
    fclose(stream);
}

int main(void)
{
    check_dispatch();
    dispatch("attach");
    dispatch("attach 3 rw uart1");
    dispatch("attach 3 r TEXT.TXT");
    assert(listed == 1 && attached == 3);
    dispatch("attach 4 r uart0");
    dispatch("attach 3 rw TEXT.TXT");
    assert(attached == 3);
    dispatch("help");
    assert(help_has_about && help_has_quit && !help_has_reset);
    assert(help_has_type && !help_has_cat);
    assert(help_has_attrib && !help_has_chmod && help_has_df && help_has_sync && help_has_touch);
    assert(help_has_deltree == FEAT_RECURSIVE);
    assert(help_has_vol == FEAT_VOL_LABEL && help_has_label == FEAT_VOL_LABEL);
    assert(help_has_echo && help_has_pause && help_has_defecho && help_has_rem);
    assert(help_has_do == FEAT_SCRIPT_FLOW);
#if !FEAT_HELP_DESCRIPTIONS
    assert(!strcmp(help_copy_usage, FEAT_RECURSIVE ? "[/s] [/y] <from> <to>" : "[/y] <from> <to>"));
    assert(!strcmp(help_del_usage, "<filename>"));
    assert(!strcmp(help_dump_usage, "[addr] [end]"));
    assert(!strcmp(help_type_usage, "[/p] <file> [file ...]"));
    assert(!strcmp(help_loadbin_usage, "<from> <filename> [offset] [length]"));
#endif
    assert(!strcmp(last_message, FEAT_HELP_DESCRIPTIONS ? "%S\t%S\n" : "%S %S\n"));
    const struct {
        const char* cmd;
        const char* usage;
    } help_checks[] = {
        { "help copy", FEAT_RECURSIVE ? "copy [/s] [/y] <from> <to>" : "copy [/y] <from> <to>" },
        { "help dir",
          FEAT_DIR_SORT ? "dir [/w] [/a] [/p] [/o[:][-]n|e|s|d|g] [path]"
                        : "dir [/w] [/a] [/p] [path]" },
        { "help ls",
          FEAT_DIR_SORT ? "ls [-l] [-a] [-m] [-S|-t|-U] [-r] [path]" : "ls [-l] [-a] [-m] [path]" },
        { "help del", "del <filename>" },
        { "help dump", "dump [addr] [end]" },
        { "help type", "type [/p] <file> [file ...]" },
        { "help loadbin", "loadbin <from> <filename> [offset] [length]" },
    };
    for (unsigned i = 0; i < sizeof help_checks / sizeof help_checks[0]; i++) {
        reset();
        dispatch(help_checks[i].cmd);
        assert(!strcmp(help_detail_usage, help_checks[i].usage));
        assert(help_detail_lines == (FEAT_HELP_DESCRIPTIONS ? 2 : 1));
#if FEAT_HELP_DESCRIPTIONS
        assert(help_detail_desc[0] != '\0');
#endif
    }
    reset();
    dispatch("help pwd");
    assert(!strcmp(help_detail_usage, "pwd"));
    assert(help_detail_lines == (FEAT_HELP_DESCRIPTIONS ? 2 : 1));
#if FEAT_HELP_DESCRIPTIONS
    assert(!strcmp(help_detail_desc, "print current directory"));
#endif
    reset();
    dispatch("help cat");
    assert(!strcmp(help_detail_usage, "cat [-m] <file> [file ...]"));
    assert(help_detail_lines == 1);
    reset();
    dispatch("help bogus");
    assert(!strncmp(last_message, "unknown command", 15));
    reset();
    last_usage[0] = '\0';
    dispatch("help a b");
    assert(!strcmp(last_message, "usage: %S %S\n"));
    assert(!strcmp(last_usage, "help [command]"));
    const struct {
        const char* cmd;
        const char* expected;
        bool enabled;
    } usage_checks[] = {
        { "boot", "boot <file> [file ...]", FEAT_SIMH_FLOPPY },
        { "del", "del <filename>", true },
        { "era", "era <filename>", true },
        { "rm",
#if FEAT_RECURSIVE && FEAT_FORCE_DELETE
          "rm [-rf] <path>",
#elif FEAT_RECURSIVE
          "rm [-r] <path>",
#else
          "rm <path>",
#endif
          true },
        { "deltree",
#if FEAT_FORCE_DELETE
          "deltree [/y] <path> [path ...]",
#else
          "deltree <path>",
#endif
          FEAT_RECURSIVE },
        { "vol x", "vol ", FEAT_VOL_LABEL },
        { "label a b", "label [name|-]", FEAT_VOL_LABEL },
        { "copy a", FEAT_RECURSIVE ? "copy [/s] [/y] <from> <to>" : "copy [/y] <from> <to>", true },
        { "cp a", FEAT_RECURSIVE ? "cp [-r] [-f] <from> <to>" : "cp [-f] <from> <to>", true },
        { "dump 1 2 3", "dump [addr] [end]", true },
        { "d 1 2 3", "d [addr] [end]", true },
        { "loadbin 0", "loadbin <from> <filename> [offset] [length]", true },
        { "tmslbin 0", "tmslbin <from> <filename> [offset] [length]", FEAT_TMS9918 },
        { "step 1 2", "step [count]", true },
        { "s 1 2", "s [count]", true },
        { "cat", "cat [-m] <file> [file ...]", true },
        { "type", "type [/p] <file> [file ...]", true },
    };
    for (unsigned i = 0; i < sizeof usage_checks / sizeof usage_checks[0]; i++) {
        reset();
        last_usage[0] = '\0';
        dispatch(usage_checks[i].cmd);
        if (usage_checks[i].enabled) {
            assert(!strcmp(last_message, "usage: %S %S\n"));
            assert(!strcmp(last_usage, usage_checks[i].expected));
        } else {
            assert(!strncmp(last_message, "unknown command", 15));
        }
    }
    reset();
    dispatch("quit now");
    assert(!builtins && !strncmp(last_message, "usage:", 6));
    dispatch("QuIt");
    assert(builtins == 1 && !probes);
    reset();
    dispatch("rx");
    assert(builtins == FEAT_XYMODEM);
    reset();
    dispatch("rx NOTE.TXT");
    assert(builtins == FEAT_XYMODEM);
    reset();
    dispatch("sx NOTE.TXT");
    assert(builtins == FEAT_XYMODEM);
    reset();
    dispatch("rz\n");
    assert(builtins == FEAT_ZMODEM);
    reset();
    dispatch("sz A.COM /DIR/B.BIN");
    assert(builtins == FEAT_ZMODEM);
    const char* commands[] = { "rz file", "sz", "disasm", "loadhex a b", "sx", "sx a b",
                               "tmsreg a", "cpmuser a b", "type", "cat" };
    const bool enabled[] = { FEAT_ZMODEM, FEAT_ZMODEM, FEAT_DISASM, FEAT_INTEL_HEX,
                             FEAT_XYMODEM, FEAT_XYMODEM, FEAT_TMS9918, false, true, true };
    for (unsigned i = 0; i < sizeof enabled / sizeof enabled[0]; i++) {
        reset();
        dispatch(commands[i]);
        assert(!strncmp(last_message, enabled[i] ? "usage:" : "unknown command", enabled[i] ? 6 : 15));
    }
    check_trace_commands();
    check_image_mounts();
    check_net_exports();
    check_search_path();
    check_programs();
    check_limits();
    check_memory_arguments();
    check_hex_input();
    check_line_input();

    reset();
    dispatch("sync");
    assert(image_syncs == 1 && disk_syncs == 1 && image_drops == 0 && share_drops == 0);

    /* Probe failure drops stale state without writing, empty socket stays quiet,
     * and recovery announces remount once. */
    reset();
    cli_check_media_before();
    assert(disk_probes == 1 && image_drops == 0 && remount_notices == 0);
    mock_probe_result = RES_NOTRDY;
    cli_check_media_before();
    assert(image_drops == 1 && share_drops == FEAT_CPM_FAT && remount_notices == 0);
    cli_check_media_after();
    assert(image_drops == 1 && remount_notices == 0);
    mock_disk_status = 0;
    mock_probe_result = RES_OK;
    cli_check_media_after();
    assert(remount_notices == 1);
    cli_check_media_after();
    assert(remount_notices == 1);
    return 0;
}
