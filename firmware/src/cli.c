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
 * @brief Command input, built-in dispatch, and guest program lookup.
 *
 * Console and script input use the same dispatch path.
 *
 * 1. term_readline() edits console input. cli_readline() reads script lines.
 * 2. cli_dispatch() handles Intel HEX records before splitting commands
 *    on whitespace. It matches built-ins case-insensitively using the
 *    names and operand counts in cli_commands.h.
 * 3. A built-in receives a temporary argv pointing into the mutable line.
 *    Those strings remain valid until its handler returns.
 * 4. Try .COM, .PRG and .Z8C in the current directory, then each path
 *    directory. A match consumes the command even if loading fails.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "memory.h"
#include "z80.h"
#include "dma.h"

#include "compiler.h"
#include "ffwrap.h"
#include "harvard.h"
#include "ihex.h"
#include "strutil.h"
#include "searchpath.h"
#include "term.h"

#include "z80ctrl.h"
#ifdef Z80CTRL_HOST
#include "console.h"
#endif

void cli_help(int argc, char* argv[]);

/** @brief Built-in handler called with the validated argument count and borrowed tokens.
 * @param argc Token count including the command name.
 * @param argv Mutable tokens followed by a NULL pointer.
 */
typedef void (*cli_handler_t)(int argc, char* argv[]);

/** @name Shared usage-string tag literals for the command table.
 * @{
 */
#define CLI_U_PATH         "\x01" /**< Index into @ref cli_shared_usages for `<path>`. */
#define CLI_U_FROM_TO      "\x02" /**< Index into @ref cli_shared_usages for `<from> <to>`. */
#define CLI_U_ADDR_OPT     "\x03" /**< Index into @ref cli_shared_usages for `[addr]`. */
#define CLI_U_FILENAME_OPT "\x04" /**< Index into @ref cli_shared_usages for `[filename]`. */
#define CLI_U_FILES        "\x05" /**< Index into @ref cli_shared_usages for `<file> [file ...]`. */
#define CLI_U_ADDR         "\x06" /**< Index into @ref cli_shared_usages for `<addr>`. */
#define CLI_U_FILENAME     "\x07" /**< Index into @ref cli_shared_usages for `<filename>`. */
#define CLI_U_PATH_OPT     "\x08" /**< Index into @ref cli_shared_usages for `[path]`. */
#define CLI_U_ADDR_END     "\x09" /**< Index into @ref cli_shared_usages for `[addr] [end]`. */
#define CLI_U_FILL         "\x0a" /**< Index into @ref cli_shared_usages for `<from> <to> <value>`. */
#define CLI_U_LOAD         "\x0b" /**< Index into @ref cli_shared_usages for `<from> <filename> [offset] [length]`. */
#define CLI_U_CYCLES       "\x0c" /**< Index into @ref cli_shared_usages for `[cycles]`. */
/** @} */

/** @def CMD
 * @brief Emit one command table row in the layout requested by the current include.
 *
 * The first expansion packs the name, usage and help strings into
 * @ref cli_commands. The second emits the handler pointer into
 * @ref cli_functions. The third packs the two operand counts into @ref cli_arity.
 * See @ref cli_commands.h for the row arguments.
 */

/** @brief Packed command names, usage strings and help strings in AVR flash.
 *
 * The handler and arity tables use the same row order.
 */
static const char cli_commands[] PROGMEM = {
#if FEAT_HELP_DESCRIPTIONS
#define CMD(name, min_args, max_args, usage, help, handler) name "\0" usage "\0" help "\0"
#else
#define CMD(name, min_args, max_args, usage, help, handler) name "\0" usage "\0"
#endif
#include "cli_commands.h"
#undef CMD
};
#undef CLI_U_PATH
#undef CLI_U_FROM_TO
#undef CLI_U_ADDR_OPT
#undef CLI_U_FILENAME_OPT
#undef CLI_U_FILES
#undef CLI_U_ADDR
#undef CLI_U_FILENAME
#undef CLI_U_PATH_OPT
#undef CLI_U_ADDR_END
#undef CLI_U_FILL
#undef CLI_U_LOAD
#undef CLI_U_CYCLES

