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

/** @file
 * @ingroup utilities
 * @brief Monitor search directories shared by program and support file lookup.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "emulation_config.h"

/** @brief Directory capacity in bytes, including the terminating NUL. */
#define SEARCHPATH_DIR_SIZE 40

/** @brief Get a directory in the monitor search path.
 * @param index Zero-based position in search order.
 * @return Absolute FAT directory, or NULL if the index is outside the active path.
 */
const char* searchpath_get(uint8_t index);
#if FEAT_SEARCH_PATH
/** @brief Replace the monitor search path after validating all its directories.
 * @param[in,out] path Mutable semicolon-separated list, modified in place.
 * @return True on success. On failure the active path stays unchanged.
 */
bool searchpath_set(char* path);
#endif
