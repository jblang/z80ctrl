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
 * @brief MSX keyboard emulation.
 */

#ifndef EMULATION_MSXKEY_H
/** @brief Include guard for the MSX keyboard ports. */
#define EMULATION_MSXKEY_H

#ifndef MSX_KEY_BASE
/** @brief Base port of the emulated MSX keyboard matrix. */
#define MSX_KEY_BASE 0xA9
#endif

/** @brief Port for reading the current row's active-low columns. */
#define MSX_KEY_COL MSX_KEY_BASE
/** @brief Port for writing the four-bit keyboard row selector. */
#define MSX_KEY_ROW MSX_KEY_BASE + 1

/** @brief Translate the next byte from UART0 into an MSX key scan.
 * A modified key spans modifier, key, and modifier scans before the byte
 * is consumed. Available with FEAT_MSX_KEY.
 * @return Active-low column bits for the selected row, or FFh for no key.
 */
uint8_t msxkey_scanrow(void);
/** @brief Select the row for future column scans.
 * @param row Guest row selector. The low four bits select the row.
 */
void msxkey_setrow(uint8_t row);

#endif