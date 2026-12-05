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
 * @file memory.c memory-related functions
 */

#include <avr/cpufunc.h>
#include <stdbool.h>
#include <stdlib.h>

#include "ffwrap.h"
#include "harvard.h"

#include "bus.h"
#include "io.h"
#include "memory.h"
#include "memstream.h"

uint32_t base_addr = 0;

/**
 * Bank in the page at the specified address
 */
#ifdef BANK_PORT
uint8_t mem_banks = 0;

void mem_bank_addr(uint32_t addr)
{
    mem_banks = (addr >> 15) & 0x0e;
    mem_banks |= (mem_banks + 1) << 4;
    io_out(BANK_PORT, mem_banks);
}
#elif defined(BANK_BASE)
#define BANK_ENABLE (BANK_BASE + 4)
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
    uint8_t page = (addr >> 14) & 0x3c;
    for (uint8_t i = 0; i < 4; i++)
        mem_bank(i, page + i);
}
#endif

void mem_read_page(uint8_t start, uint8_t end, void* buf)
{
    if (GET_BUSACK)
        return;
    uint8_t* bytebuf = buf;
    DATA_INPUT;
    RD_LO;
    do {
        ADDRLO_WRITE(start++);
        _NOP();
        _NOP();
        *bytebuf++ = DATA_READ;
    } while (start <= end && start != 0);
    RD_HI;
}

#define DEFINE_MEM_WRITE_PAGE(name, read_byte)             \
    void name(uint8_t start, uint8_t end, void* buf)       \
    {                                                      \
        if (GET_BUSACK)                                    \
            return;                                        \
        const uint8_t* bytebuf = buf;                      \
        DATA_OUTPUT;                                       \
        do {                                               \
            ADDRLO_WRITE(start++);                         \
            DATA_WRITE(read_byte(bytebuf++));              \
            WR_LO;                                         \
            WR_HI;                                         \
        } while (start <= end && start != 0);              \
        DATA_INPUT;                                        \
    }

#define MEM_READ_RAM(p) (*(p))

DEFINE_MEM_WRITE_PAGE(mem_write_page, MEM_READ_RAM)
DEFINE_MEM_WRITE_PAGE(mem_write_page_P, pgm_read_byte)

typedef void (*pagefunc_t)(uint8_t, uint8_t, void*);

void mem_iterate(uint16_t start, uint16_t end, pagefunc_t pagefunc, void* buf)
{
    if (GET_BUSACK)
        return;
    uint8_t* bytebuf = buf;
    uint8_t starthi = start >> 8;
    uint8_t startlo = start & 0xff;
    uint8_t endhi = end >> 8;
    uint8_t endlo = end & 0xff;
    MREQ_LO;
    ADDRHI_WRITE(starthi);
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

void mem_iterate_banked(uint32_t start, uint32_t end, pagefunc_t pagefunc, void* buf)
{
    if (GET_BUSACK)
        return;
    start += base_addr;
    end += base_addr;
    uint8_t* bytebuf = buf;
    while ((start >> 16) != (end >> 16)) {
        mem_bank_addr(start);
        mem_iterate(start, UINT16_MAX, pagefunc, bytebuf);
        uint32_t count = 0x10000UL - (uint16_t)start;
        bytebuf += count;
        start += count;
    }
    mem_bank_addr(start);
    mem_iterate(start, end, pagefunc, bytebuf);
}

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
    FIL fil;
    UINT br;
    uint8_t buf[512];
    uint16_t load = start;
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

/**
 * Save a region of memory to a binary file on disk
 */
void mem_savebin(mem_readfunc_t mem_readfunc, char* filename, uint32_t start, uint32_t len)
{
    FIL fil;
    uint8_t buf[256];
    if (ffw_open(&fil, NULL, filename, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK) {
        mem_stream_to_file(&fil, mem_readfunc, start, len, buf, sizeof buf, true, NULL);
        ffw_close(&fil);
    }
}