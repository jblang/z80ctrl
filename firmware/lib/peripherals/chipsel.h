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
 * @brief SPI device select IDs and board selection interface.
 */
#ifndef CHIPSEL_H
/** @brief Include guard for board SPI device selects. */
#define CHIPSEL_H

/** @brief Board device selection. The numbers also encode the classic decoder address. */
typedef enum {
    CS_IOX = 0, /**< Select the MCP23S17 bus and external expanders. */
    CS_MMC = 1, /**< Select the SD/MMC socket. */
    CS_RTC = 2, /**< Select the RTC path. */
    CS_IDLE = 3 /**< Classic selects AUXCS2. DB releases all selects. */
} chipsel_t;

/** @brief Set an idle latch value before enabling the board's select outputs.
 */
void cs_init(void);
/** @brief Assert the device's select through the classic decoder or DB GPIO.
 * Complete the current exchange before switching devices. The DB backend releases the
 * previous select before asserting the new one.
 * @param device Device to select, or CS_IDLE for the board idle state.
 */
void cs_activate(chipsel_t device);

#endif
