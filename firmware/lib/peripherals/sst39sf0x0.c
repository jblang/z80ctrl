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
 * @brief Support for SST39SF0x0 flash.
 */

#include "../emulation/emulation_config.h"

#if FEAT_SST_FLASH

#include <util/delay.h>

#include "bus.h"
#include "memory.h"
#include "sst39sf0x0.h"

// Reference: http://ww1.microchip.com/downloads/en/DeviceDoc/20005022C.pdf

/** @brief Drive one flash bus write with /MREQ already asserted.
 * @param addr Address in the current Z80 window.
 * @param data Byte to drive during the write strobe.
 */
static void sst_write_cycle(uint16_t addr, uint8_t data)
{
    ADDR_WRITE(addr);
    DATA_WRITE(data);
    WR_LO;
    WR_HI;
}

/** @brief Send the two unlock cycles to the flash command addresses.
 */
static void sst_cmd_prefix(void)
{
    sst_write_cycle(0x5555, 0xAA);
    sst_write_cycle(0x2AAA, 0x55);
}

void sst_write(uint32_t addr, const void* buf, uint32_t len)
{
    /* Source bytes in AVR RAM. i selects the next byte to program. */
    const uint8_t* bytebuf = buf;
    if (GET_BUSACK || mem_type != MEM_512K_ROM_RAM)
        return;
    // first two banks must be physical pages 0 and 1
    mem_bank(0, 0);
    mem_bank(1, 1);
    mem_bank(2, addr >> 14);
    DATA_OUTPUT;
    MREQ_LO;
    for (uint32_t i = 0; i < len; i++) {
        // Send byte program command sequence
        sst_cmd_prefix();
        sst_write_cycle(0x5555, 0xA0);

        // Write byte
        if ((addr & 0x3fff) == 0) {
            // Load page to write into bank 3
            MREQ_HI;
            mem_bank(2, addr >> 14);
            DATA_OUTPUT;
            MREQ_LO;
        }
        sst_write_cycle((addr & 0x3fff) + 0x8000, bytebuf[i]);

        // Wait for write to finish
        _delay_us(20);
        addr++;
    }
    MREQ_HI;
    DATA_INPUT;
}

void sst_erase(uint32_t addr)
{
    if (GET_BUSACK || mem_type != MEM_512K_ROM_RAM)
        return;
    // first two banks must be physical pages 0 and 1
    mem_bank(0, 0);
    mem_bank(1, 1);
    DATA_OUTPUT;
    MREQ_LO;
    // Send erase command sequence
    sst_cmd_prefix();
    sst_write_cycle(0x5555, 0x80);
    sst_cmd_prefix();
    if (addr > 0x7FFFF) {
        // Erase entire chip
        sst_write_cycle(0x5555, 0x10);
        _delay_ms(100);
    } else {
        // Erase 4KB sector
        MREQ_HI;
        mem_bank(0, addr >> 14);
        DATA_OUTPUT;
        MREQ_LO;
        sst_write_cycle(addr & 0x3000, 0x30);
        _delay_ms(100);
    }
    MREQ_HI;
    DATA_INPUT;
}

#endif
