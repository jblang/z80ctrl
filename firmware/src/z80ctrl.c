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
 * @brief Firmware entry point and startup banners.
 */

#include "z80ctrl.h"
#include "harvard.h"
#ifdef __AVR__
#include "diskimg.h"
#include "io.h"
#include "mmc.h"
#include "term.h"
#include "dma.h"
#include "ffwrap.h"
#include <avr/interrupt.h>
#if FEAT_TMS9918 && defined(TMS_BASE)
#include "tms9918.h"
#endif
#ifdef SN76489_PORT
#include "sn76489.h"
#endif
#endif

/* GITVERSION is an optional quoted version string supplied by the build. */
const char z80ctrl_banner[] PROGMEM =
    "\n     ___   ___       _        _ "
    "\n ___( _ ) / _ \\  ___| |_ _ __| |"
    "\n|_  / _ \\| | | |/ __| __| '__| |"
    "\n / / (_) | |_| | (__| |_| |  | |"
    "\n/___\\___/ \\___/ \\___|\\__|_|  |_|"
    "\nby J.B. Langston "
#ifdef GITVERSION
    "(" GITVERSION ")"
#endif
    "\n";

const char z80ctrl_copyright[] PROGMEM =
    "\nz80ctrl (https://github.com/jblang/z80ctrl)"
    "\nCopyright (c) 2018-2023 J.B. Langston"
    "\nMIT License"
    "\n"
    "\nFatFS (http://elm-chan.org/fsw/ff/)"
    "\nCopyright (C) 2022, ChaN, all right reserved"
    "\nFatFS License"
    "\n"
#if FEAT_SIMH_FLOPPY
    "\nAltair Disk Emulation (https://github.com/open-simh/simh)"
    "\nCopyright (c) 2018-2023, J.B. Langston"
    "\nCopyright (c) 2002-2023, Peter Schorn"
    "\nCopyright (c) 1997-2010, Charles E. Owen"
    "\nMIT License"
    "\n"
#endif
#if FEAT_XYMODEM || FEAT_ZMODEM
    "\nX/Ymodem Protocol (https://www.menie.org/georges/embedded/#xmodem)"
    "\nCopyright 2001-2010 Georges Menie"
    "\nCopyright 2018-2023 J.B. Langston"
    "\n3-clause BSD License"
    "\n"
#endif
    "\nFull licenses at https://github.com/jblang/z80ctrl/blob/master/LICENSE.md";

#ifdef __AVR__
/** @brief Initialize the console, bus, peripherals, and filesystem.
 *
 * Enable UART interrupts before printing, register the guest timer with the
 * SD driver, then hand control to cli_start() for the lifetime of the firmware.
 * @return No normal return after control passes to the monitor.
 */
int main(void)
{
    term_init();
    sei(); /* UART output below is interrupt-driven and exceeds its FIFO. */
    printf_P(z80ctrl_banner);
    bus_init();
    iorq_init();
#ifdef SN76489_PORT
    sn76489_mute();
#endif
    mmc_set_timer_hook(dma_timer_tick_100hz);
    ffw_init();
#if FEAT_TMS9918 && defined(TMS_BASE)
    tms_init(TMS_TEXT);
#endif
    cli_start();
}
#endif
