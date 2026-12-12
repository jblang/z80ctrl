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
 * @brief IOX data port and per-channel state.
 */

#ifndef EMULATION_CHANNEL_IOX_H
/** @brief Include guard for the IOX channel backend. */
#define EMULATION_CHANNEL_IOX_H

#include <stdint.h>

/** @brief Read the selected function without advancing the selector.
 * @param idx Channel index.
 * @param reg Packed selector.
 * @return Selected byte or FFh for an unavailable function.
 */
uint8_t channel_iox_read(uint8_t idx, uint8_t reg);
/** @brief Write the selected function.
 * @param idx Channel index.
 * @param reg Packed selector.
 * @param data Byte from the data port.
 */
void channel_iox_write(uint8_t idx, uint8_t reg, uint8_t data);
/** @brief Discard pending SPI bytes, snapshots and NVRAM index on rebind.
 * @param idx Channel being rebound.
 */
void channel_iox_rebind(uint8_t idx);

#endif
