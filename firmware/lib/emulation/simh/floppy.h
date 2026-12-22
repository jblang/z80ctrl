/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2003 J.B. Langston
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
 * @brief Altair 88-DISK ports, status bits, and controller entry points.
 */

#ifndef EMULATION_FLOPPY_H
/** @brief Include guard for the Altair controller interface. */
#define EMULATION_FLOPPY_H

#include <stdint.h>
#include "ff.h"

/** @brief Flush pending data and drop cached bytes before syncing or closing an image.
 * @param unit Image slot. Other slots leave the current transfer alone.
 * @return FR_OK or a write error. On failure the caller must leave the file open.
 */
FRESULT simh_floppy_flush(uint8_t unit);
/** @brief Clear the selected drive's transfer state after a successful close.
 * @param unit Slot whose image has just been closed.
 */
void simh_floppy_closed(uint8_t unit);

/** @brief Load CP/M system sectors from unit zero into banked Z80 memory.
 * Call with the AVR holding the bus and a valid boot image mounted.
 * Booting an AltairZ80 image also copies the bootstrap its BIOS expects to FF00h.
 * @return One when the loader finishes, or zero for no mount, incompatible
 * media or an I/O failure.
 */
int simh_floppy_bootload(void);
/** @brief Flush and close a drive image and invalidate its selected sector on success.
 * @param drv Drive number, 0 through 7.
 */
void simh_floppy_unmount(uint8_t drv);
/** @brief Mount an image and preserve the head state for a floppy swap.
 * Uses simh_image_mount() with default geometry. Only a floppy in the
 * currently selected slot inherits the previous head state.
 * @param drv Drive number, 0 through 7.
 * @param filename Image path on FAT.
 * @return One on success, or zero if the drive or image cannot be mounted.
 */
uint8_t simh_floppy_mount(uint8_t drv, const char* filename);
/** @brief Change the active drive after flushing its pending write.
 * @param newdrv Drive number, or a value above seven to deselect.
 * If the flush fails the current selection remains active.
 */
void simh_floppy_select(uint8_t newdrv);
/** @brief Read the selected drive's active-low status bits.
 * @return Active-low controller status, or FFh with no selected or mounted drive.
 */
uint8_t simh_floppy_status(void);
/** @brief Apply head movement, head load/unload, or write preparation.
 * @param cmd Controller command bits. A pending write is flushed first.
 * Empty drives ignore commands. Write preparation requires writable media
 * and a sector that fits within the fixed image size.
 */
void simh_floppy_control(uint8_t cmd);
/** @brief Advance the sector on a mounted drive with a loaded head and report its number.
 * @return Sector number in bits 1–5, zero when inactive, or FFh on flush failure.
 */
uint8_t simh_floppy_sector(void);
/** @brief Stage a byte after the guest has prepared a sector write.
 * @param data Sector byte. The extra write after 137 bytes flushes the sector.
 */
void simh_floppy_write(uint8_t data);
/** @brief Read the next byte from the current sector cache.
 * @return Sector byte, zero after a short sector read or with no selected drive,
 * or FFh for an unavailable sector. A failed sector transfer reads as
 * 137 FFh bytes unless the guest repositions the drive first.
 */
uint8_t simh_floppy_read(void);

#endif
