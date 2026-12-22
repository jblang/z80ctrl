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
 * @brief Native FAT mailbox dispatch and coordination with other file users.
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

void fat_close_all(void)
{
    if (FEAT_NATIVE_FAT) {
        file_close_all();
        directory_close_all();
    }
}

NOINLINE void fat_execute(uint16_t addr, uint8_t cmd)
{
    fat_mailbox_t mb;
    mem_read16(addr, &mb, sizeof mb);
    mb.reserved = 0;

    FRESULT fr;
    if (!FEAT_NATIVE_FAT) {
        fr = FR_NOT_ENABLED;
        if (cmd == FAT_CMD_READ || cmd == FAT_CMD_WRITE)
            mb.buf2 = 0;
    } else if (cmd == FAT_CMD_CLOSE && mb.handle == 0xff) {
        fat_close_all();
        fr = FR_OK;
    } else if (cmd >= FAT_CMD_CLOSE && cmd <= FAT_CMD_SYNC) {
        fr = file_request(&mb, cmd);
    } else if (cmd == FAT_CMD_READDIR || cmd == FAT_CMD_CLOSEDIR) {
        fr = directory_request(&mb, cmd);
    } else {
        fr = path_request(&mb, cmd);
    }
    mb.status = (uint8_t)fr;
    mem_write16(addr, &mb, sizeof mb);
}
