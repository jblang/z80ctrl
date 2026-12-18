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
 * @ingroup bus
 * @brief Bank selection, Z80 memory transfers, and memory dump interfaces.
 *
 * The AVR must own the bus for direct memory transfers. Use the unbanked
 * calls to access guest addresses in the current mapping. Use the banked
 * calls for monitor offsets relative to base_addr. A banked transfer
 * selects each 64 KiB window in turn and leaves the last one selected.
 */

#ifndef HARDWARE_MEMORY_H
/** @brief Include guard for the memory transfer interface. */
#define HARDWARE_MEMORY_H
#include <stdint.h>

#if defined(BANK_PORT) || defined(BANK_BASE)
/** @brief Set one 16 KiB bank on a BANK_BASE board.
 * Drive this port with the AVR holding the bus. The implementation is
 * available in BANK_BASE builds.
 * @param bank Z80 window index, 0 through 3.
 * @param page Physical 16 KiB page, 0 through 63.
 */
void mem_bank(uint8_t bank, uint8_t page);
/** @brief Map the 64 KiB window containing the physical address.
 * Call with the AVR holding the bus. The classic bank register maps two
 * 32 KiB pages. BANK_BASE maps four consecutive 16 KiB pages.
 * @param addr Physical address whose window to select.
 */
void mem_bank_addr(uint32_t addr);
#else
/** @brief Compile out single-bank selection on a build with fixed memory mapping. */
#define mem_bank(bank, page)
/** @brief Compile out window selection on a build with fixed memory mapping. */
#define mem_bank_addr(addr)
#endif

/** @brief Read a short buffer in the current Z80 bank mapping.
 * @param addr First guest address. Reads wrap from FFFFh to 0000h.
 * @param[out] buf Destination in AVR RAM.
 * @param len Byte count. Zero skips the transfer. Use mem_read() for 64 KiB.
 */
void mem_read16(uint16_t addr, void* buf, uint16_t len);
/** @brief Write a short buffer in the current Z80 bank mapping.
 * @param addr First guest address. Writes wrap from FFFFh to 0000h.
 * @param buf Source in AVR RAM.
 * @param len Byte count. Zero skips the transfer. Use mem_write() for 64 KiB.
 */
void mem_write16(uint16_t addr, const void* buf, uint16_t len);

/** @brief Read Z80 memory in the current bank mapping.
 * @param addr Guest address. Its low 16 bits select the start.
 * @param[out] buf RAM buffer with room for len bytes.
 * @param len Byte count up to 64 KiB. Zero skips the transfer. The guest
 * address wraps from FFFFh to 0000h within the current mapping.
 */
void mem_read(uint32_t addr, void* buf, uint32_t len);
/** @brief Write AVR RAM bytes into Z80 memory in the current bank mapping.
 * @param addr Guest address. Its low 16 bits select the start.
 * @param buf Source buffer in AVR RAM.
 * @param len Byte count up to 64 KiB, with the same wrap behavior as mem_read().
 */
void mem_write(uint32_t addr, const void* buf, uint32_t len);
/** @brief Write AVR program-memory bytes in the current Z80 bank mapping.
 * @param addr Guest address. Its low 16 bits select the start.
 * @param buf Source buffer in AVR program memory.
 * @param len Byte count up to 64 KiB, with the same wrap behavior as mem_read().
 */
void mem_write_P(uint32_t addr, const void* buf, uint32_t len);

/** @brief Read banked Z80 memory across window boundaries.
 * @param addr Offset relative to base_addr.
 * @param[out] buf RAM buffer with room for len bytes.
 * @param len Number of bytes to read. Zero skips the transfer. The range
 * must fit in the installed memory after adding base_addr.
 */
void mem_read_banked(uint32_t addr, void* buf, uint32_t len);
/** @brief Write AVR RAM bytes into banked Z80 memory across window boundaries.
 * @param addr Offset relative to base_addr.
 * @param buf Source buffer in AVR RAM.
 * @param len Number of bytes to write. The range requirements are those of mem_read_banked().
 */
void mem_write_banked(uint32_t addr, const void* buf, uint32_t len);
/** @brief Write AVR program-memory bytes into banked Z80 memory.
 * @param addr Offset relative to base_addr.
 * @param buf Source buffer in AVR program memory.
 * @param len Number of bytes to write. The range requirements are those of mem_read_banked().
 */
void mem_write_banked_P(uint32_t addr, const void* buf, uint32_t len);

/** @brief Fill the supplied AVR RAM buffer from the device at an address.
 * Arguments are the start address, destination buffer, and byte count.
 * The caller provides the ownership or device state needed by the reader.
 */
typedef void (*mem_readfunc_t)(uint32_t, void*, uint32_t);
/** @brief Copy bytes from the supplied AVR RAM buffer to the device at an address.
 * Arguments are the start address, source buffer, and byte count.
 * The writer consumes the bytes before returning and has no error return.
 * The caller provides the ownership or device state needed by the writer.
 */
typedef void (*mem_writefunc_t)(uint32_t, const void*, uint32_t);
/** @brief Load a binary file using the supplied destination writer.
 * @param mem_writefunc Callback for banked RAM, video RAM, or flash. Set up
 * the bus or device as required by the callback before calling.
 * @param filename Input path on FAT.
 * @param start Destination address. A negative value reads a two-byte
 * little-endian destination from the file after seeking.
 * @param offset File position before reading the optional address and payload.
 * @param len Maximum payload bytes to copy. Zero selects 1 MiB.
 * @return Low 16 bits of the destination or UINT32_MAX on open failure.
 * A header read error returns zero. Use mem_stream_from_file() for a
 * checked transfer with an explicit status and byte count.
 */
uint32_t mem_loadbin(mem_writefunc_t mem_writefunc, char* filename, int32_t start, uint32_t offset, uint32_t len);
/** @brief Write a binary file using the supplied source reader.
 * Creates or truncates the file. A write error can leave a partial file.
 * @param mem_readfunc Callback for the source memory. Set up the bus or
 * device as required by the callback before calling.
 * @param filename Destination path on FAT.
 * @param start First address to pass to the callback.
 * @param len Number of bytes to read and store.
 */
void mem_savebin(mem_readfunc_t mem_readfunc, char* filename, uint32_t start, uint32_t len);

#endif
