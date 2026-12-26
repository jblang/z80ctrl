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
#include "bdos/calls.h"
#include "calendar.h"
#include "control.h"
#include "dma.h"
#include "io.h"
#include "iox.h"
#include "avr_timer.h"
#include "simh/acia.h"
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
/** @brief True while a DMA request has been scheduled and has not yet executed. */
static bool pending;
/** @brief Shared operand and reply buffer, including a complete SYSINFO snapshot. */
static uint8_t buf[CONTROL_SYSINFO_SIZE];
_Static_assert(CONTROL_SYSINFO_SIZE >= 7, "control buffer size");
/** @brief Guest offsets for 50 Hz HBIOS ticks and HBIOS seconds. */
static uint32_t offsets[2];

/** @brief Convert monotonic milliseconds to 50 Hz HBIOS ticks or seconds.
 * @param secs True to return whole seconds and sub-ticks (0–49); false for ticks and 50 Hz.
 * @param[out] sub Optional remainder byte (50 for ticks, 0–49 for seconds).
 * @return Raw tick or second count derived from timer_millis().
 */
static NOINLINE uint32_t hbios_time(bool secs, uint8_t *sub)
{
    uint32_t ticks = timer_millis() / 20u;
    if (!secs) {
        if (sub)
            *sub = 50;
        return ticks;
    }
    if (sub)
        *sub = (uint8_t)(ticks % 50u);
    return ticks / 50u;
}

/** @brief Capture the active hardware and service inventory in the reply.
 */
static void sysinfo(void)
{
    memset(buf, 0, sizeof buf);
    buf[0] = 'Z';
    buf[1] = '8';
    buf[2] = CONTROL_REVISION;
    if (FEAT_NATIVE_FAT)
        buf[3] |= CTRL_FEAT_NATIVE_FAT;
    if (bdos_control_standalone()) {
        if (FEAT_BDOS_FAT)
            buf[3] |= CTRL_FEAT_BDOS_FAT;
    } else if (FEAT_CPNET_FAT)
        buf[3] |= CTRL_FEAT_CPNET_FAT;
#if FEAT_BLOCK_DISK
    buf[3] |= CTRL_FEAT_BLOCK_DISK;
#endif
    if (FEAT_SIMH_FLOPPY && iorq_port_enabled(DISK_BASE))
        buf[3] |= CTRL_FEAT_FLOPPY;
#if FEAT_SIMH_PSEUDO
    if (iorq_port_enabled(SIMH_PORT))
        buf[3] |= CTRL_FEAT_SIMH_PSEUDO;
#endif
    if (FEAT_RTC)
        buf[3] |= CTRL_FEAT_RTC;
    for (uint8_t i = 0; i < ACIA_COUNT; i++)
        buf[5 + i] = iorq_port_enabled(ACIA_BASE) ? acia_route(i) : 0xff;
    for (uint8_t i = 1; i <= 7; i++) {
        uint8_t pins = iox_reserved_pins(i);
        buf[8 + i] = pins;
        if (pins)
            buf[3] |= CTRL_FEAT_SPI;
    }
}

/** @brief Check whether the active opcode belongs to BDOS.
 * @return True for opcodes 50h through 57h.
 */
static bool bdos_command(void)
{
    return command >= CTRL_CMD_BDOS_CALL && command <= CTRL_CMD_BDOS_RWRITE;
}

/** @brief Check whether an opcode is a native block disk transfer.
 * @param op CTRL opcode to inspect.
 * @return True for opcodes 20h–26h (read) and 28h–2Eh (write).
 */
static bool block_command(uint8_t op)
{
    return (op & 0xf0) == CTRL_CMD_BLK_READ && (op & 7) < 7;
}

/** @brief Dispatch completed operands and publish the resulting reply.
 */
static void execute(void)
{
    pending = false;
    if (command == CTRL_CMD_SPI_XFER)
        buf[0] = iox_spi_transfer(buf);
    else if (command == CTRL_CMD_SET_SPEED)
        timing_set_speed_current(control_get_u16(buf));
    else if (block_command(command))
        buf[0] = block_control_execute(command, buf);
    else if (bdos_command())
        bdos_control_execute(command, buf);
    else
        fat_control_execute(command, buf);
}

/** @brief Execute a complete request or schedule its deferred bus work.
 */
