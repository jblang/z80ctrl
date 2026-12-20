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
 * @brief Support for SST39SF0x0 flash.
 */

#ifndef HARDWARE_SST39SF0X0_H
/** @brief Include guard for optional SST flash operations. */
#define HARDWARE_SST39SF0X0_H

#include <stdint.h>

/** @brief Erase a 4 KiB flash sector or all flash in a FEAT_SST_FLASH build.
 * Drive the bus as AVR master with autodetected banking available. Uses fixed erase timing
 * and changes the bank mapping.
 * @param addr Address in the sector. Values above 7FFFFh select full-chip erase.
 */
void sst_erase(uint32_t addr);
/** @brief Program bytes into previously erased flash in a FEAT_SST_FLASH build.
 * The AVR must own the bus with autodetected banking available. Leaves the flash banks selected and
 * waits a fixed interval after each byte.
 * @param addr Physical flash address.
 * @param buf AVR RAM source with len bytes.
 * @param len Number of bytes to program within installed flash.
 */
void sst_write(uint32_t addr, const void* buf, uint32_t len);

#endif