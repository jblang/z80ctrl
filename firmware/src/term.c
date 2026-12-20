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
 * @brief Monitor commands for terminal settings and character output.
 */

#include <stdint.h>
#include <stdio.h>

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
    puts_P(PSTR("usage: screen <width> <height>"));
    printf_P(PSTR("current screen size is %dx%d\n"), screenwidth, screenheight);
}

void cli_cls(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    fputs_P(PSTR("\e[0m\e[;H\e[2J"), stdout);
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
