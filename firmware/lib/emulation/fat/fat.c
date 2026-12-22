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
 * @ingroup guest
 * @brief Native FAT command dispatch and coordination with other file users.
 */

#include "internal.h"
#include "bdos/bdos.h"
#include "compiler.h"
#include "simh/image.h"
#include "memory.h"

FRESULT fat_close_bdos(void)
{
    if (!FEAT_CPM_FAT)
        return FR_OK;
    return bdos_close_all(false);
}

/** @brief Check access conflicts by FAT directory entry before opening or changing a path.
 * @param path FAT path to check.
 * @param writing Whether the operation requires write access.
 * @param close_bdos Close conflicting CP/M handles after the access check.
 * @return FR_OK for an available or absent file, otherwise the conflict or filesystem error.
 */
static FRESULT probe_file(const char* path, bool writing, bool close_bdos)
{
    FIL probe;
    FRESULT fr = f_open(&probe, path, FA_READ);
    if (fr != FR_OK)
        return fr == FR_NO_FILE ? FR_OK : fr;
    fr = simh_image_has_file(&probe) ? FR_DENIED :
        fat_check_open(&probe, writing);
    if (FEAT_CPM_FAT && fr == FR_OK && close_bdos)
        fr = bdos_close_file(&probe, !writing);
    FRESULT closed = f_close(&probe);
    return fr == FR_OK ? closed : fr;
}

FRESULT fat_guard_mutation(const char* path, bool close_bdos)
{
    return probe_file(path, true, close_bdos);
}

FRESULT fat_check_access(const char* path, uint8_t mode)
{
    bool mutating = (mode & (uint8_t)~FA_READ) != 0;
    FRESULT fr = probe_file(path, mutating, mode == FA_READ);
    return fr == FR_OK && mutating ? fat_close_bdos() : fr;
}

FRESULT fat_close_all(void)
{
    if (!FEAT_NATIVE_FAT)
        return FR_OK;
    FRESULT fr = file_close_all();
    FRESULT closed = directory_close_all();
    return fr == FR_OK ? closed : fr;
}

static uint16_t transfer_buffer; /**< Selected file transfer buffer address. */
static uint16_t transfer_length; /**< Selected requested transfer length. */
static uint16_t directory_buffer[FAT_MAX_DIRS]; /**< Bound metadata destinations. */
static bool buffer_valid; /**< Whether the buffer setter has completed. */
static bool length_valid; /**< Whether the length setter has completed. */

void fat_control_start(uint8_t cmd)
{
    if (cmd == 0x32)
        buffer_valid = false;
    if (cmd == 0x33)
        length_valid = false;
}

void fat_control_reset(void)
{
    buffer_valid = length_valid = false;
    for (uint8_t i = 0; i < FAT_MAX_DIRS; ++i)
        directory_buffer[i] = 0;
}

/** @brief Decode a little-endian word.
 * @param p Source bytes.
 * @return Decoded value.
 */
static uint16_t word(const uint8_t *p)
{
    return p[0] | ((uint16_t)p[1] << 8);
}

/** @brief Encode a little-endian word.
 * @param p Destination bytes.
 * @param v Value to encode.
 */
static void put_word(uint8_t *p, uint16_t v)
{
    p[0] = v;
    p[1] = v >> 8;
}

/** @brief Encode a little-endian long word.
 * @param p Destination bytes.
 * @param v Value to encode.
 */
static void put_long(uint8_t *p, uint32_t v)
{
    put_word(p, v);
    put_word(p + 2, v >> 16);
}

void fat_control_set(uint8_t cmd, uint16_t value)
{
    if (cmd == 0x32) {
        transfer_buffer = value;
        buffer_valid = true;
    } else {
        transfer_length = value;
        length_valid = true;
    }
}

void fat_control_execute(uint8_t cmd, uint8_t *data)
{
    fat_mailbox_t mb = {0};
    FRESULT fr = FR_NOT_ENABLED;
    uint8_t outcome = 0;
    if (FEAT_NATIVE_FAT) {
        switch (cmd) {
        case 0x31:
            fr = fat_close_all();
            for (uint8_t i = 0; i < FAT_MAX_DIRS; ++i)
                directory_buffer[i] = 0;
            break;
        case 0x34:
            mb.handle = data[0];
            mb.ofs = word(data + 1) | ((uint32_t)word(data + 3) << 16);
            fr = file_request(&mb, FAT_CMD_SEEK);
            break;
        case 0x35:
        case 0x36:
            mb.handle = data[0];
            fr = file_request(&mb, cmd);
            break;
        default:
            if (cmd >= 0x40 && cmd <= 0x47) {
                mb.handle = cmd & 3;
                mb.buf1 = transfer_buffer;
                mb.buf2 = buffer_valid && length_valid ? transfer_length : 0;
                fr = file_request(&mb, cmd < 0x44 ? FAT_CMD_READ : FAT_CMD_WRITE);
                if (fr == FR_INVALID_OBJECT || !buffer_valid || !length_valid) {
                    if (fr != FR_INVALID_OBJECT)
                        fr = FR_INVALID_PARAMETER;
                    mb.buf2 = 0;
                }
                if (fr == FR_OK && mb.buf2 != transfer_length)
                    outcome = cmd < 0x44 ? (mb.buf2 ? 0xfe : 0xfd) : FR_DENIED;
            } else if (cmd >= 0x48 && cmd <= 0x4b) {
                mb.handle = cmd & 3;
                fr = file_request(&mb, FAT_CMD_CLOSE);
            } else if (cmd >= 0x4c && cmd <= 0x4f) {
                mb.handle = cmd & 1;
                mb.buf1 = directory_buffer[mb.handle];
                fr = directory_request(&mb, cmd < 0x4e ? FAT_CMD_READDIR : FAT_CMD_CLOSEDIR);
                if (cmd >= 0x4e)
                    directory_buffer[mb.handle] = 0;
                else if (fr == FR_OK && mb.reserved)
                    outcome = 0xfd;
            } else {
                mb.buf1 = word(data);
                mb.buf2 = word(data + 2);
                if (cmd == 0x30)
                    mb.flags = data[2];
                if (cmd == 0x39) {
                    mb.handle = data[2];
                    mb.flags = data[3];
                }
                if (cmd == 0x3f)
                    mb.buf2 = data[2];
                if (cmd == 0x3a)
                    mb.buf1 = 0;
                if (cmd == 0x38 && (!mb.buf2 || mb.buf2 > UINT16_MAX - (sizeof(fat_stat_t) - 1)))
                    fr = FR_INVALID_PARAMETER;
                else
                    fr = path_request(&mb, cmd == 0x39 ? FAT_CMD_CHMOD : cmd == 0x3a ? FAT_CMD_GETFREE : cmd);
                if (cmd == 0x38 && fr == FR_OK)
                    directory_buffer[mb.handle] = mb.buf2;
            }
            break;
        }
    }
    data[0] = fr == FR_OK ? outcome : fr;
    if (cmd == 0x30 || cmd == 0x38)
        data[0] = fr == FR_OK ? mb.handle : 0x80 | fr;
    if (cmd == 0x30 || cmd == 0x34 || cmd == 0x3a)
        put_long(data + 1, fr == FR_OK ? mb.ofs : 0);
    if (cmd == 0x3a)
        put_word(data + 5, fr == FR_OK ? mb.buf2 : 0);
    if (cmd == 0x3f)
        data[1] = fr == FR_OK ? mb.buf2 : 0;
    if (cmd >= 0x40 && cmd <= 0x47)
        put_word(data + 1, mb.buf2);
}
