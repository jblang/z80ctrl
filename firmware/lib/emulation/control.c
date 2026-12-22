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
 * @brief Versioned command and data stream for the native guest services.
 */

#include <string.h>
#include "compiler.h"
#include "harvard.h"
#include "control.h"
#include "dma.h"
#include "io.h"
#include "iox.h"
#include "avr_timer.h"
#include "avr_uart.h"
#include "simh/acia.h"
#include "simh/image.h"
#include "simh/hdsk.h"
#include "simh/simh.h"

/** @brief Active CTRL opcode. */
static uint8_t command;
/** @brief Remaining operand bytes. */
static uint8_t writes;
/** @brief Remaining reply bytes. */
static uint8_t reads;
/** @brief Offset in the active operand or reply stream. */
static uint8_t cursor;
/** @brief Operands accumulated before dispatch. */
static uint8_t operands[5];
/** @brief Published reply, including a complete SYSINFO snapshot. */
static uint8_t reply[CONTROL_SYSINFO_SIZE];
/** @brief Guest stopwatch offset from monotonic uptime, in milliseconds. */
static uint32_t timer_offset;

/** @brief Decode a little-endian word.
 * @param p Four input bytes.
 * @return Decoded 32-bit value.
 */
static uint32_t read_long(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/** @brief Encode a little-endian word.
 * @param[out] p Four output bytes.
 * @param value Value to encode.
 */
static void put_long(uint8_t *p, uint32_t value)
{
    for (uint8_t i = 0; i < 4; i++, value >>= 8)
        p[i] = value;
}

/** @brief Encode the configured UART baud rate for SYSINFO.
 * @param uart Physical UART number.
 * @return RomWBW baud code, or FFh when unrepresentable.
 */
static uint8_t baud_code(uint8_t uart)
{
    uint32_t baud = uart_get_baud(uart);
    uint8_t shift = 0;
    if (!baud)
        return 0xff;
    while (!(baud & 1) && shift < 16) {
        baud >>= 1;
        shift++;
    }
    if (shift == 16)
        return 0xff;
    if (baud == 75)
        return shift;
    if (baud == 225)
        return shift | 16;
    return 0xff;
}

/** @brief Capture the active hardware and service inventory in the reply.
 */
static void sysinfo(void)
{
    memset(reply, 0, sizeof reply);
    reply[0] = 'Z';
    reply[1] = '8';
    reply[2] = CONTROL_REVISION;
    if (FEAT_NATIVE_FAT)
        reply[3] |= 1;
    if (bdos_control_standalone()) {
        if (FEAT_BDOS_FAT)
            reply[3] |= 2;
    } else if (FEAT_CPNET_FAT)
        reply[3] |= 4;
#if FEAT_SIMH_HDSK
    if (iorq_port_enabled(SIMH_HDSK_PORT)) {
        reply[3] |= 8;
        for (uint8_t i = 0; i < 7; i++) {
            const simh_image_t *slot = simh_image_get(i + 1);
            uint8_t *record = reply + 18 + 5 * i;
            if (!slot->mounted || slot->format != SIMH_IMAGE_HDSK)
                continue;
            if (slot->hdsk_simh) {
                record[4] = 4;
                continue;
            }
            uint32_t blocks = f_size(&slot->fp) / SIMH_BLOCK_SIZE;
            if (!blocks)
                continue;
            record[4] = 1 | (slot->readonly ? 2 : 0);
            if (blocks > SIMH_HDSK_MAX_BLOCKS) {
                blocks = SIMH_HDSK_MAX_BLOCKS;
                record[4] |= 8;
            }
            put_long(record, blocks);
        }
    }
#endif
    if (FEAT_SIMH_FLOPPY && iorq_port_enabled(DISK_BASE))
        reply[3] |= 16;
#if FEAT_SIMH_PSEUDO
    if (iorq_port_enabled(SIMH_PORT))
        reply[3] |= 32;
#endif
    for (uint8_t i = 0; i < ACIA_COUNT; i++)
        reply[5 + i] = iorq_port_enabled(ACIA_BASE) ? acia_route(i) : 0xff;
    reply[9] = baud_code(0);
    reply[10] = baud_code(1);
    for (uint8_t i = 1; i <= 7; i++) {
        uint8_t pins = iox_reserved_pins(i);
        reply[10 + i] = pins;
        if (pins)
            reply[3] |= 64;
    }
}

/** @brief Check whether the active opcode belongs to BDOS.
 * @return True for opcodes 50h through 57h.
 */
static bool bdos_command(void)
{
    return command >= 0x50 && command <= 0x57;
}

/** @brief Dispatch completed operands and publish the resulting reply.
 */
static void execute(void)
{
    memcpy(reply, operands, sizeof operands);
    if (command == 0x60)
        reply[0] = iox_spi_transfer(reply);
    else if (bdos_command())
        bdos_control_execute(command, reply);
    else
        fat_control_execute(command, reply);
}

/** @brief Execute a complete request or schedule its deferred bus work.
 */
static void submit(void)
{
    cursor = 0;
    if (command == 0x12) {
        timer_offset = read_long(operands) - timer_millis();
        return;
    }
    if (command == 0x32 || command == 0x33) {
        fat_control_set(command, operands[0] | (uint16_t)operands[1] << 8);
        return;
    }
    if (command == 0x51 || command == 0x52) {
        bdos_control_set(command, operands[0] | (uint16_t)operands[1] << 8);
        return;
    }
    if (command == 0x50 && (operands[0] == 255 || operands[0] == 28 || operands[0] == 45)) {
        execute();
        return;
    }
    if (command == 0x50 && (operands[0] == 13 || operands[0] == 37))
        bdos_control_pending_reset();
    memset(reply, 0, reads);
    reply[0] = 0xff;
    if (bdos_command())
        reply[1] = 1;
    iorq_schedule_dma(execute);
}

uint8_t control_sel_read(void)
{
    return writes + reads;
}

void control_sel_write(uint8_t data)
{
    command = data;
    writes = reads = cursor = 0;

    /* Fixed native FAT commands 30h–3Fh. High nibble is writes, low is reads. */
    static const uint8_t fat_counts[] PROGMEM = {
        0x35, 0x01, 0x20, 0x20, 0x55, 0x11, 0x11, 0x41,
        0x41, 0x41, 0x07, 0x21, 0x21, 0x41, 0x21, 0x32
    };
    if (data >= 0x30 && data <= 0x3f) {
        uint8_t count = pgm_read_byte(fat_counts + (data - 0x30));
        writes = count >> 4;
        reads = count & 15;
        fat_control_start(data);
    } else if (data >= 0x40 && data <= 0x4f) {
        reads = data < 0x48 ? 3 : 1;
    } else if (data >= 0x54 && data <= 0x57) {
        reads = 3;
    } else if (data == 0x51 || data == 0x52) {
        writes = 2;
        bdos_control_start(data);
    } else if (data == 0x50) {
        writes = 1;
        return; /* Function byte determines the remainder. */
    } else if (data == 0x01) {
        reads = CONTROL_SYSINFO_SIZE;
        sysinfo();
        return;
    } else if (data == 0x11 || data == 0x13) {
        reads = 4;
        put_long(reply, timer_millis() + (data == 0x11 ? timer_offset : 0));
        return;
    } else if (data == 0x12) {
        writes = 4;
    } else if (data == 0x60) {
        writes = 4;
        reads = 1;
    } else if (data >= 0x88 && data <= 0xbf) {
        reads = 1; /* The first access chooses the direction. */
        return;
    } else {
        return;
    }
    if (!writes)
        submit();
}

NOINLINE uint8_t control_dat_read(void)
{
    if (writes || !reads)
        return 0xff;
    reads--;
    if (command >= 0x88 && command <= 0xbf)
        return iox_guest_read(command);
    return reply[cursor++];
}

NOINLINE void control_dat_write(uint8_t data)
{
    if (!writes) {
        if (reads && command >= 0x88 && command <= 0xbf) {
            reads = 0;
            iox_guest_write(command, data);
        }
        return;
    }
    operands[cursor++] = data;
    writes--;
    if (command == 0x50 && cursor == 1) {
        reads = 3;
        writes = bdos_control_operands(data);
        if (writes == 0xff) {
            writes = cursor = 0;
            reply[0] = 0xff;
            reply[1] = reply[2] = 0;
            return;
        }
    }
    if (!writes)
        submit();
}

void control_reset(void)
{
    control_sel_write(0);
    timer_offset = 0;
    fat_control_reset();
    bdos_control_reset();
}

#ifdef Z80CTRL_HOST
void control_mock_fail_reply(void)
{
    reply[0] = 2;
}
#endif
