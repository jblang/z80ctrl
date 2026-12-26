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
 * @brief Command and data ports of the native control interface.
 */
#pragma once
#include <stdint.h>

/** @brief Native CTRL/DATA wire revision. */
#define CONTROL_REVISION 2
/** @brief Number of bytes in the fixed SYSINFO reply. */
#define CONTROL_SYSINFO_SIZE 16

/** @brief Native CTRL/DATA opcodes written to the CTRL port. */
enum {
    CTRL_CMD_CANCEL = 0x00,       /**< Cancel any pending request or unread reply. */
    CTRL_CMD_SYSINFO = 0x01,      /**< Latch the hardware and service inventory snapshot. */
    CTRL_CMD_DISK_INFO = 0x02,    /**< Query five-byte block disk record for a unit (0–6). */
    CTRL_CMD_SPI_XFER = 0x03,     /**< Exchange a RAM buffer over an external IOX SPI select. */
    CTRL_CMD_GET_SPEED = 0x04,    /**< Read CPU frequency in kHz. */
    CTRL_CMD_SET_SPEED = 0x05,    /**< Set CPU frequency in kHz (zero selects maximum speed). */

    CTRL_CMD_GET_TICKS = 0x10,    /**< Read 50 Hz HBIOS ticks and tick frequency byte. */
    CTRL_CMD_GET_SECS = 0x11,     /**< Read HBIOS seconds and sub-tick remainder (0–49). */
    CTRL_CMD_UPTIME_MS = 0x12,    /**< Read monotonic uptime in milliseconds. */
    CTRL_CMD_GET_RTC = 0x13,      /**< Read status and six packed BCD ZSDOS clock bytes. */
    CTRL_CMD_SET_TICKS = 0x14,    /**< Set the 50 Hz HBIOS tick counter. */
    CTRL_CMD_SET_SECS = 0x15,     /**< Set the HBIOS seconds counter. */
    CTRL_CMD_SET_RTC = 0x17,      /**< Write six packed BCD ZSDOS clock bytes and read status. */

    CTRL_CMD_BLK_READ = 0x20,     /**< First raw 512-byte block read opcode (units 0–6). */
    CTRL_CMD_BLK_WRITE = 0x28,    /**< First raw 512-byte block write opcode (units 0–6). */

    CTRL_CMD_FAT_OPEN = 0x30,     /**< Open a native FAT file handle. */
    CTRL_CMD_FAT_CLOSE_ALL = 0x31, /**< Close all native FAT files and directories. */
    CTRL_CMD_FAT_BUFFER = 0x32,   /**< Set the native FAT transfer buffer address. */
    CTRL_CMD_FAT_LENGTH = 0x33,   /**< Set the native FAT transfer byte count. */
    CTRL_CMD_FAT_SEEK = 0x34,     /**< Seek a native FAT file handle. */
    CTRL_CMD_FAT_TRUNC = 0x35,    /**< Truncate a native FAT file handle. */
    CTRL_CMD_FAT_SYNC = 0x36,     /**< Flush a native FAT file handle. */
    CTRL_CMD_FAT_STAT = 0x37,     /**< Read metadata for a FAT path. */
    CTRL_CMD_FAT_OPENDIR = 0x38,  /**< Open a native FAT directory handle. */
    CTRL_CMD_FAT_CHMOD = 0x39,    /**< Change attributes on a FAT path. */
    CTRL_CMD_FAT_GETFREE = 0x3a,  /**< Query free space and cluster size. */
    CTRL_CMD_FAT_MKDIR = 0x3b,    /**< Create a FAT directory. */
    CTRL_CMD_FAT_UNLINK = 0x3c,   /**< Delete a FAT file or empty directory. */
    CTRL_CMD_FAT_RENAME = 0x3d,   /**< Rename or move a FAT path. */
    CTRL_CMD_FAT_CHDIR = 0x3e,    /**< Change the current FAT directory. */
    CTRL_CMD_FAT_GETCWD = 0x3f,   /**< Read the current FAT directory path. */

    CTRL_CMD_FAT_READ = 0x40,     /**< First native FAT read opcode (handles 0–3). */
    CTRL_CMD_FAT_WRITE = 0x44,    /**< First native FAT write opcode (handles 0–3). */
    CTRL_CMD_FAT_CLOSE = 0x48,    /**< First native FAT close opcode (handles 0–3). */
    CTRL_CMD_FAT_READDIR = 0x4c,  /**< First native FAT readdir opcode (handles 0–1). */
    CTRL_CMD_FAT_CLOSEDIR = 0x4e, /**< First native FAT closedir opcode (handles 0–1). */
    CTRL_CMD_FAT_LAST = 0x4f,     /**< Last native FAT opcode. */

