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

#include "bus.h"
#include "z80.h"

#include "emulation_config.h"
#include "disasm.h"
#include "harvard.h"
#include "strutil.h"

#if FEAT_DISASM
void cli_disasm(int argc, char* argv[])
{
    uint32_t start, end; /* Inclusive disassembly bounds in the guest address space. */
    if (!parse_hex_err(argv[1], UINT16_MAX, &start))
        return;
    if (argc < 3)
        end = start + 0xf;
    else if (!parse_hex_err(argv[2], UINT16_MAX, &end))
        return;
    disasm_mem(start, end);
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

void cli_halt(int argc, char* argv[])
{
    /* Match the names in halt_modes to the corresponding stop bits in
     * halt_masks. The legacy off alias leaves reset detection enabled. */
    static const char halt_modes[] PROGMEM = "on\0both\0all\0off\0reset\0halt\0none\0";
    static const uint8_t halt_masks[] PROGMEM = {
        RESET | HALT, RESET | HALT, RESET | HALT, RESET, RESET, HALT, 0
    };
    if (argc == 2) {
        int8_t idx = find_pgm_string(argv[1], halt_modes, 7); /* Mask index, or -1. */
        if (idx >= 0)
            set_haltmask(pgm_read_byte(&halt_masks[idx]));
        else
            printf_P(PSTR("unknown halt mode: %s\n"), argv[1]);
    }
    printf_P(PSTR("halt on reset signal is %S\n"), get_haltmask() & RESET ? PSTR("enabled") : PSTR("disabled"));
    printf_P(PSTR("halt on halt signal is %S\n"), get_haltmask() & HALT ? PSTR("enabled") : PSTR("disabled"));
}

/** List or update the supplied breakpoint or watch ranges.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by an optional event type and address
 * bounds or off. Use off alone to disable every range.
 * @param[in,out] ranges Array of DEBUGCNT ranges in debugger event order.
 */
static void breakwatch(int argc, char* argv[], range* ranges)
{
    if (argc == 1) {
        printf_P(PSTR("%s status:\n"), argv[0]);
        for (uint8_t i = 0; i < DEBUGCNT; i++) { /* i selects the event being reported. */
            if (!ENABLED(ranges, i))
                printf_P(PSTR("\t%S\tdisabled\n"), skip_strings(debug_names, i));
            else
                printf_P(PSTR("\t%S\t%04x-%04x\n"), skip_strings(debug_names, i), ranges[i].start, ranges[i].end);
        }
        printf_P(PSTR("\nusage:\n\t%s <type> [start] [end]\n"), argv[0]);
        printf_P(PSTR("\t%s <type> off to disable type\n"), argv[0]);
        printf_P(PSTR("\t%s off to disable all\n"), argv[0]);
        return;
    }
    if (strcasecmp_P(argv[1], PSTR("off")) == 0) {
        for (uint8_t i = 0; i < DEBUGCNT; i++) { /* i selects the event being disabled. */
            ranges[i].start = 0xffff;
            ranges[i].end = 0;
        }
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
