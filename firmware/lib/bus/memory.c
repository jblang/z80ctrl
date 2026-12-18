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
 * @brief Page and bank switching and AVR transfers to and from Z80 memory.
 */

#include <avr/cpufunc.h>
#include <stdbool.h>
#include <stdlib.h>

#include "compiler.h"
#include "ffwrap.h"
#include "harvard.h"

#include "bus.h"
#include "io.h"
#include "memory.h"
#include "memstream.h"

uint32_t base_addr = 0;

#ifdef BANK_PORT
/** @brief Packed bank register with one 32 KiB page selector per nibble. */
uint8_t mem_banks = 0;

void mem_bank_addr(uint32_t addr)
{
    mem_banks = (addr >> 15) & 0x0e;
    mem_banks |= (mem_banks + 1) << 4;
    io_out(BANK_PORT, mem_banks);
}
#elif defined(BANK_BASE)
/** @brief Port that enables the RomWBW bank registers. */
#define BANK_ENABLE (BANK_BASE + 4)
/** @brief Cached 16 KiB page selector for each of the four guest windows. */
uint8_t mem_banks[] = { 0, 0, 0, 0 };
void mem_bank(uint8_t bank, uint8_t addr)
{
    bank &= 3;
    addr &= 0x3f;
    io_out(BANK_ENABLE, 1);
    io_out(BANK_BASE + bank, addr);
    mem_banks[bank] = addr;
}

void mem_bank_addr(uint32_t addr)
{
    uint8_t page = (addr >> 14) & 0x3c; /* First 16 KiB page of this 64 KiB window. */
    /* i indexes each of the four guest windows. */
    for (uint8_t i = 0; i < 4; i++)
        mem_bank(i, page + i);
}
#endif

/** @brief Read consecutive bytes from the currently selected address page.
 * The caller holds the bus, selects the high address byte and asserts /MREQ.
 * @param start First low address byte.
 * @param end Inclusive final low address byte within this page.
 * @param[out] buf AVR RAM buffer for end minus start plus one byte.
 */
void mem_read_page(uint8_t start, uint8_t end, void* buf)
{
    if (GET_BUSACK)
        return;
    uint8_t* bytebuf = buf; /* Destination cursor advanced once per bus read. */
    uint8_t stop = end + 1;
    DATA_INPUT;
    RD_LO;
    do {
        ADDRLO_WRITE(start);
        _NOP();
        _NOP();
        *bytebuf++ = DATA_READ;
        start++;
    } while (start != stop);
    RD_HI;
}

/** @brief Generate a page writer for a particular AVR source address space.
 * @param name Function name.
 * @param read_byte Operation that reads the source byte at the cursor.
 * The generated writer advances bytebuf, a cursor in the source buffer.
 */
#define DEFINE_MEM_WRITE_PAGE(name, read_byte)             \
    void name(uint8_t start, uint8_t end, void* buf)       \
    {                                                      \
        if (GET_BUSACK)                                    \
            return;                                        \
        const uint8_t* bytebuf = buf;                      \
        uint8_t stop = end + 1;                            \
        DATA_OUTPUT;                                       \
        do {                                               \
            ADDRLO_WRITE(start);                           \
            DATA_WRITE(read_byte(bytebuf++));              \
            WR_LO;                                         \
            WR_HI;                                         \
            start++;                                       \
        } while (start != stop);                           \
        DATA_INPUT;                                        \
    }

/** @brief Read a source byte through an AVR RAM pointer. */
#define MEM_READ_RAM(p) (*(p))

/** @fn void mem_write_page(uint8_t start, uint8_t end, void* buf)
 * @brief Write AVR RAM bytes to the currently selected Z80 page.
 * The caller holds the bus, selects the high address byte and asserts /MREQ.
 * @param start First low address byte.
 * @param end Inclusive final low address byte within this page.
 * @param buf Source bytes in AVR RAM.
 */
