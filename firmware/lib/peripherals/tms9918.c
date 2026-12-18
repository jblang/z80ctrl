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
 * @brief TMS9918-related functions.
 */
#include "../emulation/emulation_config.h"

#if FEAT_TMS9918 && defined(TMS_BASE)

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <util/delay.h>

#include "io.h"

#include "compiler.h"
#include "harvard.h"

#include "memstream.h"
#include "tms9918.h"

/** @brief Last candidate or detected video RAM port. Control and status use the following port. */
uint8_t tms_base;
/** @brief Combined control registers, with register zero in the low byte. */
uint16_t control_bits;
/** @brief Current name table base address in VRAM. */
uint16_t name_table;
/** @brief Current color table base address in VRAM. */
uint16_t color_table;
/** @brief Current pattern table base address in VRAM. */
uint16_t pattern_table;
/** @brief Current sprite attribute table base address in VRAM. */
uint16_t sprite_attribute_table;
/** @brief Current sprite pattern table base address in VRAM. */
uint16_t sprite_pattern_table;
/** @brief Shadow of the foreground/background color register. */
uint8_t screen_colors;
/** @brief Reserved pixel color byte. */
uint8_t pixel_colors;
/** @brief Most recent status byte observed on a guest read. */
uint8_t last_status;
/** @brief First control byte, held until its command byte arrives. */
uint8_t last_reg_write;
/** @brief Whether the next guest control-port write is the second byte. */
uint8_t reg_high_byte;

/** @brief VDP register numbers and flags in the combined control word. */
enum {
    TMS_CONTROL0 = 0, /**< First control register. */
    TMS_CONTROL1, /**< Second control register. */
    TMS_NAME_TABLE, /**< Name table base register. */
    TMS_COLOR_TABLE, /**< Color table base register. */
    TMS_PATTERN_TABLE, /**< Pattern table base register. */
    TMS_SPRITE_ATTRIBUTE_TABLE, /**< Sprite attribute table base register. */
    TMS_SPRITE_PATTERN_TABLE, /**< Sprite pattern table base register. */
    TMS_SCREEN_COLORS, /**< Foreground and backdrop color register. */

    // TMS9918A control register bits
    TMS_M3 = 2, /**< Graphics II mode bit. */
    TMS_EXT_VIDEO = 1, /**< External video enable bit. */
    TMS_16K = 0x8000, /**< Select 16 KiB VRAM organization. */
    TMS_DISPLAY_ENABLE = 0x4000, /**< Enable visible display. */
    TMS_INT_ENABLE = 0x2000, /**< Enable the video interrupt. */
    TMS_M1 = 0x1000, /**< Text mode bit. */
    TMS_M2 = 0x800, /**< Multicolor mode bit. */
    TMS_SPRITE_32X32 = 0x200, /**< Mask for the larger sprite size selection. */
    TMS_SPRITE_MAG = 0x100 /**< Sprite magnification control bit. */
};

/** @brief Send the two control bytes that select a VRAM address.
 * @param addr Video RAM address, masked to 14 bits.
 * @param write Select the write transfer when true.
 */
static void tms_set_addr(uint16_t addr, bool write)
{
    addr &= 0x3fff;
    if (write)
        addr |= 0x4000;
    io_out(tms_base + 1, addr & 0xff);
    _delay_us(2);
    io_out(tms_base + 1, addr >> 8);
    _delay_us(2);
}

/** @brief Wait between VRAM accesses using the timing for the current display state.
 */
static void tms_vram_delay(void)
{
    if (control_bits & TMS_DISPLAY_ENABLE)
        _delay_us(8);
    else
        _delay_us(2);
}

/** @brief Stream a buffer into VRAM through the data port.
 * @param addr Starting VDP address.
 * @param buf RAM or program-memory source.
 * @param len Number of bytes.
 * @param pgmspace Nonzero to read the source from AVR program memory.
 */
void _tms_write(uint16_t addr, const void* buf, uint16_t len, uint8_t pgmspace)
{
    /* Byte cursor into the source address space. i selects each transmitted byte. */
    const uint8_t* bytebuf = buf;
    DATA_OUTPUT;
    tms_set_addr(addr, true);
    /* i counts transferred bytes, with the VDP advancing the address. */
    for (uint16_t i = 0; i < len; i++) {
        io_out(tms_base, pgmspace ? pgm_read_byte(&bytebuf[i]) : bytebuf[i]);
        tms_vram_delay();
    }
}

void tms_write(uint32_t addr, const void* buf, uint32_t len)
{
    _tms_write(addr, buf, len, 0);
}

void tms_write_P(uint32_t addr, const void* buf, uint32_t len)
{
    _tms_write(addr, buf, len, 1);
}

