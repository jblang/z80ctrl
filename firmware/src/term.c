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
 * @brief Monitor commands for terminal settings and keyboard control.
 */

#include <stdint.h>
#include <stdlib.h>

#include "avr_uart.h"

#include "harvard.h"
#include "strutil.h"

uint8_t screenwidth = 80;  /* Default terminal columns for formatting. */
uint8_t screenheight = 24; /* Default terminal rows for formatting. */

void cli_screen(int argc, char* argv[])
{
    uint32_t tmpwidth = 0, tmpheight = 0; /* Candidate dimensions before narrowing. */
    if (argc >= 2 && parse_dec(argv[1], UINT8_MAX, &tmpwidth) && tmpwidth >= 40)
        screenwidth = tmpwidth;
    if (argc >= 3 && parse_dec(argv[2], UINT8_MAX, &tmpheight) && tmpheight >= 24)
        screenheight = tmpheight;
    printf_P(PSTR("usage: screen <width> <height>\n"));
    printf_P(PSTR("current screen size is %dx%d\n"), screenwidth, screenheight);
}

void cli_cls(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    printf_P(PSTR("\e[0m\e[;H\e[2J"));
}

void cli_esc(int argc, char* argv[])
{
    for (uint8_t i = 1; i < argc; i++) /* i selects the next escape sequence suffix. */
        printf_P(PSTR("\e%s"), argv[i]); // undocumented feature to send escape code
}

void cli_ascii(int argc, char* argv[])
{
    for (uint8_t i = 1; i < argc; i++) { /* i selects the next byte operand. */
        uint32_t c; /* Parsed output byte before conversion to a character. */
        if (!parse_hex_err(argv[i], UINT8_MAX, &c))
            return;
        printf_P(PSTR("%c"), (char)c);
    }
}

void cli_haltkey(int argc, char* argv[])
{
    if (argc == 2) {
        uint32_t key; /* Numerical fallback when the token is neither off nor caret notation. */
        if (strcasecmp_P(argv[1], PSTR("off")) == 0)
            watch_key = 0;
        else if (argv[1][0] == '^' && argv[1][1] <= '_' && argv[1][1] >= '@')
            watch_key = argv[1][1] - 64;
        else if (argv[1][0] == '^' && argv[1][1] <= 'z' && argv[1][1] >= 'a')
            watch_key = argv[1][1] - 96;
        else if (parse_hex_err(argv[1], UINT8_MAX, &key))
            watch_key = key;
    }
    if (watch_key == 0)
        printf_P(PSTR("halt key is disabled\n"));
    else {
        printf_P(PSTR("halt key is %02x "), watch_key);
        if (watch_key <= 0x1f)
            printf_P(PSTR("(^%c)\n"), watch_key + 64);
        else if (watch_key >= 33 && watch_key <= 126)
            printf_P(PSTR("(%c)\n"), watch_key);
        else
            printf_P(PSTR("\n"));
    }
}
