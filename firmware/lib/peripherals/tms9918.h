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
 * @ingroup peripherals
 * @brief AVR access to the TMS9918A and shadowing of guest register writes.
 *
 * Direct hardware operations need the AVR to own the Z80 bus. Use the
 * detected data port and its neighboring control port. Video RAM is 16 KiB.
 */

#ifndef HARDWARE_TMS9918_H
/** @brief Include guard for the video interface. */
#define HARDWARE_TMS9918_H

#include <stdint.h>

/** @brief Graphics I with 16 KiB VRAM and display enabled. */
#define TMS_TILE 0xc000
/** @brief Graphics II with 16 KiB VRAM and display enabled. */
#define TMS_BITMAP 0xc002
/** @brief Multicolor mode with 16 KiB VRAM and display enabled. */
#define TMS_MULTICOLOR 0xc800
/** @brief Text mode with 16 KiB VRAM and display enabled. */
#define TMS_TEXT 0xd000
/** @brief 16 KiB VRAM with the display disabled. */
#define TMS_BLANK 0x8000

/** @brief Apply the saved video configuration to the chip.
 * Aligns table addresses for the current graphics mode and clears the interrupt enable bit
 * before programming the registers.
 */
void tms_config();
/** @brief Print the video register shadow and derived table addresses to the console.
 */
void tms_report();
/** @brief Read sequential bytes from video RAM.
 * @param addr Starting VRAM address. Its low 14 bits select the chip address.
 * @param [out] buf AVR RAM destination with room for len bytes.
 * @param len Byte count within the 16 KiB VRAM capacity.
 */
void tms_read(uint32_t addr, void* buf, uint32_t len);
/** @brief Write sequential bytes from AVR RAM to video RAM.
 * @param addr Starting VRAM address, using its low 14 bits.
 * @param buf AVR RAM source with len bytes.
 * @param len Byte count within the 16 KiB VRAM capacity.
 */
void tms_write(uint32_t addr, const void* buf, uint32_t len);
/** @brief Write sequential bytes from AVR program memory to video RAM.
 * @param addr Starting VRAM address, using its low 14 bits.
 * @param buf AVR program-memory source with len bytes.
 * @param len Byte count within the 16 KiB VRAM capacity.
 */
void tms_write_P(uint32_t addr, const void* buf, uint32_t len);
/** @brief Clear VRAM and apply the default tables for the requested video mode.
 * @param mode One of the TMS_* mode constants. Text and tile initialization reload /FONT.BIN. Graphics II and
 * multicolor also initialize their name tables.
 */
void tms_init(uint16_t mode);
/** @brief Capture an external status read and reset the shadow control-write latch.
 * @param data Status byte sampled from the chip during a guest I/O read.
 */
void tms_save_status(uint8_t data);
/** @brief Track a guest byte written to the external control port.
 * @param data First latch byte or second command byte. A register-write command updates
 * the relevant shadow.
 */
void tms_save_reg(uint8_t data);
/** @brief Probe supported video port pairs for a vertical-blank flag transition.
 * The probe reads the status register, which clears its interrupt flag.
 * @return VRAM data port of a responding chip, or one when none is found.
 */
uint8_t tms_detect();

#endif