void tms_read(uint32_t addr, void* buf, uint32_t len)
{
    /* Destination byte buffer. i indexes the bytes sampled from the data port. */
    uint8_t* bytebuf = buf;
    DATA_OUTPUT;
    tms_set_addr(addr, false);
    DATA_INPUT;
    /* i counts transferred bytes, with the VDP advancing the address. */
    for (uint16_t i = 0; i < len; i++) {
        bytebuf[i] = io_in(tms_base);
        tms_vram_delay();
    }
}

/** @brief Read the live VDP status and clear the hardware interrupt flag.
 * @return Status byte from the control port.
 */
uint8_t tms_readreg()
{
    return io_in(tms_base + 1);
}

/** @brief Write the value and register selector as a two-byte control sequence.
 * @param reg Register index, masked to three bits.
 * @param data Register value to send.
 */
void tms_writereg(uint8_t reg, uint8_t data)
{
    reg &= 0x07;
    reg |= 0x80;
    io_out(tms_base + 1, data);
    _delay_us(2);
    io_out(tms_base + 1, reg);
    _delay_us(2);
}

void tms_config()
{
    // Mask off unused bits in table addresses
    name_table &= 0x3c00;
    if (control_bits & TMS_M3) {
        color_table &= 0x2000;
        pattern_table &= 0x2000;
    } else {
        color_table &= 0x3fc0;
        pattern_table &= 0x3800;
    }
    sprite_attribute_table &= 0x3f80;
    sprite_pattern_table &= 0x3800;

    // Disable interrupts to prevent crash if last program had enabled them
    control_bits &= ~TMS_INT_ENABLE;

    // Write registers for current configuration
    tms_writereg(TMS_CONTROL0, control_bits & 0xff);
    tms_writereg(TMS_CONTROL1, control_bits >> 8);
    tms_writereg(TMS_NAME_TABLE, name_table / 0x400);
    if (control_bits & TMS_M3) {
        tms_writereg(TMS_COLOR_TABLE, color_table / 0x40 + 0x7f);
        tms_writereg(TMS_PATTERN_TABLE, pattern_table / 0x800 + 3);
    } else {
        tms_writereg(TMS_COLOR_TABLE, color_table / 0x40);
        tms_writereg(TMS_PATTERN_TABLE, pattern_table / 0x800);
    }
    tms_writereg(TMS_SPRITE_ATTRIBUTE_TABLE, sprite_attribute_table / 0x80);
    tms_writereg(TMS_SPRITE_PATTERN_TABLE, sprite_pattern_table / 0x800);
    tms_writereg(TMS_SCREEN_COLORS, screen_colors);
}

void NOINLINE tms_save_reg(uint8_t data)
{
    if (reg_high_byte) {
        if (data & 0x80) {
            switch (data & 0x7) {
            case TMS_CONTROL0:
                control_bits &= 0xff00;
                control_bits |= last_reg_write;
                break;
            case TMS_CONTROL1:
                control_bits &= 0xff;
                control_bits |= (last_reg_write << 8);
                break;
            case TMS_NAME_TABLE:
                name_table = last_reg_write * 0x400;
                break;
            case TMS_COLOR_TABLE:
                color_table = last_reg_write * 0x40;
                break;
            case TMS_PATTERN_TABLE:
                pattern_table = last_reg_write * 0x800;
                break;
            case TMS_SPRITE_ATTRIBUTE_TABLE:
                sprite_attribute_table = last_reg_write * 0x80;
                break;
            case TMS_SPRITE_PATTERN_TABLE:
                sprite_pattern_table = last_reg_write * 0x800;
                break;
            case TMS_SCREEN_COLORS:
                screen_colors = last_reg_write;
                break;
            }
        }
        reg_high_byte = 0;
    } else {
        reg_high_byte = 1;
        last_reg_write = data;
    }
    if (control_bits & TMS_M3) {
        color_table &= 0x2000;
        pattern_table &= 0x2000;
    }
}

void tms_save_status(uint8_t data)
{
    reg_high_byte = 0;
    last_status = data;
}