DEFINE_MEM_WRITE_PAGE(mem_write_page, MEM_READ_RAM)
/** @fn void mem_write_page_P(uint8_t start, uint8_t end, void* buf)
 * @brief Write AVR program-memory bytes to the currently selected Z80 page.
 * The caller holds the bus, selects the high address byte and asserts /MREQ.
 * @param start First low address byte.
 * @param end Inclusive final low address byte within this page.
 * @param buf Source bytes in AVR program memory.
 */
DEFINE_MEM_WRITE_PAGE(mem_write_page_P, pgm_read_byte)

/** @brief Transfer a span within a selected 256-byte guest address page.
 * Arguments are first and last low address bytes and the current buffer cursor.
 */
typedef void (*pagefunc_t)(uint8_t, uint8_t, void*);

/** @brief Transfer an inclusive range using the current bank mapping.
 * Hold the bus before calling. The routine drives /MREQ and each high
 * address byte, and the callback handles the low address and data lines.
 * @param start First guest address.
 * @param end Last guest address. A lower end selects a range wrapping through zero.
 * @param pagefunc Callback for each single-page span.
 * @param buf Transfer buffer consumed or filled consecutively by the callback.
 */
void mem_iterate(uint16_t start, uint16_t end, pagefunc_t pagefunc, void* buf)
{
    if (GET_BUSACK)
        return;
    uint8_t* bytebuf = buf; /* Buffer cursor at the first byte of each page span. */
    /* starthi tracks the selected page. startlo is the first partial-page
     * offset, and endhi and endlo identify the final page and byte. */
    uint8_t starthi = start >> 8;
    uint8_t startlo = start & 0xff;
    uint8_t endhi = end >> 8;
    uint8_t endlo = end & 0xff;
    MREQ_LO_ADDRHI(starthi);
    if (starthi == endhi && startlo <= endlo) {
        pagefunc(startlo, endlo, bytebuf);
    } else {
        pagefunc(startlo, 0xff, bytebuf);
        bytebuf += 0x100 - startlo;
        starthi++;
        // The page index wraps with the 16-bit guest address.
        while (starthi != endhi) {
            ADDRHI_WRITE(starthi++);
            pagefunc(0, 0xff, bytebuf);
            bytebuf += 0x100;
        }
        ADDRHI_WRITE(starthi);
        pagefunc(0, endlo, bytebuf);
    }
    MREQ_HI;
}

/* Keep address and count arithmetic 16-bit on the guest DMA path. */
void mem_read16(uint16_t addr, void* buf, uint16_t len)
{
    if (len)
        mem_iterate(addr, addr + len - 1, mem_read_page, buf);
}

/** @brief Write a nonempty span within a single 256-byte guest page.
 * Hold the bus before calling.
 * @param addr First guest address.
 * @param buf Source bytes in AVR RAM.
 * @param endlo Inclusive final low address byte within the selected page.
 */
static NOINLINE void mem_write_single_page(uint16_t addr, const void* buf, uint8_t endlo)
{
    if (GET_BUSACK)
        return;
    MREQ_LO_ADDRHI(addr >> 8);
    mem_write_page(addr & 0xff, endlo, (void*)buf);
    MREQ_HI;
}

void mem_write16(uint16_t addr, const void* buf, uint16_t len)
{
    if (!len)
        return;
    uint8_t startlo = addr & 0xff;
    if (len <= (uint16_t)(0x100u - startlo)) {
        mem_write_single_page(addr, buf, startlo + (uint8_t)(len - 1));
        return;
    }
    mem_iterate(addr, addr + len - 1, mem_write_page, (void*)buf);
}

/** @brief Transfer an inclusive range using successive 64 KiB bank windows.
 * Hold the Z80 bus for the whole call.
 * @param start First address relative to base_addr.
 * @param end Last address relative to base_addr.
 * @param pagefunc Page callback passed to mem_iterate().
 * @param buf Transfer buffer advanced after each bank window.
 */