/** @brief Packed repeated usage strings referenced by 1-based control-byte tags in the command table. */
static const char cli_shared_usages[] PROGMEM =
    "<path>\0"
    "<from> <to>\0"
    "[addr]\0"
    "[filename]\0"
    "<file> [file ...]\0"
    "<addr>\0"
    "<filename>\0"
    "[path]\0"
    "[addr] [end]\0"
    "<from> <to> <value>\0"
    "<from> <filename> [offset] [length]\0"
    "[cycles]\0";

/** @brief AVR flash table of built-in handlers indexed by command ordinal. */
static cli_handler_t const cli_functions[] PROGMEM = {
#define CMD(name, min_args, max_args, usage, help, handler) handler,
#include "cli_commands.h"
#undef CMD
};

/** @brief Packed minimum and maximum operand counts. Compact help uses bit 7 for hidden aliases. */
static const uint8_t cli_arity[] PROGMEM = {
#define CMD(name, min_args, max_args, usage, help, handler) \
    ((uint8_t)(((min_args) << 4) | (max_args) | ((!FEAT_HELP_DESCRIPTIONS && sizeof(help) == 1) ? 0x80 : 0))),
#include "cli_commands.h"
#undef CMD
};

/** @brief Newline-separated lowercase names of enabled FEAT_* compile-time options. Keep sorted alphabetically. */
static const char cli_features[] PROGMEM =
#if FEAT_BANKING
    "banking\n"
#endif
#if FEAT_BDOS_FAT
    "bdos_fat\n"
#endif
#if FEAT_BDOS_FAT && FEAT_RTC && FEAT_BDOS_FAT_CLOCK_SET
    "bdos_fat_clock_set\n"
#endif
#if FEAT_BDOS_FAT && FEAT_BDOS_FAT_FILE_STAMP_WRITE
    "bdos_fat_file_stamp_write\n"
#endif
#if FEAT_BDOS_FAT && FEAT_BDOS_FAT_INITIAL_USER
    "bdos_fat_initial_user\n"
#endif
#if FEAT_BDOS_FAT && FEAT_BDOS_FAT_SUBMIT_SCAN
    "bdos_fat_submit_scan\n"
#endif
#if FEAT_CPM_FAT && FEAT_BDOS_FAT_WILDCARD_MUTATIONS
    "bdos_fat_wildcard_mutations\n"
#endif
#if FEAT_BENCHMARK
    "benchmark\n"
#endif
#if FEAT_CPNET_FAT
    "cpnet_fat\n"
#endif
#if FEAT_CPNET_FAT && FEAT_CPNET_FAT_CPM3
    "cpnet_fat_cpm3\n"
#endif
#if FEAT_CPM_FAT && FEAT_DEBUG_BDOS
    "debug_bdos\n"
#endif
#if FEAT_DEBUG_SLOW_CPU
    "debug_slow_cpu\n"
#endif
#if FEAT_DISASM
    "disasm\n"
#endif
#if FEAT_FASTSEEK
    "fastseek\n"
#endif
#if FEAT_HELP_DESCRIPTIONS
    "help_descriptions\n"
#endif
#if FEAT_INTEL_HEX
    "intel_hex\n"
#endif
#if FEAT_MSX_KEY
    "msx_key\n"
#endif
#if FEAT_PATH
    "path\n"
#endif
#if FEAT_RTC && FEAT_RTC_DS1302
    "rtc_ds1302\n"
#elif FEAT_RTC && FEAT_RTC_DS1306
    "rtc_ds1306\n"
#elif FEAT_RTC
    "rtc\n"
#endif
#if FEAT_SIMH_FLOPPY
    "simh_floppy\n"
#endif
#if FEAT_SIMH_HDSK
    "simh_hdsk\n"
#endif
#if FEAT_SIMH_HDSK_ALTAIR
    "simh_hdsk_altair\n"
#endif
#if FEAT_SN76489
    "sn76489\n"
#endif
#if FEAT_BANKING && FEAT_SST_FLASH
    "sst_flash\n"
#endif
#if FEAT_TMS9918
    "tms9918\n"
#endif
#if FEAT_XYMODEM && FEAT_XMODEM_1K
    "xmodem_1k\n"
#endif
#if FEAT_XYMODEM
    "xymodem\n"
#endif
#if FEAT_ZMODEM
    "zmodem\n"
#endif
    "";

