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
 * @file channel.h Programmable Control/Data byte-I/O channels
 */

#ifndef EMULATION_CHANNEL_H
#define EMULATION_CHANNEL_H

#include <stdint.h>

#define CHANNEL_COUNT          4u
#define CHANNEL_NONE           0u
#define CHANNEL_UART           1u
#define CHANNEL_ACIA           2u
#define CHANNEL_IOX            3u
#define CHANNEL_FAT            4u

#define CHANNEL_F_RO_CTRL      (1u << 0)
#define CHANNEL_F_AUTO_RESET   (1u << 1)

typedef struct __attribute__((packed)) {
    uint8_t status;    /* +0: out: DMA_ST_* */
    uint8_t chan;      /* +1: in: channel index (0..3) */
    uint8_t type;      /* +2: in/out: CHANNEL_* */
    uint8_t unit;      /* +3: in/out: UART/ACIA 0..1, IOX 1..7, FAT 0..3 */
    uint8_t reg;       /* +4: in/out: selected IOX reg or ACIA/UART ctrl */
    uint8_t flags;     /* +5: in/out: CHANNEL_F_* */
    uint8_t ctrl_port; /* +6: in/out: Z80 CTRL port (0xFF = unchanged/unassigned) */
    uint8_t data_port; /* +7: in/out: Z80 DATA port (0xFF = unchanged/unassigned) */
} channel_mailbox_t;

_Static_assert(sizeof(channel_mailbox_t) == 8, "channel_mailbox_t size");

void channel_reset(void);
void channel_cfg(channel_mailbox_t* mb);
void channel_info(channel_mailbox_t* mb);

uint8_t channel_ctl0_read(void);
void channel_ctl0_write(uint8_t data);
uint8_t channel_dat0_read(void);
void channel_dat0_write(uint8_t data);

uint8_t channel_ctl1_read(void);
void channel_ctl1_write(uint8_t data);
uint8_t channel_dat1_read(void);
void channel_dat1_write(uint8_t data);

uint8_t channel_ctl2_read(void);
void channel_ctl2_write(uint8_t data);
uint8_t channel_dat2_read(void);
void channel_dat2_write(uint8_t data);

uint8_t channel_ctl3_read(void);
void channel_ctl3_write(uint8_t data);
uint8_t channel_dat3_read(void);
void channel_dat3_write(uint8_t data);

#endif
