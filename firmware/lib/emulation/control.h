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
 * @brief Command and data ports of the native control interface.
 */
#pragma once
#include <stdint.h>

/** @brief Native CTRL/DATA wire revision. */
#define CONTROL_REVISION 1
/** @brief Number of bytes in the fixed SYSINFO reply. */
#define CONTROL_SYSINFO_SIZE 53

/** @brief Read the stream byte count.
 * @return Remaining operand bytes plus reply bytes.
 */
uint8_t control_sel_read(void);
/** @brief Cancel the current stream and select a command.
 * @param data New CTRL opcode.
 */
void control_sel_write(uint8_t data);
/** @brief Read one DATA reply byte.
 * @return Next reply byte, or FFh when no reply remains.
 */
uint8_t control_dat_read(void);
/** @brief Accept one DATA operand byte.
 * @param data Next operand byte; ignored when no operands remain.
 */
void control_dat_write(uint8_t data);
/** Reset framing and all per-session settings. */
void control_reset(void);

#ifdef Z80CTRL_HOST
/** Inject a failed request into the host benchmark. */
void control_mock_fail_reply(void);
#endif
