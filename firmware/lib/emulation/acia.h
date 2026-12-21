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
 * @ingroup guest
 * @brief ACIA register pairs and serial attachments.
 */

#ifndef EMULATION_ACIA_H
/** @brief Include guard for the virtual serial interfaces. */
#define EMULATION_ACIA_H

#include <stdbool.h>
#include <stdint.h>
#include "compiler.h"
#include "emulation_config.h"
#include "ff.h"

/** @brief Four serial register pairs. */
#define ACIA_COUNT      4
/** @brief Routing codes also reported by SYS_INFO. */
enum {
    ACIA_UNATTACHED, /**< No attachment. */
    ACIA_UART0,      /**< Physical UART 0. */
    ACIA_UART1,      /**< Physical UART 1. */
    ACIA_FILE        /**< File, or split routing in SYS_INFO. */
};

/** @brief Select the guest transmit endpoint. */
#define ACIA_OUTPUT     0
/** @brief Select the guest receive endpoint. */
#define ACIA_INPUT      1

/** @brief Connect ACIA0 to UART0 at startup. Other pairs start detached. */
void acia_init(void);
/** @brief Per-unit attachment state. Nonzero for an active route or tape reader. */
extern uint8_t acia_attached_units[ACIA_COUNT];
/** @brief Check whether either endpoint of an ACIA unit is attached.
 * @param unit ACIA index (0–3).
 * @return True if either direction is attached or a SIMH reader is active.
 */
static ALWAYS_INLINE bool acia_attached(uint8_t unit)
{
    return acia_attached_units[unit] != 0;
}
/** @brief Reset the controls and sync file outputs, preserving attachments. */
void acia_reset(void);
/** @brief Print receive and transmit attachments for each ACIA. */
void acia_list(void);
/** @brief Report which ACIAs have a dedicated baud setting.
 * @return Two bits per unit, ACIA0 first in bits 0–1. Zero means absent from its default pair,
 * 1 or 2 selects UART0 or UART1 in both directions, 3 means file or split.
 */
uint8_t acia_routes(void);
/** @brief Check a FAT file against active serial attachments.
 * @param file Candidate file.
 * @param writing Whether the new access can modify the file.
 * @return True if either access writes a shared file.
 */
bool acia_conflict(const FIL* file, bool writing);
/** @brief Replace one attachment. Failed opens leave the old one intact.
 * @param port ACIA unit 0–3.
 * @param dir ACIA_INPUT or ACIA_OUTPUT.
 * @param mode ACIA_UART0, ACIA_UART1, ACIA_FILE or ACIA_UNATTACHED.
 * @param filename Path for file input or append output, otherwise NULL.
 * @return True if the requested endpoint is ready or detached as requested.
 */
bool acia_attach(uint8_t port, uint8_t dir, uint8_t mode, const char* filename);
/** @brief Read from the selected virtual unit's input endpoint.
 * UART input returns immediately. Poll the matching status to distinguish
 * an empty receive queue from a received zero byte.
 * @param port Virtual unit 0–3.
 * @return Input byte, 1Ah at file EOF, or zero for an empty UART queue,
 * a file read error, an invalid unit, or an unattached input.
 */
uint8_t acia_read(uint8_t port);
/** @brief Send a byte to the selected virtual unit's output endpoint.
 * UART output can block for FIFO space. File write errors are logged.
 * @param port Virtual unit 0–3.
 * @param data Byte to send. An unattached output discards it.
 */
void acia_write(uint8_t port, uint8_t data);
/** @brief Read emulated 6850 status.
 *
 * - TDRE reports transmit FIFO space.
 * - Deasserting RTS suppresses RX-ready.
 * - RomWBW's generic ACIA driver probes with master reset (0x03), then control 0x02, and expects
 *   (status & 0x0E) == 0x02 on a ready UART.
 * @param port Emulated ACIA 0–3.
 * @return Zero on the first status read after master reset or for an invalid port. Otherwise bit 0
 * indicates RX-ready, bit 1 TX-ready, and bit 7 an enabled RX interrupt.
 * @ingroup guest
 */
uint8_t acia_status(uint8_t port);
/** @brief Store a 6850 control byte for subsequent status reads.
 * @param port Virtual unit 0–3. Other units are ignored.
 * @param data Control byte, including the master reset, RTS, and RX IRQ bits.
 */
void acia_control(uint8_t port, uint8_t data);
#if FEAT_SIMH
/** @brief Mark a reader attach pending before acquiring the guest bus. */
void acia_simh_prepare_read(void);
/** @brief Replace an ACIA1 file endpoint. UART routes are refused. */
bool acia_simh_attach(uint8_t dir, const char* filename);
/** @brief Rewind the ACIA1 reader file. */
void acia_simh_rewind(void);
/** @brief Close an ACIA1 file without altering UART routes. */
bool acia_simh_detach(uint8_t dir);
/** @brief Close SIMH-owned files at session end, preserving failed handles. */
void acia_simh_end(void);
#endif
#endif
