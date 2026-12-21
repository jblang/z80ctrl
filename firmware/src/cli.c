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
 * 4. An unmatched name is tried as a CP/M .COM, then as a native .PRG.
 *    Recognizing a .COM consumes the command even if loading fails.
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
#if FEAT_BDOS_FAT && FEAT_BDOS_FAT_PATH
    "bdos_fat_path\n"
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
#if FEAT_HELP_DESCRIPTIONS
    "help_descriptions\n"
#endif
#if FEAT_INTEL_HEX
    "intel_hex\n"
#endif
#if FEAT_MSX_KEY
    "msx_key\n"
#endif
#if FEAT_ROMWBW
    "romwbw\n"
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
#if FEAT_TIMER_IRQ
    "timer_irq\n"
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

/** @brief Try to run a native .PRG with its two-byte little-endian load address.
 * @param argc Argument count including the requested program name.
 * @param argv Program name and arguments, normally borrowed from cli_dispatch().
 * Keep them valid until the guest returns and the DMA argument registration is cleared.
 * @retval 0 The candidate could not be resolved to a .PRG.
 * @retval 1 The candidate was found and execution returned to the monitor.
 */
uint8_t cli_runprg(int argc, char* argv[])
{
    char filename[MAXBUF]; /* Candidate path with the .prg extension. */
    if (!filename_with_suffix(filename, sizeof filename, argv[0], PSTR(".prg")))
        return 0;
    FILINFO info;
    if (f_stat(filename, &info) == FR_OK && !(info.fattrib & AM_DIR)) {
        /* start is the 16-bit entry address returned by the raw loader. */
        uint16_t start = mem_loadbin(mem_write_banked, filename, -1, 0, 0);
        dma_set_prg_args((uint8_t)argc, argv);
        z80_reset(start);
        z80_run();
        dma_clear_prg_args();
        putchar('\n');
        return 1;
    } else {
        return 0;
    }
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
 * @param[out] argv Scratch space for command arguments and the NULL sentinel.
 */
static NOINLINE void dispatch_line(char* buf, char* argv[MAXARGS])
{
#if FEAT_INTEL_HEX
    if (buf[0] == ':') {
        load_ihex_line(buf);
        return;
    }
#endif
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
    if (FEAT_BDOS_FAT && cli_runcom(argc, argv, false))
        return;
    if (cli_runprg(argc, argv))
        return;
    if (FEAT_BDOS_FAT && FEAT_BDOS_FAT_PATH && cli_runcom(argc, argv, true))
        return;
    printf_P(PSTR("unknown command: %s. type help for list.\n"), argv[0]);
}

void cli_dispatch(char* buf)
{
    /* Keep argv in the caller so AVR can use short offsets for dispatch_line's locals. */
    char* argv[MAXARGS];
    dispatch_line(buf, argv);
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
