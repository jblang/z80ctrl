/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2026 J.B. Langston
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
 * @brief Selector and data registers of the z80ctrl block. DMA uses dma.h.
 */

#ifndef EMULATION_CTRL_PORTS_H
/** @brief Include guard for the z80ctrl ports. */
#define EMULATION_CTRL_PORTS_H
#include <stdint.h>

/** @brief Read back the current selector.
 * @return Last selector written, including invalid selectors.
 */
uint8_t ctrl_sel_read(void);
/** @brief Select a function and discard pending SPI bytes.
 * @param data Packed selector.
 */
void ctrl_sel_write(uint8_t data);
/** @brief Read a byte from the selected function.
 * @return Selected byte or FFh if unavailable.
 */
uint8_t ctrl_dat_read(void);
/** @brief Write a byte to the selected function.
 * @param data Byte from the guest.
 */
void ctrl_dat_write(uint8_t data);
/** @brief Reset guest selector and IOX settings and discard pending snapshots and transfers. */
void ctrl_ports_reset(void);
#endif