void cli_about(int argc, char* argv[])
{
    if (argc == 2) {
        if (strcasecmp_P(argv[1], PSTR("features")) == 0)
            printf_P(PSTR("%S"), sizeof cli_features > 1 ? cli_features : PSTR("none\n"));
        else
            puts_P(PSTR("usage: about [features]"));
        return;
    }
    printf_P(PSTR("%S\n%S\n\nRun 'about features' to list enabled build features.\n"),
             z80ctrl_banner, z80ctrl_copyright);
}

/** @brief View of one entry in the packed program-memory command strings. */
typedef struct {
    int ord;          /**< Table index after lookup, or -1 when no index was assigned. */
    const char* name; /**< Canonical command name in AVR flash. */
    const char* args; /**< Usage text for the operands in AVR flash. */
    const char* desc; /**< Help text in AVR flash, empty for a hidden entry. */
    const char* next; /**< Next packed entry in AVR flash, or NULL at the end. */
} cli_command_t;

/** @brief Split a packed command entry into views of its NUL-terminated strings.
 * @param start Pointer to the entry name or terminating empty string in AVR flash.
 * @return A view whose next field is NULL at the end of the table. A terminating
 * empty string produces a view with all pointer fields NULL.
 */
cli_command_t cli_parse_command(const char* start)
{
    cli_command_t cmd; /* Views of the three strings and the following entry. */
    cmd.ord = -1;
    cmd.name = NULL;
    cmd.args = NULL;
    cmd.desc = NULL;
    cmd.next = NULL;
    if (strlen_P(start) != 0) {
        cmd.name = start;
        const char* args = cmd.name + strlen_P(cmd.name) + 1;
#if FEAT_HELP_DESCRIPTIONS
        cmd.desc = args + strlen_P(args) + 1;
        cmd.next = cmd.desc + strlen_P(cmd.desc) + 1;
#else
        cmd.next = args + strlen_P(args) + 1;
#endif
        uint8_t tag = pgm_read_byte(args);
        cmd.args = (tag > 0 && tag < ' ') ? skip_strings(cli_shared_usages, tag - 1) : args;
        if (strlen_P(cmd.next) == 0)
            cmd.next = NULL;
    }
    return cmd;
}

#if FEAT_PATH
void cli_path(int argc, char* argv[])
{
    if (argc == 1) {
        const char* dir;
        uint8_t i;
        for (i = 0; (dir = searchpath_get(i)) != NULL; ++i) {
            if (i)
                putchar(';');
            fputs(dir, stdout);
        }
        if (!i)
            putchar(';');
        putchar('\n');
    } else if (!searchpath_set(argv[1])) {
        puts_P(PSTR("invalid search path"));
    }
}
#endif

void cli_help(int argc, char* argv[])
{
    cli_command_t cmd; /* Current flash table entry, with next as the cursor. */
    term_watch_ctrl_c(true);
    cmd.next = cli_commands;
    for (unsigned i = 0; cmd.next != NULL && !term_cancelled; ++i) {
        cmd = cli_parse_command(cmd.next);
#if FEAT_HELP_DESCRIPTIONS
        if (strlen_P(cmd.desc) != 0) // hide commands with no description
            printf_P(PSTR("%S %S\n\t%S\n"), cmd.name, cmd.args, cmd.desc);
#else
        if (!(pgm_read_byte(&cli_arity[i]) & 0x80))
            printf_P(PSTR("%S %S\n"), cmd.name, cmd.args);
#endif
    }
    term_watch_ctrl_c(false);
}

/** @brief Run a native program with the original command tokens available over DMA.
 * @param filename Resolved path to the native program.
 * @param argc Argument count including the requested program name.
 * @param argv Tokens borrowed until the guest exits.
 */
static void run_prg(char* filename, int argc, char* argv[])
{
    uint32_t start = mem_loadbin(mem_write_banked, filename, -1, 0, 0);
    if (start == UINT32_MAX)
        return;
    dma_set_prg_args((uint8_t)argc, argv);
    z80_reset(start);
    z80_run();
    dma_clear_prg_args();
    putchar('\n');
}

/** @brief External file types in lookup order within one directory. */
typedef enum {
    PROGRAM_COM,    /**< Standalone CP/M program. */
    PROGRAM_PRG,    /**< Native program. */
    PROGRAM_Z8C,    /**< Monitor script. */
    PROGRAM_NONE    /**< No matching file. */
} program_t;

