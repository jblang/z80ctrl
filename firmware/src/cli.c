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
 * @file cli.c Command-line interface
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "filedma.h"

#include "memory.h"
#include "z80.h"

#include "ffwrap.h"
#include "harvard.h"
#include "strutil.h"

#include "z80ctrl.h"

void cli_help(int argc, char* argv[]);

typedef void (*cli_handler_t)(int argc, char* argv[]);

// Define commands in cli_commands.h, which supplies the packed tables.
static const char cli_commands[] PROGMEM = {
#define CMD(name, min_args, max_args, usage, help, handler) name "\0" usage "\0" help "\0"
#include "cli_commands.h"
#undef CMD
};

static cli_handler_t const cli_functions[] PROGMEM = {
#define CMD(name, min_args, max_args, usage, help, handler) handler,
#include "cli_commands.h"
#undef CMD
};

static const uint8_t cli_arity[] PROGMEM = {
#define CMD(name, min_args, max_args, usage, help, handler) \
    ((uint8_t)(((min_args) << 4) | (max_args))),
#include "cli_commands.h"
#undef CMD
};

/**
 * Display license and copyright information
 */
void cli_about(int argc, char* argv[])
{
    printf_P(PSTR("%S\n%S\n"), z80ctrl_banner, z80ctrl_copyright);
}

typedef struct {
    int ord;
    const char* name;
    const char* args;
    const char* desc;
    const char* next;
} cli_command_t;

/**
 * Given a starting pointer to a command in a packed string array, return pointers
 * to the name, args, description, and next command in the array. cmd.next will
 * be null if there is no next command. If the starting pointer points to an empty
 * string, null pointers will be returned for everything.
 */
cli_command_t cli_parse_command(const char* start)
{
    cli_command_t cmd;
    cmd.ord = -1;
    cmd.name = NULL;
    cmd.args = NULL;
    cmd.desc = NULL;
    cmd.next = NULL;
    if (strlen_P(start) != 0) {
        cmd.name = start;
        cmd.args = cmd.name + strlen_P(cmd.name) + 1;
        cmd.desc = cmd.args + strlen_P(cmd.args) + 1;
        cmd.next = cmd.desc + strlen_P(cmd.desc) + 1;
        if (strlen_P(cmd.next) == 0)
            cmd.next = NULL;
    }
    return cmd;
}

/**
 * List available commands with help text
 */
void cli_help(int argc, char* argv[])
{
    cli_command_t cmd;
    cmd.next = cli_commands;
    while (cmd.next != NULL) {
        cmd = cli_parse_command(cmd.next);
        if (strlen_P(cmd.desc) != 0) // hide commands with no description
            printf_P(PSTR("%S %S\n\t%S\n"), cmd.name, cmd.args, cmd.desc);
    }
}

/**
 * Run a .PRG file (binary with start address)
 */
uint8_t cli_runprg(int argc, char* argv[])
{
    char filename[MAXBUF];
    if (!filename_with_suffix(filename, sizeof filename, argv[0], PSTR(".prg")))
        return 0;
    if (f_stat(filename, NULL) == FR_OK) {
        if (!file_dma_save_cli(argc, argv)) {
            printf_P(PSTR("PRG command line is too long\n"));
            return 1;
        }
        uint16_t start = mem_loadbin(mem_write_banked, filename, -1, 0, 0);
        z80_reset(start);
        z80_run();
        putchar('\n');
        return 1;
    } else {
        return 0;
    }
}

cli_command_t cli_find_command(const char* commands, const char* name)
{
    cli_command_t cmd;
    cmd.next = commands;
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

/**
 * Dispatch a single command
 */
void cli_dispatch(char* buf)
{
    char* argv[MAXARGS];
    int argc = 0;
    for (char* arg = strtok(buf, WHITESPACE); arg != NULL; arg = strtok(NULL, WHITESPACE)) {
        if (argc == MAXARGS - 1) {
            printf_P(PSTR("too many command arguments\n"));
            return;
        }
        argv[argc++] = arg;
    }
    if (argc == 0)
        return;
    argv[argc] = NULL;

    cli_command_t cmd = cli_find_command(cli_commands, argv[0]);
    if (cmd.name != NULL) {
        uint8_t arity = pgm_read_byte(&cli_arity[cmd.ord]);
        uint8_t min = arity >> 4;
        uint8_t max = arity & 0x0f;
        int nargs = argc - 1;
        if (nargs < min || (max != CLI_ANY && nargs > max)) {
            printf_P(PSTR("usage: %S %S\n"), cmd.name, cmd.args);
            return;
        }
        strcpy_P(argv[0], cmd.name);
        cli_handler_t cmd_func = pgm_read_ptr(&cli_functions[cmd.ord]);
        cmd_func(argc, argv);
    } else if (!cli_runcom(argc, argv)) {
        if (!cli_runprg(argc, argv)) {
            printf_P(PSTR("unknown command: %s. type help for list.\n"), argv[0]);
        }
    }
}

int cli_readline(FILE* stream, char* buf, size_t capacity)
{
    if (capacity < 2 || fgets(buf, capacity, stream) == NULL)
        return 0;
    size_t len = strlen(buf);
    if (len < capacity - 1 || buf[len - 1] == '\n')
        return 1;

    // A full buffer can still be followed immediately by the line ending.
    int c = fgetc(stream);
    if (c == '\r')
        c = fgetc(stream);
    if (c == '\n' || (c == EOF && feof(stream)))
        return 1;
    if (c == EOF)
        return 0;
    while (c != '\n' && c != EOF)
        c = fgetc(stream);
    printf_P(PSTR("command line is too long\n"));
    return -1;
}

/**
 * Main command-line loop for monitor
 */
void cli_loop(void)
{
    FRESULT fr;
    char buf[MAXBUF];
    for (;;) {
        fr = f_getcwd(buf, MAXBUF);
        if (fr)
            buf[0] = '\0';
        printf_P(PSTR("z80ctrl:%s>"), buf);
        if (cli_readline(stdin, buf, sizeof buf) > 0)
            cli_dispatch(buf);
    }
}

void cli_start(void)
{
    printf_P(PSTR("\n\ntype help to list available commands; about for credits\n"));
    cli_exec(AUTOEXEC);
    cli_loop();
}
