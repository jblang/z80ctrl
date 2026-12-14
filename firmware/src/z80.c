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
 * @brief Monitor commands for Z80 execution and debugger settings.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "avr_uart.h"
#include "bus.h"
#include "z80.h"

#include "emulation_config.h"
#include "disasm.h"
#include "harvard.h"
#include "strutil.h"
#include "term.h"

#if FEAT_DISASM
void cli_disasm(int argc, char* argv[])
{
    uint32_t start, end; /* Inclusive disassembly bounds in the guest address space. */
    if (!parse_hex_err(argv[1], UINT16_MAX, &start))
        return;
    if (argc >= 3 && !parse_hex_err(argv[2], UINT16_MAX, &end))
        return;
    term_watch_ctrl_c(true);
    disasm_mem(start, argc < 3 ? start + 0xf : end);
    term_watch_ctrl_c(false);
}

#endif

void cli_clkdiv(int argc, char* argv[])
{
    uint32_t tmp; /* Requested divider before parsing and range checks. */
    if (argc >= 2) {
        if (parse_dec(argv[1], UINT8_MAX, &tmp) && tmp >= 2)
            set_clkdiv(tmp);
        else
            printf_P(PSTR("usage: clkdiv <divider>; minimum divider is 2\n"));
    }
    uint16_t freq = F_CPU / get_clkdiv() / 1000; /* Clock in kHz for decimal MHz output. */
    printf_P(PSTR("current speed is %u.%03u MHz (clkdiv=%d)\n"), freq / 1000, freq - (freq / 1000) * 1000, get_clkdiv());
}

void cli_reset(int argc, char* argv[])
{
    uint32_t addr = 0; /* Reset destination, defaulting to the reset vector itself. */
    if (argc >= 2 && !parse_hex_err(argv[1], 0xfffffUL, &addr))
        return;
    z80_reset(addr);
}

/** Apply a reset only when the run or debug command supplies an address.
 * @param argc Argument count including the command name.
 * @param argv Command name and optional hexadecimal reset destination.
 * @return True when execution may proceed, false for an invalid address.
 */
static bool parse_optional_reset(int argc, char* argv[])
{
    if (argc >= 2) {
        uint32_t addr; /* Validated reset destination for the new run. */
        if (!parse_hex_err(argv[1], 0xfffffUL, &addr))
            return false;
        z80_reset(addr);
    }
    return true;
}

void cli_run(int argc, char* argv[])
{
    if (parse_optional_reset(argc, argv))
        z80_run();
}

void cli_debug(int argc, char* argv[])
{
    if (parse_optional_reset(argc, argv))
        z80_debug(1);
}

void cli_step(int argc, char* argv[])
{
    uint32_t cycles = 1; /* Number passed to the debugger's breakpoint counter. */
    if (argc >= 2 && !parse_dec_err(argv[1], UINT32_MAX, &cycles))
        return;
    z80_debug(cycles);
}

void cli_bus(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    bus_log(bus_status());
}

/** @brief Display a switch alongside the address ranges.
 * @param name Switch name in program memory.
 * @param enabled Current switch state.
 */
static void print_switch(PGM_P name, bool enabled)
{
    printf_P(PSTR("\t%S\t%S\n"), name, enabled ? PSTR("enabled") : PSTR("disabled"));
}

/** @brief Show the current UART0 halt key. */
static void print_break_key(void)
{
    uint8_t key = watch_key;
    if (!key)
        print_switch(PSTR("key"), false);
    else
        printf_P(PSTR("\tkey\t^%c (%02X)\n"), key == 0x7f ? '?' : key + '@', key);
}

/** @brief Set the UART0 halt key without changing signal detection.
 * @param text A control code in caret notation or hex (01-1F or 7F), or off.
 *     Zero disables the shortcut.
 */
static void set_break_key(const char* text)
{
    uint32_t key;
    if (strcasecmp_P(text, PSTR("off")) == 0)
        watch_key = 0;
    else if (text[0] == '^' && text[1] && !text[2] &&
             ((text[1] >= '?' && text[1] <= '_') || (text[1] >= 'a' && text[1] <= 'z')))
        watch_key = text[1] == '?' ? 0x7f : text[1] & 0x1f;
    else if (parse_hex(text, 0x7f, &key) && (key <= 0x1f || key == 0x7f))
        watch_key = key;
    else
        printf_P(PSTR("invalid argument\n"));
}