/** @brief File extensions indexed by program_t. */
static const char suffixes[][5] PROGMEM = { ".com", ".prg", ".z8c" };

/** @brief Resolve a command without changing the working directory.
 * @param name Command token, possibly with a directory or extension.
 * @param[out] filename Buffer of MAXBUF bytes for the first matching path.
 * @param[out] info Metadata for the matching file.
 * @return The file type, or PROGRAM_NONE when lookup fails.
 */
static program_t find_program(const char* name, char* filename, FILINFO* info)
{
    const char* base = name;
    const char* separator;
    while ((separator = strpbrk_P(base, PSTR("/\\:"))) != NULL)
        base = separator + 1;
    const char* ext = strchr(base, '.');
    char* dest = filename;
    for (uint8_t i = 0; ; ++i) {
        size_t available = MAXBUF - (dest - filename);
        for (uint8_t type = FEAT_BDOS_FAT ? PROGRAM_COM : PROGRAM_PRG; type < PROGRAM_NONE; ++type) {
            PGM_P suffix = suffixes[type];
            if (ext && strcasecmp_P(ext, suffix))
                continue;
            if (filename_with_suffix(dest, available, name, suffix) &&
                f_stat(filename, info) == FR_OK && !(info->fattrib & AM_DIR))
                return type;
        }
        if (!FEAT_PATH || base != name)
            return PROGRAM_NONE;
        const char* dir = searchpath_get(i);
        if (!dir)
            return PROGRAM_NONE;
        strcpy(filename, dir);
        dest = filename + strlen(filename);
        if (dir[1])
            *dest++ = '/';
    }
}

/** @brief A script needs its resolved name only after token processing ends. */
typedef union {
    char* argv[MAXARGS];   /**< Borrowed command tokens and a NULL sentinel. */
    char script[MAXBUF];   /**< Resolved script name for nested dispatch. */
} command_t;

/** @brief Launch a program or hand a resolved script back to the dispatcher.
 * Return before entering a nested script to release the lookup and loader buffers.
 * @param argc Argument count including the requested name.
 * @param[in,out] cmd Original tokens, replaced by the script path on a script match.
 * @return True when the dispatcher should execute cmd->script.
 */
static NOINLINE bool launch(int argc, command_t* cmd)
{
    char filename[MAXBUF];
    FILINFO info;
    char** argv = cmd->argv;
    switch (find_program(argv[0], filename, &info)) {
    case PROGRAM_COM:
        if (FEAT_BDOS_FAT)
            cli_runcom(argc, argv, filename, info.fsize);
        break;
    case PROGRAM_PRG:
        run_prg(filename, argc, argv);
        break;
    case PROGRAM_Z8C:
        if (argc != 1) {
            puts_P(PSTR("scripts take no arguments"));
            break;
        }
        strcpy(cmd->script, filename);
        return true;
    case PROGRAM_NONE:
        printf_P(PSTR("unknown command: %s. type help for list.\n"), argv[0]);
        break;
    }
    return false;
}

/** @brief Resolve a RAM command name against the packed strings in AVR flash.
 * @param commands Start of the packed built-in command strings in AVR flash.
 * @param name NUL-terminated name in the mutable command line.
 * @return The first case-insensitive match with its table ordinal, or a view
 * with a negative ordinal and NULL pointers on a miss.
 */
cli_command_t cli_find_command(const char* commands, const char* name)
{
    cli_command_t cmd; /* Current parsed entry or definitive lookup result. */
    cmd.next = commands;
    /* i is the shared index into the text, handler and arity tables. */
    for (int i = 0; cmd.next != NULL; i++) {
        cmd = cli_parse_command(cmd.next);
        if (strcasecmp_P(name, cmd.name) == 0) {
            cmd.ord = i;
            return cmd;
        }
    }
    cmd.ord = -1;
    cmd.name = NULL;
    cmd.args = NULL;
    cmd.desc = NULL;
    cmd.next = NULL;
    return cmd;
}

/** @brief Apply a HEX record or split and run a monitor command.
 * @param[in,out] buf Mutable input line.
 * @param[out] scratch Storage for tokens or a resolved script path.
 */
