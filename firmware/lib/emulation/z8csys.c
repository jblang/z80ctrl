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
 * @file z8csys.c RomWBW system control, RTC wrapper, and SCTIM 50 Hz timer
 */

#include <stdint.h>
#include <string.h>

#include "avr_uart.h"
#include "bus.h"
#include "harvard.h"
#ifdef USE_RTC
#include "rtc.h"
#include "rtc_bcd.h"
#endif
#include "z8csys.h"

#define Z8C_ST_OK      0
#define Z8C_ST_RANGE   2
#define Z8C_ST_NOMEDIA 4

/* RomWBW SER_BAUD* 5-bit table: V = 75 * 2^X * 3^Y, index = (Y << 4) | X */
static const uint32_t baud_table[32] PROGMEM = {
    75UL, 150UL, 300UL, 600UL, 1200UL, 2400UL, 4800UL, 9600UL,
    19200UL, 38400UL, 76800UL, 153600UL, 307200UL, 614400UL, 1228800UL, 2457600UL,
    225UL, 450UL, 900UL, 1800UL, 3600UL, 7200UL, 14400UL, 28800UL,
    57600UL, 115200UL, 230400UL, 460800UL, 921600UL, 1843200UL, 3686400UL, 7372800UL
};

static uint8_t base_clkdiv = 2;
static uint8_t uart_baud_code[2] = { 0x19, 0x19 }; /* 115200 bps default */

static volatile uint8_t sctim_div = 0;
static volatile uint8_t sctim_tick = 0;
static volatile uint8_t sctim_enabled = 0;
static volatile uint8_t sctim_pending = 0;

void z8csys_on_z80_start(void)
{
    uint8_t div = get_clkdiv();
    base_clkdiv = div >= 2 ? div : 2;
    sctim_reset();
}

static uint16_t current_cpukhz(void)
{
    uint8_t div = get_clkdiv();
    if (div == 0)
        div = 2;
    return (uint16_t)((F_CPU / 1000UL) / div);
}

static void populate_sys_info(z8c_sys_mailbox_t* mb)
{
    uint8_t feat = Z8C_SYS_FEAT_CLKDIV | Z8C_SYS_FEAT_UART | Z8C_SYS_FEAT_SCTIM;
    uint8_t nvr = 0;
#ifdef USE_RTC
    feat |= Z8C_SYS_FEAT_WBWRTC;
    nvr = rtc_nvram_size();
#endif
    mb->features = feat;
    mb->clkdiv = get_clkdiv();
    mb->base_clkdiv = base_clkdiv;
    mb->cpukhz = current_cpukhz();
    mb->uart_baud[0] = uart_baud_code[0];
    mb->uart_baud[1] = uart_baud_code[1];
    mb->nvram_size = nvr;
    mb->reserved = 0;
}

void z8csys_get_info(z8c_sys_mailbox_t* mb)
{
    populate_sys_info(mb);
    mb->status = Z8C_ST_OK;
}

void z8csys_set_clkdiv(z8c_sys_mailbox_t* mb)
{
    uint8_t req = mb->clkdiv;
    if (req < 2) {
        populate_sys_info(mb);
        mb->status = Z8C_ST_RANGE;
        return;
    }
    set_clkdiv(req);
    clk_run();
    populate_sys_info(mb);
    mb->status = Z8C_ST_OK;
}

void z8csys_set_baud(z8c_baud_mailbox_t* mb)
{
    mb->reserved = 0;
    if (mb->uart > 1) {
        mb->status = Z8C_ST_RANGE;
        return;
    }
    uint8_t u = mb->uart;
    uint8_t code = mb->baud_code & 0x1fu;
    uint32_t baud = pgm_read_dword(&baud_table[code]);
    uart_flush();
    if (uart_init(u, baud)) {
        uart_baud_code[u] = code;
        mb->baud_code = code;
        mb->status = Z8C_ST_OK;
    } else {
        mb->baud_code = uart_baud_code[u];
        mb->status = Z8C_ST_RANGE;
    }
}

void z8cwrtc_get_time(z8c_rtc_mailbox_t* mb)
{
#ifdef USE_RTC
    struct tm t = { 0 };
    rtc_get_date(&t);
    mb->bcd[0] = rtc_to_bcd(t.tm_year % 100);
    mb->bcd[1] = rtc_to_bcd(t.tm_mon);
    mb->bcd[2] = rtc_to_bcd(t.tm_mday);
    mb->bcd[3] = rtc_to_bcd(t.tm_hour);
    mb->bcd[4] = rtc_to_bcd(t.tm_min);
    mb->bcd[5] = rtc_to_bcd(t.tm_sec);
    mb->bcd[6] = rtc_to_bcd(t.tm_wday);
    mb->nvram_size = rtc_nvram_size();
    mb->status = Z8C_ST_OK;
#else
    memset(mb->bcd, 0, sizeof mb->bcd);
    mb->nvram_size = 0;
    mb->status = Z8C_ST_NOMEDIA;
#endif
}

void z8cwrtc_set_time(z8c_rtc_mailbox_t* mb)
{
#ifdef USE_RTC
    struct tm t = { 0 };
    t.tm_year = rtc_from_bcd(mb->bcd[0]);
    t.tm_mon = rtc_from_bcd(mb->bcd[1]);
    t.tm_mday = rtc_from_bcd(mb->bcd[2]);
    t.tm_hour = rtc_from_bcd(mb->bcd[3]);
    t.tm_min = rtc_from_bcd(mb->bcd[4]);
    t.tm_sec = rtc_from_bcd(mb->bcd[5]);
    t.tm_wday = rtc_from_bcd(mb->bcd[6]);
    rtc_set_date(&t);
    mb->nvram_size = rtc_nvram_size();
    mb->status = Z8C_ST_OK;
#else
    mb->nvram_size = 0;
    mb->status = Z8C_ST_NOMEDIA;
#endif
}

void z8cwrtc_nvram_read(z8c_nvram_mailbox_t* mb)
{
#ifdef USE_RTC
    uint8_t size = rtc_nvram_size();
    mb->size = size;
    if (mb->index >= size) {
        mb->value = 0xff;
        mb->status = Z8C_ST_RANGE;
        return;
    }
    mb->value = rtc_nvram_read(mb->index);
    mb->status = Z8C_ST_OK;
#else
    mb->size = 0;
    mb->value = 0xff;
    mb->status = Z8C_ST_NOMEDIA;
#endif
}

void z8cwrtc_nvram_write(z8c_nvram_mailbox_t* mb)
{
#ifdef USE_RTC
    uint8_t size = rtc_nvram_size();
    mb->size = size;
    if (mb->index >= size) {
        mb->status = Z8C_ST_RANGE;
        return;
    }
    rtc_nvram_write(mb->index, mb->value);
    mb->status = Z8C_ST_OK;
#else
    mb->size = 0;
    mb->status = Z8C_ST_NOMEDIA;
#endif
}

void sctim_tick_100hz(void)
{
    sctim_div ^= 1;
    if (sctim_div) {
        sctim_tick++;
        if (sctim_enabled)
            sctim_pending = 1;
    }
}

void sctim_reset(void)
{
    sctim_enabled = 0;
    sctim_pending = 0;
}

uint8_t sctim_read(void)
{
    return (uint8_t)((sctim_pending ? 0x00 : 0x80) | (sctim_tick & 0x03));
}

void sctim_write(uint8_t data)
{
    sctim_enabled = (data & 0x80) ? 1 : 0;
    sctim_pending = 0;
}

uint8_t sctim_irq_pending(void)
{
    return (uint8_t)(sctim_enabled && sctim_pending);
}
