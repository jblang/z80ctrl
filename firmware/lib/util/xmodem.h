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
 * @ingroup utilities
 * @brief X and Y modem transmit and receive functions.
 */

#ifndef UTIL_XMODEM_H
/** @brief Include guard for X/Ymodem transfers. */
#define UTIL_XMODEM_H

#include "ff.h"

/** @brief Receive XMODEM or a YMODEM batch from raw UART 0 into FAT files.
 *
 * Use from foreground code with UART interrupts enabled. Keep the console
 * idle for the duration of the transfer.
 *
 * Uses CRC with checksum fallback. A YMODEM length trims final block padding and detects a
 * short file. Destinations are created or overwritten. Completed or partial files can
 * remain on failure.
 * @param argc Number of local filename overrides, excluding the monitor command.
 * @param argv Filename overrides in transfer order. Later files use the YMODEM header name
 * or NONAME for XMODEM.
 * @return Accepted payload bytes including padding, saturated at INT_MAX. Returns -1 for
 * remote cancellation, -2 for synchronization failure, -3 for exhausted packet retries, or
 * -4 for a file error.
 */
int xm_receive(int argc, char* argv[]);
/** @brief Send an open FatFs stream over raw UART 0 using XMODEM.
 *
 * Use from foreground code with UART interrupts enabled. Keep the console
 * idle for the duration of the transfer.
 *
 * The stock build sends 1 KiB packets. The receiver selects CRC or checksum at
 * synchronization. A final short packet starts its padding with Ctrl-Z and fills the rest
 * with zeroes. A failure may leave the source position advanced.
 * @param file Caller-owned file opened for reading, positioned at the first byte to send.
 * @return Acknowledged packet payload bytes including padding, saturated at INT_MAX.
 * Returns -1 for remote cancellation, -2 for synchronization failure, -4 for a read or
 * transmit failure, or -5 when EOT is unacknowledged.
 */
int xm_transmit(FIL* file);

#endif