static NOINLINE void dispatch_line(char* buf, command_t* scratch)
{
#if FEAT_INTEL_HEX
    if (buf[0] == ':') {
        load_ihex_line(buf);
        return;
    }
#endif
    char** argv = scratch->argv;
    /* Each token points into buf. Reserve one slot for the NULL sentinel. */
    int argc = 0;
    for (char* arg = strtok(buf, WHITESPACE); arg != NULL; arg = strtok(NULL, WHITESPACE)) {
        if (argc == MAXARGS - 1) {
            puts_P(PSTR("too many command arguments"));
            return;
        }
        argv[argc++] = arg;
    }
    if (argc == 0)
        return;
    argv[argc] = NULL;

    cli_command_t cmd = cli_find_command(cli_commands, argv[0]); /* Built-in match. */
    if (cmd.name != NULL) {
        /* arity holds the packed min and max. nargs counts operands only. */
        uint8_t arity = pgm_read_byte(&cli_arity[cmd.ord]);
        uint8_t min = (arity >> 4) & (FEAT_HELP_DESCRIPTIONS ? 15 : 7);
        uint8_t max = arity & 0x0f;
        int nargs = argc - 1;
        if (nargs < min || (max != CLI_ANY && nargs > max)) {
            printf_P(PSTR("usage: %S %S\n"), cmd.name, cmd.args);
            return;
        }
        strcpy_P(argv[0], cmd.name);
        cli_handler_t cmd_func = pgm_read_ptr(&cli_functions[cmd.ord]); /* Resolved built-in. */
        cmd_func(argc, argv);
        return;
    }
    if (launch(argc, scratch))
        cli_exec(scratch->script);
}

void cli_dispatch(char* buf)
{
    /* Keep the large buffer out of dispatch_line for short AVR frame offsets. */
    command_t scratch;
    dispatch_line(buf, &scratch);
}

int cli_readline(FILE* stream, char* buf, size_t capacity)
{
    if (capacity < 2)
        return 0;
#ifdef Z80CTRL_HOST
    /* AVR stdin already uses the UART line editor. The host terminal
     * delivers raw keys, while scripted tests supply ordinary lines. */
    if (console_active && stream == stdin) {
        char line[TERM_LINE_SIZE];
        int len = term_readline(stream, line);
        if (len == -1)
            return 0;
        if (len == TERM_OVERFLOW || (size_t)len >= capacity) {
            puts_P(PSTR("command line is too long"));
            return -1;
        }
        memcpy(buf, line, len + 1);
        return 1;
    }
#endif
    if (fgets(buf, capacity, stream) == NULL)
        return 0;
    size_t len = strlen(buf); /* Bytes already read, excluding the terminator. */
    if (len < capacity - 1 || buf[len - 1] == '\n')
        return 1;

    /* A full buffer can still be followed immediately by the line ending.
     * c holds the next stream byte or EOF, then tracks the overlong tail. */
    int c = fgetc(stream);
    if (c == '\r')
        c = fgetc(stream);
    if (c == '\n' || (c == EOF && feof(stream)))
        return 1;
    if (c == EOF)
        return 0;
    while (c != '\n' && c != EOF)
        c = fgetc(stream);
    puts_P(PSTR("command line is too long"));
    return -1;
}

/** @brief Reuse one buffer for the current-directory prompt and each console line. */
void cli_loop(void)
{
    FRESULT fr;       /* Whether the current directory was available for the prompt. */
    char buf[MAXBUF]; /* Keep the full directory path even on an 80-column console. */
    for (;;) {
        if (term_cancelled) {
            term_cancelled = false;
            clearerr(stdin);
            puts_P(PSTR("^C"));
        }
        fr = f_getcwd(buf, MAXBUF);
        if (fr)
            buf[0] = '\0';
        printf_P(PSTR("z80ctrl:%s>"), buf);
        int len = term_readline(stdin, buf);
        if (len == TERM_OVERFLOW) {
#if FEAT_INTEL_HEX
            ihex_discard_line(buf);
#endif
            puts_P(PSTR("command line is too long"));
        } else if (len > 0)
            cli_dispatch(buf);
    }
}

void cli_start(void)
{
    puts_P(PSTR("\n\ntype help to list available commands; about for credits"));
    cli_exec(AUTOEXEC);
    cli_loop();
}