static void submit(void)
{
    cursor = 0;
    if (command < CTRL_CMD_BLK_READ) {
        if (command == CTRL_CMD_DISK_INFO) {
            block_control_info(buf[0], buf);
            return;
        }
        if (command == CTRL_CMD_GET_SPEED) {
            control_put_u16(buf, timing_speed());
            return;
        }
        if (command == CTRL_CMD_GET_RTC) {
            memset(buf, 0, 7);
            if (!calendar_get_zsdos(buf + 1))
                buf[0] = CTRL_ERR_IO;
            return;
        }
        if (command == CTRL_CMD_SET_RTC) {
            buf[0] = calendar_set_zsdos(buf) ? CTRL_ERR_NONE : CTRL_ERR_IO;
            return;
        }
        if (command == CTRL_CMD_UPTIME_MS) {
            control_put_u32(buf, timer_millis());
            return;
        }
        if (command >= CTRL_CMD_GET_TICKS && command <= CTRL_CMD_SET_SECS) {
            bool secs = command & 1;
            if (command >= CTRL_CMD_SET_TICKS)
                offsets[secs] = control_get_u32(buf) - hbios_time(secs, NULL);
            else
                control_put_u32(buf, hbios_time(secs, buf + 4) + offsets[secs]);
            return;
        }
    } else if (command == CTRL_CMD_FAT_BUFFER || command == CTRL_CMD_FAT_LENGTH) {
        fat_control_set(command, control_get_u16(buf));
        return;
    } else if (command == CTRL_CMD_BDOS_FCB || command == CTRL_CMD_BDOS_DMA) {
        bdos_control_set(command, control_get_u16(buf));
        return;
    } else if (command == CTRL_CMD_BDOS_FLAGS) {
        bdos_control_flags(buf[0], buf[1]);
        return;
    } else if (command == CTRL_CMD_BDOS_CALL && (buf[0] == DRV_ALLRESET || buf[0] == DRV_RESET)) {
        bdos_control_pending_reset();
    }
    pending = true;
    iorq_schedule_dma(execute);
}

uint8_t control_sel_read(void)
{
    return writes + reads;
}

NOINLINE void control_sel_write(uint8_t data)
{
    command = data;
    writes = reads = cursor = 0;
    pending = false;

    /* System commands 02h–05h. High nibble is writes, low is reads. */
    static const uint8_t sys_counts[] PROGMEM = {
        0x15, 0x41, 0x02, 0x20
    };
    /* Timer/RTC commands 10h–17h (16h reserved). High nibble is writes, low is reads. */
    static const uint8_t timer_counts[] PROGMEM = {
        0x05, 0x05, 0x04, 0x07, 0x40, 0x40, 0x00, 0x61
    };
    /* Fixed native FAT commands 30h–3Fh. High nibble is writes, low is reads. */
    static const uint8_t fat_counts[] PROGMEM = {
        0x35, 0x01, 0x20, 0x20, 0x55, 0x11, 0x11, 0x41,
        0x41, 0x41, 0x07, 0x21, 0x21, 0x41, 0x21, 0x32
    };
    if (data >= CTRL_CMD_BDOS_READ && data <= CTRL_CMD_BDOS_RWRITE) {
        reads = 3;
    } else if (block_command(data)) {
        writes = 6;
        reads = 1;
    } else if (data >= CTRL_CMD_FAT_READ && data <= CTRL_CMD_FAT_LAST) {
        reads = data < CTRL_CMD_FAT_CLOSE ? 3 : 1;
    } else if (data >= CTRL_CMD_FAT_OPEN && data <= CTRL_CMD_FAT_GETCWD) {
        uint8_t count = pgm_read_byte(fat_counts + (data - CTRL_CMD_FAT_OPEN));
        writes = count >> 4;
        reads = count & 15;
        fat_control_start(data);
    } else if (data == CTRL_CMD_BDOS_CALL) {
        writes = 3;
        reads = 3;
        return;
    } else if (data >= CTRL_CMD_BDOS_FCB && data <= CTRL_CMD_BDOS_FLAGS) {
        writes = 2;
        bdos_control_start(data);
        return;
    } else if (data == CTRL_CMD_SYSINFO) {
        reads = CONTROL_SYSINFO_SIZE;
        sysinfo();
        return;
    } else if (data >= CTRL_CMD_DISK_INFO && data <= CTRL_CMD_SET_SPEED) {
        uint8_t count = pgm_read_byte(sys_counts + (data - CTRL_CMD_DISK_INFO));
        writes = count >> 4;
        reads = count & 15;
    } else if (data >= CTRL_CMD_GET_TICKS && data <= CTRL_CMD_SET_RTC) {
        uint8_t count = pgm_read_byte(timer_counts + (data - CTRL_CMD_GET_TICKS));
        if (!count)
            return;
        writes = count >> 4;
        reads = count & 15;
    } else if (data >= CTRL_CMD_GPIO_FIRST && data <= CTRL_CMD_GPIO_LAST) {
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
    if (command >= CTRL_CMD_GPIO_FIRST && command <= CTRL_CMD_GPIO_LAST)
        return iox_guest_read(command);
    uint8_t pos = cursor++;
    if (pending)
        return pos == 0 ? CTRL_ERR_UNDEF : (pos == 1 && bdos_command() ? 1 : 0);
    return buf[pos];
}

NOINLINE void control_dat_write(uint8_t data)
{
    if (!writes) {
        if (reads && command >= CTRL_CMD_GPIO_FIRST && command <= CTRL_CMD_GPIO_LAST) {
            reads = 0;
            iox_guest_write(command, data);
        }
        return;
    }
    buf[cursor++] = data;
    if (!--writes)
        submit();
}

void control_reset(void)
{
    control_sel_write(CTRL_CMD_CANCEL);
    memset(offsets, 0, sizeof offsets);
    fat_control_reset();
    bdos_control_reset();
}

#ifdef Z80CTRL_HOST
void control_mock_fail_reply(void)
{
    pending = false;
    buf[0] = 2;
}
#endif
