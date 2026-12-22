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
 * @brief SIMH paper tape reader and punch on ACIA1.
 */

#include "internal.h"

#if FEAT_SIMH_PSEUDO
#include <stdio.h>
#include "acia.h"
#include "harvard.h"

/* Tape status is independent of the 6850 controls. */
enum {
    TAPE_NORMAL, /**< Use the regular ACIA input route. */
    TAPE_READY, /**< Read from the tape file. */
    TAPE_BLOCKED = 0x80, /**< Mask shared by pending and exhausted readers. */
    TAPE_PENDING = TAPE_BLOCKED, /**< Block the previous route while attaching a reader. */
    TAPE_EOF /**< Suppress input after the first EOF byte. */
};
enum {
    TAPE_OUTPUT_OWNED = 1, /**< Close the guest punch on exit. */
    TAPE_INPUT_OWNED = 2, /**< Close the guest reader on exit. */
    TAPE_WRITE_FAILED = 4 /**< Discard further writes to the failed punch. */
};
static uint8_t tape_reader; /**< Current ACIA1 reader state. */
static uint8_t tape_flags; /**< Guest file ownership and punch error bits. */

/** @brief Publish the current reader state alongside both ACIA1 routes. */
static void refresh(void)
{
    acia_refresh_reader(tape_reader);
}

NOINLINE void tape_clear(uint8_t dir)
{
    if (dir == ACIA_INPUT) {
        tape_flags &= (uint8_t)~TAPE_INPUT_OWNED;
        tape_reader = TAPE_NORMAL;
    } else {
        tape_flags &= (uint8_t)~(TAPE_OUTPUT_OWNED | TAPE_WRITE_FAILED);
    }
    refresh();
}

void tape_prepare_read(void)
{
    tape_reader = TAPE_PENDING;
    acia_clear_reader_reset();
    refresh();
}

bool tape_detach(uint8_t dir)
{
    if (!acia_close_tape(dir))
        return false;
    tape_clear(dir);
    return true;
}

bool tape_attach(uint8_t dir, const char* filename)
{
    uint8_t mode = acia_tape_mode(dir);
    if (mode == ACIA_UART0 || mode == ACIA_UART1) {
        puts_P(PSTR("SIMH: ACIA1 connected to UART"));
        return false;
    }
    if (!tape_detach(dir))
        return false;
    if (dir == ACIA_INPUT)
        tape_prepare_read();
    if (!acia_open_tape(dir, filename))
        return false;
    if (dir == ACIA_INPUT) {
        tape_flags |= TAPE_INPUT_OWNED;
        tape_reader = TAPE_READY;
    } else {
        tape_flags |= TAPE_OUTPUT_OWNED;
    }
    refresh();
    return true;
}

void tape_rewind(void)
{
    if (acia_tape_mode(ACIA_INPUT) == ACIA_FILE) {
        tape_prepare_read();
        if (acia_rewind_tape())
            tape_reader = TAPE_READY;
    }
}

void tape_end(void)
{
    if (tape_flags & TAPE_OUTPUT_OWNED)
        tape_detach(ACIA_OUTPUT);
    if (tape_flags & TAPE_INPUT_OWNED)
        tape_detach(ACIA_INPUT);
    tape_reader = TAPE_NORMAL;
    refresh();
}

bool tape_input_blocked(void)
{
    return tape_reader & TAPE_BLOCKED;
}

bool tape_mark_eof(void)
{
    if (tape_reader != TAPE_READY)
        return false;
    tape_reader = TAPE_EOF;
    return true;
}

bool tape_write_failed(void)
{
    return tape_flags & TAPE_WRITE_FAILED;
}

void tape_mark_write_error(void)
{
    if (tape_flags & TAPE_OUTPUT_OWNED)
        tape_flags |= TAPE_WRITE_FAILED;
}

bool tape_status(uint8_t* input)
{
    uint8_t reader = tape_reader;
    if (reader == TAPE_NORMAL)
        return false;
    if (reader == TAPE_PENDING && (*input == ACIA_UART0 || *input == ACIA_UART1))
        tape_reader = TAPE_NORMAL;
    *input = reader == TAPE_READY ? ACIA_FILE : ACIA_UNATTACHED;
    return true;
}
#endif
