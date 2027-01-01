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
 * @ingroup utilities
 * @brief String parsing, formatting and bounded filename extension interfaces.
 */

#ifndef UTIL_STRING_H
/** @brief Include guard for the string utilities. */
#define UTIL_STRING_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "harvard.h"

/** @brief Offsets that map nibble values 10–15 to the requested letter case. */
enum {
    HEX_UPPER = 'A' - 10, /**< Uppercase A–F for Intel HEX records. */
    HEX_LOWER = 'a' - 10  /**< Lowercase a–f for disassembled operands. */
};

/** @brief Append two hexadecimal digits, high nibble first, without a terminator.
 * @param output Cursor with room for two characters.
 * @param value Byte to format.
 * @param letter_offset HEX_UPPER or HEX_LOWER.
 * @return Cursor immediately after the two digits.
 */
char* append_hex_byte(char* output, uint8_t value, uint8_t letter_offset);

/** @brief Append a filename suffix unless it is already present, ignoring case.
 * @param dest Nonoverlapping destination buffer.
 * @param capacity Destination capacity in bytes including the NUL.
 * @param name NUL-terminated filename in RAM.
 * @param suffix NUL-terminated suffix in program memory.
 * @return One on success or zero if the result will not fit. On failure dest is untouched.
 */
uint8_t filename_with_suffix(char* dest, size_t capacity, const char* name, PGM_P suffix);
/** @brief Find an entry in a packed table of NUL-terminated program-memory strings.
 * @param str Table start.
 * @param count Number of entries to skip. The caller guarantees the requested entry
 * exists.
 * @return Pointer to the requested entry in program memory.
 */
const char* skip_strings(const char* str, uint8_t count);
/** @brief Parse a complete unsigned decimal or hexadecimal argument.
 * @param text NUL-terminated text. Leading and trailing whitespace and an optional leading
 * plus are allowed.
 * @param base 10 for decimal or 16 for hexadecimal. Hexadecimal accepts a 0x prefix.
 * @param max Largest accepted value, inclusive.
 * @param out Destination assigned on success.
 * @return True on success. Invalid syntax, overflow, or a value above max returns false.
 */
bool parse_uint(const char* text, uint8_t base, uint32_t max, uint32_t* out);
/** @brief Parse an unsigned argument and print a monitor diagnostic on failure.
 * @param text NUL-terminated number text.
 * @param base 10 or 16, as for parse_uint().
 * @param max Largest accepted value, inclusive.
 * @param out Destination assigned on success.
 * @return True on success.
 */
bool parse_uint_err(const char* text, uint8_t base, uint32_t max, uint32_t* out);
/** @brief Parse two hexadecimal addresses as an inclusive ascending range.
 * @param s1 Start address text.
 * @param s2 End address text.
 * @param max Largest accepted value, inclusive.
 * @param start Parsed first address.
 * @param end Parsed last address.
 * @return True for a valid range. Failure prints a diagnostic and may leave either
 * successfully parsed output assigned.
 */
bool parse_addr_range(const char* s1, const char* s2, uint32_t max, uint32_t* start, uint32_t* end);
/** @brief Look for a case-insensitive match in a packed program-memory string table.
 * @param text NUL-terminated search string in RAM.
 * @param packed_list Consecutive NUL-terminated entries in program memory.
 * @param count Number of entries to inspect. Use at most 128 to keep valid indices
 * nonnegative.
 * @return Zero-based index of the first match, or -1 if absent.
 */
int8_t find_pgm_string(const char* text, PGM_P packed_list, uint8_t count);

/** @brief Callback matching one short Unix option character.
 * @param flag Option character following `-`.
 * @param ctx Caller-owned option state.
 * @return True if the option was recognized and handled.
 */
typedef bool (*opt_unix_fn)(char flag, void* ctx);
/** @brief Callback matching one DOS switch body following `/`.
 * @param spec Switch text after `/` (contains no separator, dot, or wildcard).
 * @param ctx Caller-owned option state.
 * @return True if the token matched a known switch and was handled.
 */
