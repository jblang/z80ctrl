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
 * @brief Standalone BDOS launch directory and guest startup data.
 */

#include <string.h>

#include "internal.h"
#include "dma.h"
#include "memory.h"

#if FEAT_CPM_FAT
/** @brief Address of the default CP/M filename fields. */
#define DEFFCB 0x5c
/** @brief Address of the default DMA buffer, which initially holds the command tail. */
#define DEFDMA 0x80

uint8_t bdos_initial_user;
/** @brief Absolute FAT directory captured for standalone drive A:. */
static char root_dir[BDOS_ROOT_MAX];

/** @brief Select standalone drive A and utility paths during a monitor COM launch. */
static bool launch_active;

/** @brief Select the file conventions for an accepted request.
 * @return True for the standalone ZSDOS runtime.
 */
bool launch_standalone(void)
{
    return FEAT_BDOS_FAT && launch_active;
}

/** @brief Resolve standalone drive A.
 * @return Absolute FAT directory captured at launch.
 */
const char* launch_root(void)
{
    return root_dir;
}

FRESULT bdos_capture_launch_root(void)
{
    return f_getcwd(root_dir, sizeof root_dir);
}

uint8_t bdos_build_command_tail(int argc, char* argv[], char tail[BDOS_COMMAND_TAIL_SIZE])
{
    /* Encoded bytes so far, including the reserved length byte. */
    size_t used = 1;
    for (int i = 1; i < argc; i++) {
        /* Payload length of argument i, which follows the program name. */
        size_t len = strlen(argv[i]);
        // Leave room for the leading separator and the terminating NUL.
        if (len + 1 >= BDOS_COMMAND_TAIL_SIZE - used)
            return 0;
        tail[used++] = ' ';
        memcpy(tail + used, argv[i], len);
        used += len;
    }
    tail[0] = used - 1;
    memset(tail + used, 0, BDOS_COMMAND_TAIL_SIZE - used);
    return 1;
}

void bdos_init(int argc, char* argv[], const char tail[BDOS_COMMAND_TAIL_SIZE])
{
    drive_init();
    /* Combined page-zero filename fields for the first two arguments. */
    fcb_t deffcb;
    memset(&deffcb, 0, sizeof(fcb_t));
    if (argc >= 2)
        fcb_setdrivename(&deffcb.dr, deffcb.fn, argv[1]);
    else
        memset(deffcb.fn, ' ', 11);
    if (argc >= 3)
        fcb_setdrivename(deffcb.al, deffcb.al + 1, argv[2]);
    else
        memset(deffcb.al + 1, ' ', 11);
    mem_write16(DEFFCB, &deffcb, sizeof(fcb_t));
    mem_write16(DEFDMA, tail, BDOS_COMMAND_TAIL_SIZE);
    mem_write_banked(DMA_MAILBOX_ADDR + offsetof(bdos_mailbox_t, usernum), &bdos_initial_user, 1);
    launch_active = true;
}

void bdos_finish(void)
{
    launch_active = false;
}
#endif
