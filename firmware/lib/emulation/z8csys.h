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
 * @file z8csys.h RomWBW system control, RTC wrapper, and SCTIM 50 Hz timer
 */

#ifndef EMULATION_Z8CSYS_H
#define EMULATION_Z8CSYS_H

#include <stdint.h>

#define Z8C_SYS_MAGIC       0x5A
#define Z8C_SYS_FEAT_CLKDIV (1u << 0)
#define Z8C_SYS_FEAT_UART   (1u << 1)
#define Z8C_SYS_FEAT_SCTIM  (1u << 2)
#define Z8C_SYS_FEAT_WBWRTC (1u << 3)

typedef struct __attribute__((packed)) {
    uint8_t status;       /* +0: 0=OK, 2=RANGE */
    uint8_t features;     /* +1: Z8C_SYS_FEAT_* */
    uint8_t clkdiv;       /* +2: current clkdiv (in for SET_CLKDIV, out always) */
    uint8_t base_clkdiv;  /* +3: clkdiv captured at z80_run() entry */
    uint16_t cpukhz;      /* +4..5: (F_CPU/1000)/clkdiv, little-endian */
    uint8_t uart_baud[2]; /* +6: UART0, +7: UART1 RomWBW 5-bit SER_BAUD* code */
    uint8_t nvram_size;   /* +8: rtc_nvram_size() or 0 */
    uint8_t reserved;     /* +9: 0 */
} z8c_sys_mailbox_t;

_Static_assert(sizeof(z8c_sys_mailbox_t) == 10, "z8c_sys_mailbox_t must be 10 bytes");

typedef struct __attribute__((packed)) {
    uint8_t status;       /* +0: 0=OK, 2=RANGE */
    uint8_t uart;         /* +1: 0 or 1 */
    uint8_t baud_code;    /* +2: 5-bit SER_BAUD* code (in, updated to actual out) */
    uint8_t reserved;     /* +3: 0 */
} z8c_baud_mailbox_t;

_Static_assert(sizeof(z8c_baud_mailbox_t) == 4, "z8c_baud_mailbox_t must be 4 bytes");

typedef struct __attribute__((packed)) {
    uint8_t status;       /* +0: 0=OK, 4=NOMEDIA (!USE_RTC) */
    uint8_t bcd[7];       /* +1..7: YY MM DD HH MI SS WW (BCD) */
    uint8_t nvram_size;   /* +8: rtc_nvram_size() or 0 */
} z8c_rtc_mailbox_t;

_Static_assert(sizeof(z8c_rtc_mailbox_t) == 9, "z8c_rtc_mailbox_t must be 9 bytes");

typedef struct __attribute__((packed)) {
    uint8_t status;       /* +0: 0=OK, 2=RANGE, 4=NOMEDIA (!USE_RTC) */
    uint8_t index;        /* +1: NVRAM byte index */
    uint8_t value;        /* +2: byte value (out for read, in for write) */
    uint8_t size;         /* +3: rtc_nvram_size() or 0 */
} z8c_nvram_mailbox_t;

_Static_assert(sizeof(z8c_nvram_mailbox_t) == 4, "z8c_nvram_mailbox_t must be 4 bytes");

void z8csys_on_z80_start(void);
void z8csys_get_info(z8c_sys_mailbox_t* mb);
void z8csys_set_clkdiv(z8c_sys_mailbox_t* mb);
void z8csys_set_baud(z8c_baud_mailbox_t* mb);

void z8cwrtc_get_time(z8c_rtc_mailbox_t* mb);
void z8cwrtc_set_time(z8c_rtc_mailbox_t* mb);
void z8cwrtc_nvram_read(z8c_nvram_mailbox_t* mb);
void z8cwrtc_nvram_write(z8c_nvram_mailbox_t* mb);

void sctim_tick_100hz(void);
void sctim_reset(void);
uint8_t sctim_read(void);
void sctim_write(uint8_t data);
uint8_t sctim_irq_pending(void);

#endif