void mem_iterate_banked(uint32_t start, uint32_t end, pagefunc_t pagefunc, void* buf)
{
    if (GET_BUSACK)
        return;
    start += base_addr;
    end += base_addr;
    uint8_t* bytebuf = buf; /* Cursor at the first byte for this bank window. */
    while ((start >> 16) != (end >> 16)) {
        mem_bank_addr(start);
        mem_iterate(start, UINT16_MAX, pagefunc, bytebuf);
        uint32_t count = 0x10000UL - (uint16_t)start; /* Bytes through this window's end. */
        bytebuf += count;
        start += count;
    }
    mem_bank_addr(start);
    mem_iterate(start, end, pagefunc, bytebuf);
}

/** @brief Route a nonempty memory transfer to the appropriate iterator.
 * @param addr Guest address or base-relative address according to banked.
 * @param buf Transfer buffer in the AVR address space expected by pagefunc.
 * @param len Byte count. The iterator receives inclusive endpoints.
 * @param pagefunc Page reader or writer.
 * @param banked Select windows as needed for a base-relative transfer.
 */
static void mem_transfer(uint32_t addr, void* buf, uint32_t len, pagefunc_t pagefunc, bool banked)
{
    if (len == 0)
        return;
    if (banked)
        mem_iterate_banked(addr, addr + len - 1, pagefunc, buf);
    else
        mem_iterate(addr, addr + len - 1, pagefunc, buf);
}

void mem_read(uint32_t addr, void* buf, uint32_t len)
{
    mem_transfer(addr, buf, len, mem_read_page, false);
}

void mem_write(uint32_t addr, const void* buf, uint32_t len)
{
    mem_transfer(addr, (void*)buf, len, mem_write_page, false);
}

void mem_write_P(uint32_t addr, const void* buf, uint32_t len)
{
    mem_transfer(addr, (void*)buf, len, mem_write_page_P, false);
}

void mem_read_banked(uint32_t addr, void* buf, uint32_t len)
{
    mem_transfer(addr, buf, len, mem_read_page, true);
}

void mem_write_banked(uint32_t addr, const void* buf, uint32_t len)
{
    mem_transfer(addr, (void*)buf, len, mem_write_page, true);
}

void mem_write_banked_P(uint32_t addr, const void* buf, uint32_t len)
{
    mem_transfer(addr, (void*)buf, len, mem_write_page_P, true);
}

uint32_t mem_loadbin(mem_writefunc_t mem_writefunc, char* filename, int32_t start, uint32_t offset, uint32_t len)
{
    FIL fil;               /* FAT source file opened for this load. */
    UINT br;               /* Actual bytes read for an optional address header. */
    uint8_t buf[512];       /* Scratch between file reads and the destination writer. */
    uint16_t load = start; /* Returned address, replaced by the file header when used. */
    if (len == 0)
        len = 0x100000;
    if (ffw_open(&fil, NULL, filename, FA_READ) != FR_OK)
        return -1;
    if (ffw_seek(&fil, offset) == FR_OK) {
        if (start < 0) {
            // if starting address is not specified, get it from
            // the first two bytes of file a la C64 PRG files
            if (ffw_read(&fil, &load, 2, &br) != FR_OK) {
                ffw_close(&fil);
                return 0;
            }
            start = load;
        }
        mem_stream_from_file(&fil, mem_writefunc, start, len, buf, sizeof buf, false, true, NULL);
    }
    ffw_close(&fil);
    return load;
}

void mem_savebin(mem_readfunc_t mem_readfunc, char* filename, uint32_t start, uint32_t len)
{
    FIL fil;          /* Output handle for the newly created or truncated file. */
    uint8_t buf[256]; /* Scratch between the memory reader and file writes. */
    if (ffw_open(&fil, NULL, filename, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK) {
        mem_stream_to_file(&fil, mem_readfunc, start, len, buf, sizeof buf, true, NULL);
        ffw_close(&fil);
    }
}
