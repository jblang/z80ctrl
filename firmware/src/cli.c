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
#define CLI_U_COUNT        "\x0c" /**< Index into @ref cli_shared_usages for `[count]`. */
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
#undef CLI_U_COUNT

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
    "[count]\0";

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
#if FEAT_BENCHMARK
    "benchmark\n"
#endif
#if FEAT_BLOCK_DISK
    "block_disk\n"
#endif
#if FEAT_CPNET_FAT
    "cpnet_fat\n"
#endif
#if FEAT_CPM_FAT && FEAT_DEBUG_BDOS
    "debug_bdos\n"
#endif
#if FEAT_DEBUG_SLOW_CPU
    "debug_slow_cpu\n"
#endif
#if FEAT_DIR_SORT
    "dir_sort\n"
#endif
#if FEAT_DISASM
    "disasm\n"
#endif
#if FEAT_FASTSEEK
    "fastseek\n"
#endif
#if FEAT_FORCE_DELETE
    "force_delete\n"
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
#if FEAT_NATIVE_FAT
    "native_fat\n"
#endif
#if FEAT_RTC && FEAT_RTC_DS1302
    "rtc_ds1302\n"
#elif FEAT_RTC && FEAT_RTC_DS1306
    "rtc_ds1306\n"
#elif FEAT_RTC
    "rtc\n"
#endif
#if FEAT_RECURSIVE
    "recursive\n"
#endif
#if FEAT_SCRIPT_FLOW
    "script_flow\n"
#endif
#if FEAT_SEARCH_PATH
    "search_path\n"
#endif
#if FEAT_SIMH_FLOPPY
    "simh_floppy\n"
#endif
#if FEAT_SIMH_HDSK
    "simh_hdsk\n"
#endif
#if FEAT_SIMH_PSEUDO
    "simh_pseudo\n"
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
#if FEAT_VOL_LABEL
    "vol_label\n"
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

