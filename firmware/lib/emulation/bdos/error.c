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

/*
 * Credit to RunCPM https://github.com/MockbaTheBorg/RunCPM for showing me
 * that emulating BDOS on a FAT filesystem was possible, and for serving as
 * a sanity check to help me understand BDOS behavior when I wasn't sure
 * from reading the BDOS assembly code.  No code has been copied though.
 */

/**
 * @file
 * @ingroup guest
 * @brief Translate FatFs failures to BDOS status words and log requests.
 */

#include <stdio.h>

#include "internal.h"
#include "compiler.h"
#include "ffwrap.h"
#include "harvard.h"

#if FEAT_CPM_FAT
#if FEAT_DEBUG_BDOS
uint8_t bdos_debug;

/** @brief Print a BDOS transaction and its FCB for diagnostics.
 * @param message Label in program memory.
 * @param mb Transaction fields to log.
 * @param fcb Optional decoded guest FCB.
 */
void error_log(const char* message, const bdos_mailbox_t* mb, const fcb_t* fcb)
{
    printf_P(PSTR("\n%S: BDOS %u   fcb %04xh   dma %04xh   ret %02x\n"),
        message, mb->func, mb->de, mb->dma, mb->ret);
    if (fcb != NULL)
        fcb_dump(fcb);
}
#endif

/** @brief Map a FatFs result to BDOS success or failure and log errors.
 * @param mb Request context for diagnostics.
 * @param fcb Optional FCB for diagnostics.
 * @param fr FatFs result.
 * @return BDOS_OK or BDOS_ERROR.
 */
uint8_t error_result(const bdos_mailbox_t* mb, const fcb_t* fcb, FRESULT fr)
{
    if (fr == FR_OK)
        return BDOS_OK;
    bool report = !(mb->error_mode & 1);
#if FEAT_DEBUG_BDOS
    report |= bdos_debug;
    if (report)
        error_log(PSTR("Error"), mb, fcb);
#else
    (void)fcb;
#endif
    if (report)
        printf_P(PSTR("FatFs error %d: %S\n"), fr, ffw_error(fr));
    return BDOS_ERROR;
}

/** @brief Translate a failed file operation, checking FAT attributes when access is denied.
 * @param root Resolved FAT directory.
 * @param mb Mailbox containing guest addresses and the CP/M function.
 * @param fcb Guest FCB staged in AVR memory.
 * @param flags Access and record direction bits from the function table.
 * @param st CP/M operation result.
 * @param fr FatFs detail for diagnostics and extended errors.
 * @return BDOS error word.
 */
NOINLINE uint16_t error_file(const char* root, const bdos_mailbox_t* mb,
                             const fcb_t* fcb, uint8_t flags, uint8_t st, FRESULT fr)
{
    uint8_t cmd = mb->func;
    if (st != BDOS_ERROR)
        return st;
    if (fr == FR_DISK_ERR || fr == FR_NOT_READY || fr == FR_WRITE_PROTECTED) {
        error_result(mb, fcb, fr);
        return fr == FR_WRITE_PROTECTED ? 0x02ff : 0x01ff;
    }
    if (fr == FR_DENIED && ((flags & BDOS_F_WRITE_RECORD) || cmd == F_DELETE || cmd == F_RENAME)) {
        FILINFO info;
        char path[BDOS_PATH_MAX];
        if (path_find(root, mb->usernum, fcb->fn, path, &info) == FR_OK &&
            (info.fattrib & AM_RDO))
            return 0x03ff;
    }
    if (!launch_standalone() && !ffw_missing(fr) && fr != FR_OK) {
        if (fr == FR_EXIST)
            return 0x08ff;
        if (fr == FR_INVALID_NAME || fr == FR_INVALID_PARAMETER)
            return 0x09ff;
        return 0x01ff;
    }
    if (fr == FR_OK)
        return st;
    if (fr == FR_NO_FILE && cmd != F_MAKE &&
        !(flags & (BDOS_F_READ_RECORD | BDOS_F_WRITE_RECORD)))
        return BDOS_ERROR;
    return error_result(mb, fcb, fr);
}

#endif
