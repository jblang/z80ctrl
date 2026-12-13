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
 * @brief Monitor port input, output, and device assignment commands.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "io.h"
#include "tms9918.h"

#include "harvard.h"
#include "strutil.h"

void cli_assign(int argc, char* argv[])
{
    if (argc == 1) {
        iorq_list();
        return;
    }
    uint32_t port;
    if (argc != 3 || !parse_hex(argv[1], UINT8_MAX, &port)) {
        printf_P(PSTR("usage: assign <base> <device>\n"));
        return;
    }
    uint8_t device = iorq_deviceid(argv[2]);
    if (device == DEV_INVALID)
        printf_P(PSTR("error: invalid device name\n"));
    else if (!iorq_assign(port, device))
        printf_P(PSTR("error: port range unavailable or ACIA still attached\n"));
}

void cli_out(int argc, char* argv[])
{
    uint32_t addr, value; /* Fixed output port and each parsed byte to write. */
    if (!parse_hex_err(argv[1], UINT8_MAX, &addr))
        return;
    for (uint8_t i = 2; i < argc; i++) { /* i selects the next byte operand. */
        if (!parse_hex_err(argv[i], UINT8_MAX, &value))
            return;
        io_out(addr, value);
    }
}

void cli_in(int argc, char* argv[])
{
    (void)argc;
    uint32_t addr; /* Parsed input port number. */
    if (!parse_hex_err(argv[1], UINT8_MAX, &addr))
        return;
    printf_P(PSTR("Read %02x from %02x\n"), io_in(addr), (uint8_t)addr);
}

#if FEAT_TMS9918 && defined(TMS_BASE)
void cli_tmsreg(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    tms_report();
}
#endif