    CTRL_CMD_BDOS_CALL = 0x50,    /**< General BDOS/CP/NET function call (fixed 3W/3R). */
    CTRL_CMD_BDOS_FCB = 0x51,     /**< Set the BDOS FCB/DE address. */
    CTRL_CMD_BDOS_DMA = 0x52,     /**< Set the BDOS DMA address. */
    CTRL_CMD_BDOS_FLAGS = 0x53,   /**< Set temporary read-only drive mask and error mode. */
    CTRL_CMD_BDOS_READ = 0x54,    /**< Sequential BDOS read record shortcut. */
    CTRL_CMD_BDOS_WRITE = 0x55,   /**< Sequential BDOS write record shortcut. */
    CTRL_CMD_BDOS_RREAD = 0x56,   /**< Random BDOS read record shortcut. */
    CTRL_CMD_BDOS_RWRITE = 0x57,  /**< Random BDOS write record shortcut. */

    CTRL_CMD_GPIO_FIRST = 0x88,   /**< First direct external IOX GPIO opcode (chip 1). */
    CTRL_CMD_GPIO_LAST = 0xbf     /**< Last direct external IOX GPIO opcode (chip 7). */
};

/** @brief Feature bitmasks returned in SYSINFO byte 3. */
enum {
    CTRL_FEAT_NATIVE_FAT = 1,     /**< Native FAT file and directory commands available. */
    CTRL_FEAT_BDOS_FAT = 2,       /**< Standalone ZSDOS BDOS service available. */
    CTRL_FEAT_CPNET_FAT = 4,      /**< RomWBW CP/NET file service available. */
    CTRL_FEAT_BLOCK_DISK = 8,     /**< Raw 512-byte block disk commands enabled. */
    CTRL_FEAT_FLOPPY = 16,        /**< Altair 88-DISK controller enabled. */
    CTRL_FEAT_SIMH_PSEUDO = 32,   /**< SIMH003 pseudo-device enabled on FEh. */
    CTRL_FEAT_SPI = 64,           /**< At least one external IOX SPI select is reserved. */
    CTRL_FEAT_RTC = 128           /**< Board RTC driver compiled in. */
};

/** @brief HBIOS-compatible status codes returned by RTC and block disk commands. */
enum {
    CTRL_ERR_NONE = 0x00,         /**< Success. */
    CTRL_ERR_READONLY = 0xf6,     /**< Write attempted on a read-only medium. */
    CTRL_ERR_IO = 0xf7,           /**< Unavailable device, bad span, or I/O error. */
    CTRL_ERR_RANGE = 0xfa,        /**< Block address outside the mounted image. */
    CTRL_ERR_UNDEF = 0xff         /**< Bus grant timed out before execution. */
};

/** @brief Decode a little-endian 16-bit word.
 * @param p Two input bytes.
 * @return Decoded 16-bit value.
 */
static inline uint16_t control_get_u16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

/** @brief Decode a little-endian 32-bit word.
 * @param p Four input bytes.
 * @return Decoded 32-bit value.
 */
static inline uint32_t control_get_u32(const uint8_t *p)
{
    return (uint32_t)control_get_u16(p) | ((uint32_t)control_get_u16(p + 2) << 16);
}

/** @brief Encode a little-endian 16-bit word.
 * @param[out] p Two output bytes.
 * @param value Value to encode.
 */
static inline void control_put_u16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

/** @brief Encode a little-endian 32-bit word.
 * @param[out] p Four output bytes.
 * @param value Value to encode.
 */
static inline void control_put_u32(uint8_t *p, uint32_t value)
{
    control_put_u16(p, (uint16_t)value);
    control_put_u16(p + 2, (uint16_t)(value >> 16));
}

/** @brief Read the stream byte count.
 * @return Remaining operand bytes plus reply bytes.
 */
uint8_t control_sel_read(void);
/** @brief Cancel the current stream and select a command.
 * @param data New CTRL opcode.
 */
void control_sel_write(uint8_t data);
/** @brief Read one DATA reply byte.
 * @return Next reply byte, or FFh when no reply remains.
 */
uint8_t control_dat_read(void);
/** @brief Accept one DATA operand byte.
 * @param data Next operand byte; ignored when no operands remain.
 */
void control_dat_write(uint8_t data);
/** Reset framing and all per-session settings. */
void control_reset(void);

#ifdef Z80CTRL_HOST
/** Inject a failed request into the host benchmark. */
void control_mock_fail_reply(void);
#endif
