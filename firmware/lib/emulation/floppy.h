/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2003 J.B. Langston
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
 *  @file floppy.h MITS Altair 88-DISK Simulator
 */

#ifndef EMULATION_FLOPPY_H
#define EMULATION_FLOPPY_H

#include <stdint.h>

int floppy_bootload(void);
void floppy_unmount(uint8_t drv);
uint8_t floppy_mount(uint8_t drv, char* filename);
void floppy_select(uint8_t newdrv);
uint8_t floppy_status(void);
void floppy_control(uint8_t cmd);
uint8_t floppy_sector(void);
void floppy_write(uint8_t data);
uint8_t floppy_read(void);

#endif