typedef bool (*opt_dos_fn)(const char* spec, void* ctx);
/** @brief Parse Unix short options and compact positional arguments in place.
 * Supports combined flags (such as `-la`) and `--` to end option parsing.
 * Bare `-` is preserved as a positional argument.
 * @param argc Original argument count including command name.
 * @param[in,out] argv Argument vector, compacted to `argv[1..result-1]` and NULL-terminated.
 * @param match Callback invoked for each flag character.
 * @param ctx Caller-owned option state passed to match.
 * @return New argc on success, or -1 after printing a diagnostic for an invalid option.
 */
int parse_unix_opts(int argc, char* argv[], opt_unix_fn match, void* ctx);
/** @brief Parse DOS `/` switches and compact positional arguments in place.
 * Bare `/`, tokens containing `/`, `\`, `.`, `*`, or `?`, and tokens not accepted
 * by match remain positional paths. `--` ends switch parsing.
 * @param argc Original argument count including command name.
 * @param[in,out] argv Argument vector, compacted to `argv[1..result-1]` and NULL-terminated.
 * @param match Callback invoked with the switch body after `/`.
 * @param ctx Caller-owned option state passed to match.
 * @return New argc after consuming matched switches.
 */
int parse_dos_opts(int argc, char* argv[], opt_dos_fn match, void* ctx);
/** @brief Parse single-letter boolean Unix `-` flags or DOS `/` switches into a bitmask.
 * Sets bit `i` of `*mask` when the `i`-th character in `flags` matches. Unix matching is
 * case-sensitive; DOS matching is case-insensitive and expects lowercase `flags`.
 * @param argc Original argument count including command name.
 * @param[in,out] argv Argument vector, compacted to `argv[1..result-1]` and NULL-terminated.
 * @param dos True for DOS `/` switches, false for Unix `-` flags.
 * @param flags NUL-terminated PROGMEM string of recognized single-letter flag characters.
 * @param[out] mask Receives the bitmask of matched flags.
 * @return New argc on success, or -1 after printing a diagnostic for an invalid Unix flag.
 */
int parse_flag_opts(int argc, char* argv[], bool dos, PGM_P flags, uint8_t* mask);

/** @brief Parse an unsigned hexadecimal argument.
 * @param text NUL-terminated number text.
 * @param max Largest accepted value, inclusive.
 * @param out Destination assigned on success.
 * @return True on success.
 */
bool parse_hex(const char* text, uint32_t max, uint32_t* out);

/** @brief Parse an unsigned decimal argument.
 * @param text NUL-terminated number text.
 * @param max Largest accepted value, inclusive.
 * @param out Destination assigned on success.
 * @return True on success.
 */
bool parse_dec(const char* text, uint32_t max, uint32_t* out);

/** @brief Parse an unsigned hexadecimal argument with a monitor diagnostic on failure.
 * @param text NUL-terminated number text.
 * @param max Largest accepted value, inclusive.
 * @param out Destination assigned on success.
 * @return True on success.
 */
bool parse_hex_err(const char* text, uint32_t max, uint32_t* out);

/** @brief Parse an unsigned decimal argument with a monitor diagnostic on failure.
 * @param text NUL-terminated number text.
 * @param max Largest accepted value, inclusive.
 * @param out Destination assigned on success.
 * @return True on success.
 */
bool parse_dec_err(const char* text, uint32_t max, uint32_t* out);

/** @brief Convert a byte into a printable ASCII display character.
 * @param c Byte to display.
 * @param fallback Replacement for values outside ASCII 20h–7Eh.
 * @return Original character or fallback.
 */
static inline char printable_char(uint8_t c, char fallback)
{
    return (0x20 <= c && c <= 0x7e) ? (char)c : fallback;
}

#endif
