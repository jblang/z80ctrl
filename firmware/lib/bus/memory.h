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

#include "../emulation/emulation_config.h"

#ifndef MEM_BANK_BASE
/** @brief Base I/O port for supported banked memory boards (78h for 2-window, 78h-7Ch for 4-window). */
#define MEM_BANK_BASE 0x78
#endif

/** @brief Memory card type detected behaviorally at startup. */
enum {
    MEM_NONE,        /**< No writable RAM responded at startup. */
    MEM_64K,         /**< Unbanked 64 KiB RAM (or fixed mapping). */
    MEM_512K_RAM,    /**< Two-window 512 KiB banked RAM at MEM_BANK_BASE (78h). */
    MEM_512K_ROM_RAM /**< Four-window 512 KiB ROM + 512 KiB RAM at MEM_BANK_BASE..+4 (78h-7Ch). */
};

/** @brief Compact 8-bit storage type for the detected memory card enum values. */
typedef uint8_t mem_type_t;

/** @brief Memory configuration detected by mem_detect(), or the compiled default before probing. */
extern mem_type_t mem_type;

/** @brief Probe Z80 memory writability and banking behavior without leaving modified bytes behind.
 * Call with the AVR holding the bus. Falls back to MEM_64K if RAM responds without banking,
 * or MEM_NONE if no writable RAM responds.
 * @return Detected memory card type (also stored in @ref mem_type).
 */
mem_type_t mem_detect(void);

/** @brief Return the exclusive physical address limit for the detected memory card.
 * @return 1 MiB for 4-window ROM/RAM, 512 KiB for 2-window RAM, or 64 KiB otherwise.
 */
static inline uint32_t mem_limit(void)
{
#if FEAT_BANKING
    if (mem_type == MEM_512K_ROM_RAM)
        return 0x100000UL;
    if (mem_type == MEM_512K_RAM)
        return 0x80000UL;
#endif
    return 0x10000UL;
}

#if FEAT_BANKING
/** @brief Set one 16 KiB bank on an autodetected 4-window ROM/RAM board.
 * Drive this port with the AVR holding the bus. No-op unless @ref mem_type is MEM_512K_ROM_RAM.
 * @param bank Z80 window index, 0 through 3.
 * @param page Physical 16 KiB page, 0 through 63.
 */
void mem_bank(uint8_t bank, uint8_t page);
/** @brief Map the 64 KiB window containing the physical address.
 * Call with the AVR holding the bus. Maps two 32 KiB pages on MEM_512K_RAM,
 * four consecutive 16 KiB pages on MEM_512K_ROM_RAM, or returns immediately
 * when unbanked.
 * @param addr Physical address whose window to select.
 */
void mem_bank_addr(uint32_t addr);
/** @brief Map the two native PRG 32 KiB RAM pages independently.
 * On ROM/RAM cards each page maps to two consecutive 16 KiB RAM pages.
 * Hold the bus. No-op on unbanked memory.
 * @param banks Low nibble selects 0000h–7FFFh, high nibble selects 8000h–FFFFh.
 */
void mem_bank_native(uint8_t banks);
#else
/** @brief Compile out single-bank selection when banking is disabled. */
#define mem_bank(bank, page)
/** @brief Compile out window selection when banking is disabled. */
#define mem_bank_addr(addr)
/** @brief Compile out native bank selection when banking is disabled. */
#define mem_bank_native(banks) ((void)(banks))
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
 * @param start Destination address.
 * @param offset File position before reading the payload.
 * @param len Maximum payload bytes to copy. Zero selects 1 MiB.
 * @return Low 16 bits of the destination or UINT32_MAX on file operation failure.
 * Use mem_stream_from_file() for a
 * checked transfer with an explicit status and byte count.
 */
uint32_t mem_loadbin(mem_writefunc_t mem_writefunc, char* filename, uint32_t start, uint32_t offset, uint32_t len);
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