#if FEAT_SEARCH_PATH
void cli_path(int argc, char* argv[])
{
    if (argc == 1) {
        const char* dir;
        uint8_t i;
        for (i = 0; (dir = searchpath_get(i)) != NULL; ++i) {
            if (i)
                putchar(';');
            ffw_print_path(dir);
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
    if (argc == 2) {
        cli_command_t cmd = cli_find_command(cli_commands, argv[1]);
        if (cmd.name == NULL) {
            printf_P(PSTR("unknown command: %s\n"), argv[1]);
            return;
        }
        if (strlen_P(cmd.args) != 0)
            printf_P(PSTR("%S %S\n"), cmd.name, cmd.args);
        else
            printf_P(PSTR("%S\n"), cmd.name);
#if FEAT_HELP_DESCRIPTIONS
        if (strlen_P(cmd.desc) != 0)
            printf_P(PSTR("%S\n"), cmd.desc);
#endif
        return;
    }

    cli_command_t cmd; /* Current flash table entry, with next as the cursor. */
    term_watch_ctrl_c(true);
    cmd.next = cli_commands;
    for (unsigned i = 0; cmd.next != NULL && !term_cancelled; ++i) {
        cmd = cli_parse_command(cmd.next);
#if FEAT_HELP_DESCRIPTIONS
        if (strlen_P(cmd.desc) != 0) // hide commands with no description
            printf_P(PSTR("%S\t%S\n"), cmd.name, cmd.desc);
#else
        if (!(pgm_read_byte(&cli_arity[i]) & 0x80))
            printf_P(PSTR("%S %S\n"), cmd.name, cmd.args);
#endif
    }
    term_watch_ctrl_c(false);
}

/** @brief Load and run a native program with its original command tokens.
 * @param filename Resolved path to the native program.
 * @param argc Argument count including the requested program name.
 * @param argv Tokens borrowed while loading the program.
 */
static void run_prg(char* filename, int argc, char* argv[])
{
    z80_end_session();
    uint8_t banks;
    uint32_t start = dma_load_prg(filename, (uint8_t)argc, argv, &banks);
    if (start == UINT32_MAX)
        return;
    z80_reset_prg((uint16_t)start, banks);
    z80_run();
    putchar('\n');
}

/** @brief External file types in lookup order within one directory. */
typedef enum {
    PROGRAM_COM,    /**< Standalone CP/M program. */
    PROGRAM_PRG,    /**< Native program. */
    PROGRAM_Z8C,    /**< Monitor script. */
    PROGRAM_SUB,    /**< CP/M-style submit script alias. */
    PROGRAM_BAT,    /**< DOS-style batch script alias. */
    PROGRAM_NONE    /**< No matching file. */
} program_t;

/** @brief File extensions indexed by program_t. */
static const char suffixes[][5] PROGMEM = { ".com", ".prg", ".z8c", ".sub", ".bat" };

/** @brief Resolve a command or script without changing the working directory.
 * @param name Command token, possibly with a directory or extension.
 * @param[out] filename Buffer of MAXBUF bytes for the first matching path.
 * @param[out] info Metadata for the matching file.
 * @param first_type Lowest @ref program_t candidate to test.
 * @return The file type, or PROGRAM_NONE when lookup fails.
 */
static program_t find_in_path(const char* name, char* filename, FILINFO* info, uint8_t first_type)
{
    const char* base = name;
    const char* separator;
    while ((separator = strpbrk_P(base, PSTR("/\\:"))) != NULL)
        base = separator + 1;
    const char* ext = strchr(base, '.');
    char* dest = filename;
    for (uint8_t i = 0; ; ++i) {
        size_t available = MAXBUF - (dest - filename);
        for (uint8_t type = first_type; type < PROGRAM_NONE; ++type) {
            PGM_P suffix = suffixes[type];
            if (ext && strcasecmp_P(ext, suffix))
                continue;
            if (filename_with_suffix(dest, available, name, suffix) &&
                f_stat(filename, info) == FR_OK && !(info->fattrib & AM_DIR))
                return type;
        }
        if (!FEAT_SEARCH_PATH || base != name)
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

/** @brief Look up a program or script on the current directory and search path.
 * @param name Requested command name or path.
 * @param[out] filename Destination buffer receiving the resolved path (size MAXBUF).
 * @param[out] info Metadata for the matched file.
 * @return Matched program type, or PROGRAM_NONE when not found.
 */
static program_t find_program(const char* name, char* filename, FILINFO* info)
{
    return find_in_path(name, filename, info, FEAT_BDOS_FAT ? PROGRAM_COM : PROGRAM_PRG);
}

/** @brief A script needs its resolved name and positional arguments after dispatch ends. */
typedef union {
    char* argv[MAXARGS];   /**< Borrowed command tokens and a NULL sentinel. */
    struct {
        char script[MAXBUF]; /**< Resolved script name for nested dispatch. */
        char* args[10];      /**< Up to ten positional arguments (`$0`-`$9`). */
        uint8_t argc;        /**< Number of valid entries in args. */
    } exec; /**< Resolved script path and positional arguments. */
} command_t;

/** @brief Launch a program or hand a resolved script back to the dispatcher.
 * Return before entering a nested script to release the lookup and loader buffers.
 * @param argc Argument count including the requested name.
 * @param[in,out] cmd Original tokens, replaced by the script path and args on a script match.
 * @return True when the dispatcher should execute cmd->exec.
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
    case PROGRAM_SUB:
    case PROGRAM_BAT: {
        uint8_t n = argc < 10 ? (uint8_t)argc : 10;
        char* saved[10];
        for (uint8_t i = 0; i < n; i++)
            saved[i] = argv[i];
        strcpy(cmd->exec.script, filename);
        for (uint8_t i = 0; i < n; i++)
            cmd->exec.args[i] = saved[i];
        cmd->exec.argc = n;
        return true;
    }
    case PROGRAM_NONE:
        printf_P(PSTR("unknown command: %s. type help for list.\n"), argv[0]);
        break;
    }
    return false;
}

#if FEAT_SCRIPT_FLOW
void cli_do(int argc, char* argv[])
{
    char filename[MAXBUF];
    FILINFO info;
    if (find_in_path(argv[1], filename, &info, PROGRAM_Z8C) == PROGRAM_NONE) {
        if (strlen(argv[1]) >= MAXBUF ||
            f_stat(argv[1], &info) != FR_OK || (info.fattrib & AM_DIR)) {
            printf_P(PSTR("script not found: %s\n"), argv[1]);
            return;
        }
        strcpy(filename, argv[1]);
    }
    cli_exec(filename, argc - 1, &argv[1]);
}
#endif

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
    const char* p = buf;
    while (*p == ' ' || *p == '\t')
        p++;
    if (*p == ';' || *p == '\0' || *p == '\r' || *p == '\n')
        return;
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
    cli_check_media_before();
    if (cmd.name != NULL) {
        /* arity holds the packed min and max. nargs counts operands only. */
        uint8_t arity = pgm_read_byte(&cli_arity[cmd.ord]);
        uint8_t min = (arity >> 4) & (FEAT_HELP_DESCRIPTIONS ? 15 : 7);
        uint8_t max = arity & 0x0f;
        int nargs = argc - 1;
        if (nargs < min || (max != CLI_ANY && nargs > max)) {
            printf_P(PSTR("usage: %S %S\n"), cmd.name, cmd.args);
        } else {
            strcpy_P(argv[0], cmd.name);
            cli_handler_t cmd_func = pgm_read_ptr(&cli_functions[cmd.ord]); /* Resolved built-in. */
            cmd_func(argc, argv);
        }
    } else if (launch(argc, scratch)) {
        cli_exec(scratch->exec.script, scratch->exec.argc, scratch->exec.args);
    }
    cli_check_media_after();
}

void cli_dispatch(char* buf)
{
    /* Keep the large buffer out of dispatch_line for short AVR frame offsets. */
    command_t scratch;
    dispatch_line(buf, &scratch);
}

/** @brief Print the overlong command-line diagnostic. */
static NOINLINE void line_too_long(void)
{
    puts_P(PSTR("command line is too long"));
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
            line_too_long();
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
    line_too_long();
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
        cli_check_media_after();
        if (fr)
            buf[0] = '\0';
        printf_P(PSTR("Z:"));
        ffw_print_path(buf);
        putchar('>');
        int len = term_readline(stdin, buf);
        if (len == TERM_OVERFLOW) {
#if FEAT_INTEL_HEX
            ihex_discard_line(buf);
#endif
            line_too_long();
        } else if (len > 0)
            cli_dispatch(buf);
    }
}

void cli_start(void)
{
    puts_P(PSTR("\n\ntype help to list available commands; about for credits"));
    cli_exec(AUTOEXEC, 0, NULL);
    cli_loop();
}