void tms_report()
{
    /* Packed flash labels for flag_bits, which contains the matching control masks. */
    static const char flag_names[] PROGMEM =
        "External video\0"
        "16K enabled\0"
        "Display enabled\0"
        "Interrupt enabled\0"
        "Large sprites\0"
        "Sprite magnification\0";
    static const uint16_t flag_bits[] PROGMEM = {
        TMS_EXT_VIDEO, TMS_16K, TMS_DISPLAY_ENABLE,
        TMS_INT_ENABLE, TMS_SPRITE_32X32, TMS_SPRITE_MAG
    };
    /* Packed flash labels for tables, which points to the corresponding address shadows. */
    static const char table_names[] PROGMEM =
        "Name\0Color\0Pattern\0Sprite attribute\0Sprite pattern\0";
    const uint16_t* const tables[] = {
        &name_table, &color_table, &pattern_table,
        &sprite_attribute_table, &sprite_pattern_table
    };

    printf_P(PSTR("Control bits: %04x\n"), control_bits);
    /* Cursor across the flag labels, reused later for addresses. */
    PGM_P name = flag_names;
    for (uint8_t i = 0; i < sizeof flag_bits / sizeof flag_bits[0]; i++) {
        /* Mask of the control flag at index i. */
        uint16_t bit = pgm_read_word(&flag_bits[i]);
        printf_P(PSTR("%S: %c\n"), name, control_bits & bit ? 'Y' : 'N');
        name += strlen_P(name) + 1;
    }
    /* Printable mode name selected from the shadow control bits. */
    PGM_P mode = control_bits & TMS_M1 ? PSTR("Text")
               : control_bits & TMS_M2 ? PSTR("Multicolor")
               : control_bits & TMS_M3 ? PSTR("Graphics II")
                                       : PSTR("Graphics I");
    printf_P(PSTR("Video mode: %S\n"), mode);
    name = table_names;
    /* i selects one name and address pair from the table listings. */
    for (uint8_t i = 0; i < sizeof tables / sizeof tables[0]; i++) {
        printf_P(PSTR("%S table: %04x\n"), name, *tables[i]);
        name += strlen_P(name) + 1;
    }
}

/** @brief Repeat a byte across a VRAM span.
 * @param addr Starting VDP address.
 * @param val Repeated byte.
 * @param len Count of video RAM bytes to write.
 */
void tms_fill(uint16_t addr, uint8_t val, uint16_t len)
{
    tms_set_addr(addr, true);
    /* i counts transferred bytes, with the VDP advancing the address. */
    for (uint16_t i = 0; i < len; i++) {
        io_out(tms_base, val);
        tms_vram_delay();
    }
}

/** @brief Initialize the graphics II name table with three copies of the 256 pattern indices.
 */
void tms_bitmap_name()
{
    DATA_OUTPUT;
    tms_set_addr(name_table, true);
    /* i indexes a name entry. Its low byte selects the pattern within the current third. */
    for (uint16_t i = 0; i < 768; i++) {
        io_out(tms_base, i & 0xff);
        tms_vram_delay();
    }
}

/** @brief Build six groups of four rows, each group selecting 32 consecutive patterns.
 */
void tms_multicolor_name()
{
    DATA_OUTPUT;
    tms_set_addr(name_table, true);
    /* s selects a group, l repeats its row four times, and b selects a pattern in that row. */
    for (uint8_t s = 0; s < 6; s++)
        for (uint8_t l = 0; l < 4; l++)
            for (uint8_t b = 0; b < 32; b++) {
                io_out(tms_base, 32 * s + b);
                tms_vram_delay();
            }
}

void tms_init(uint16_t mode)
{
    if (!tms_base)
        return;
    control_bits = TMS_16K;
    tms_config();
    tms_fill(0, 0, 0x3fff);
    screen_colors = 0xf0;
    name_table = 0x3800;
    color_table = 0x2000;
    pattern_table = 0;
    sprite_attribute_table = 0x3bc0;
    sprite_pattern_table = 0x1800;
    switch (mode) {
    case TMS_TEXT:
    case TMS_TILE:
        if (!mem_load_asset(PSTR("/FONT.BIN"), tms_write, pattern_table, 2048))
            return;
        break;
    case TMS_BITMAP:
        tms_bitmap_name();
        break;
    case TMS_MULTICOLOR:
        tms_multicolor_name();
        break;
    }
    control_bits = mode;
    tms_config();
}

uint8_t tms_detect()
{
    /* Candidate data ports. i probes each port pair in turn. */
    uint8_t addresses[] = { 0xbe, 0x98, 0x10, 8 };
    for (uint8_t i = 0; i < sizeof(addresses); i++) {
        tms_base = addresses[i];
        tms_readreg(); // clear vsync bit
        /* Status byte polled for a fresh vertical blank. */
        uint8_t reg = tms_readreg(); // confirm that it's cleared
        if (reg & 0x80)
            continue; // if not, check next port
        /* Limit on polling reads for the vertical-blank flag to reassert. */
        uint16_t j = 0xffff;
        while (j--) {
            reg = tms_readreg(); // wait for vsync to be set again
            if (reg & 0x80)
                return tms_base; // if set, we found TMS9918A
        }
    }
    tms_base = 0;
    return 1; // indicate failure (base address cannot be odd)
}

#endif