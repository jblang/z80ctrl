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
 * @brief XMODEM transmission and X/YMODEM reception over raw UART 0.
 *
 * Run transfers in foreground code with UART interrupts enabled and the
 * console idle. Both calls block until completion or failure.
 *
 * | Behavior | Receive | Transmit |
 * | --- | --- | --- |
 * | Integrity check | CRC with checksum fallback | Receiver selects CRC or checksum |
 * | File length | YMODEM length trims padding and detects a short file | Stock build sends 1 KiB packets |
 * | Final padding | XMODEM retains padding | Ctrl-Z followed by zeroes |
 * | Failure | Completed or partial files may remain | Source position may have advanced |
 *
 * Successful byte counts include packet padding and saturate at INT_MAX.
 * See each function for its file ownership and error codes.
 */

#ifndef UTIL_XMODEM_H
/** @brief Include guard for X/Ymodem transfers. */
#define UTIL_XMODEM_H

#include <stdbool.h>
#include "ff.h"

#ifndef XMODEM_TX_SIZE
/** @brief XMODEM transmit payload in bytes. Reception accepts both sizes. */
#define XMODEM_TX_SIZE 1024
#endif
#if XMODEM_TX_SIZE != 128 && XMODEM_TX_SIZE != 1024
#error "XMODEM_TX_SIZE must be 128 or 1024"
#endif

/** @brief Read a raw byte from UART 0, polling at one-millisecond intervals.
 * @param timeout Approximate timeout in milliseconds, or zero for an indefinite wait.
 * @return Unsigned byte as int, or -2 on timeout.
 */
int modem_read_byte(uint16_t timeout);

/** @brief Write a raw byte to UART 0.
 * @param c Byte to enqueue without terminal conversion.
 */
void modem_put_byte(uint8_t c);

/** @brief Read the optional decimal file length from YMODEM or ZMODEM metadata.
 * @param payload Header bytes starting with a NUL-terminated name.
 * @param length Available payload bytes.
 * @param size_known Receives whether a length was present.
 * @param size Receives the length, or zero if absent.
 * @return False for a malformed field or a length that will not fit FSIZE_t.
 */
bool modem_file_info(const uint8_t* payload, size_t length,
                     bool* size_known, FSIZE_t* size);

/** @brief Receive XMODEM or a YMODEM batch from raw UART 0 into FAT files.
 *
 * Creates or overwrites each destination. See this file's transfer overview.
 * @param argc Number of local filename overrides, excluding the monitor command.
 * @param argv Filename overrides in transfer order. Later files use the YMODEM header name
 * or NONAME for XMODEM.
 * @return Accepted payload bytes including padding, saturated at INT_MAX.
 * @retval -1 Remote cancellation.
 * @retval -2 Synchronization failure.
 * @retval -3 Packet retries exhausted.
 * @retval -4 File error.
 */
int xm_receive(int argc, char* argv[]);
/** @brief Send an open FatFs stream over raw UART 0 using XMODEM.
 *
 * Leaves the caller's file open. See this file's transfer overview.
 * @param file Caller-owned file opened for reading, positioned at the first byte to send.
 * @return Acknowledged packet payload bytes including padding, saturated at INT_MAX.
 * @retval -1 Remote cancellation.
 * @retval -2 Synchronization failure.
 * @retval -4 Read or transmit failure.
 * @retval -5 EOT was not acknowledged.
 */
int xm_transmit(FIL* file);

#endif