/** List or update breakpoints, stop signals and watches.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by an optional range, switch or off.
 * @param[in,out] ranges Array of DEBUGCNT ranges in debugger event order.
 */
static void breakwatch(int argc, char* argv[], range* ranges)
{
    bool watching = ranges == watches;
    if (argc == 1) {
        printf_P(PSTR("%s status:\n"), argv[0]);
        for (uint8_t i = 0; i < DEBUGCNT; i++) { /* i selects the event being reported. */
            if (!ENABLED(ranges, i))
                printf_P(PSTR("\t%S\tdisabled\n"), skip_strings(debug_names, i));
            else
                printf_P(PSTR("\t%S\t%04x-%04x\n"), skip_strings(debug_names, i), ranges[i].start, ranges[i].end);
        }
        uint8_t mask = watching ? watch_mask : get_haltmask();
        for (uint8_t i = 0; i < sizeof stop_bits; i++)
            print_switch(skip_strings(stop_names, i), mask & pgm_read_byte(&stop_bits[i]));
        if (!watching)
            print_break_key();
        printf_P(PSTR("\nusage:\n\t%s <type> [start] [end]\n"), argv[0]);
        printf_P(PSTR("\t%s <type> off to disable type\n"), argv[0]);
        printf_P(PSTR("\t%s (halt|reset|int|nmi) [on|off]\n"), argv[0]);
        if (!watching)
            printf_P(PSTR("\tbreak key [^KEY|01-1F|7F|off]\n"));
        printf_P(PSTR("\t%s off to clear %S\n"), argv[0], watching ? PSTR("all watches") : PSTR("address breakpoints"));
        return;
    }
    if (strcasecmp_P(argv[1], PSTR("off")) == 0) {
        if (watching)
            watch_mask = 0;
        for (uint8_t i = 0; i < DEBUGCNT; i++) { /* i selects the event being disabled. */
            ranges[i].start = 0xffff;
            ranges[i].end = 0;
        }
        return;
    }
    if (!watching && strcasecmp_P(argv[1], PSTR("key")) == 0) {
        if (argc == 2)
            print_break_key();
        else if (argc == 3)
            set_break_key(argv[2]);
        else
            printf_P(PSTR("usage: break key [^KEY|01-1F|7F|off]\n"));
        return;
    }
    int8_t index = find_pgm_string(argv[1], stop_names, sizeof stop_bits);
    if (index >= 0) {
        uint8_t bit = pgm_read_byte(&stop_bits[index]);
        uint8_t mask = watching ? watch_mask : get_haltmask();
        if (argc == 2) {
            print_switch(skip_strings(stop_names, index), mask & bit);
            return;
        }
        int8_t mode = find_pgm_string(argv[2], PSTR("off\0on"), 2);
        if (argc > 3 || mode < 0) {
            printf_P(PSTR("usage: %s %s [on|off]\n"), argv[0], argv[1]);
            return;
        }
        mask = mode ? mask | bit : mask & ~bit;
        if (watching)
            watch_mask = mask;
        else
            set_haltmask(mask);
        return;
    }
    int8_t type = find_pgm_string(argv[1], debug_names, DEBUGCNT); /* Event index, or -1. */
    if (type < 0) {
        printf_P(PSTR("error: unknown type\n"));
        return;
    }
    if (argc == 2) {
        ranges[type].start = 0;
        ranges[type].end = 0xffff;
    } else if (strcasecmp_P(argv[2], PSTR("off")) == 0) {
        ranges[type].start = 0xffff;
        ranges[type].end = 0;
    } else {
        uint32_t start, end; /* Inclusive configured bounds before narrowing. */
        if (!parse_hex_err(argv[2], UINT16_MAX, &start))
            return;
        if (argc >= 4) {
            if (!parse_hex_err(argv[3], UINT16_MAX, &end))
                return;
        } else {
            end = start;
        }
        ranges[type].start = start;
        ranges[type].end = end;
    }
}

void cli_break(int argc, char* argv[])
{
    breakwatch(argc, argv, breaks);
}

void cli_watch(int argc, char* argv[])
{
    breakwatch(argc, argv, watches);
}
