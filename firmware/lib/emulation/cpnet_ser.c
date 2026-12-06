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
 * @file cpnet_ser.c DRI CP/NET serial transport over virtual 6850 ACIA1
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "harvard.h"

#include "cpnet.h"

#define ASCII_SOH 0x01
#define ASCII_STX 0x02
#define ASCII_ETX 0x03
#define ASCII_EOT 0x04
#define ASCII_ENQ 0x05
#define ASCII_ACK 0x06
#define ASCII_NAK 0x15

#define ACIA_RDRF (1 << 0)
#define ACIA_TDRE (1 << 1)
#define ACIA_IRQ  (1 << 7)

typedef enum {
    RX_IDLE = 0,
    RX_SOH,
    RX_HDR,
    RX_HCS,
    RX_STX,
    RX_DAT,
    RX_ETX,
    RX_DCS,
    RX_EOT,
} rx_state_t;

typedef enum {
    TX_IDLE = 0,
    TX_ENQ,
    TX_WAIT_ENQ_ACK,
    TX_SOH,
    TX_HDR,
    TX_HCS,
    TX_WAIT_HDR_ACK,
    TX_STX,
    TX_DAT,
    TX_ETX,
    TX_DCS,
    TX_EOT,
    TX_WAIT_DAT_ACK,
} tx_state_t;

static uint8_t ser_ctrl;
static uint8_t rx_state;
static uint8_t tx_state;
static uint8_t tx_pending_ctrl;
static bool rx_bad;
static uint8_t rx_sum;
static uint8_t tx_sum;
static uint16_t rx_pos;
static uint16_t tx_pos;

static void ser_reset_framing(void)
{
    rx_state = RX_IDLE;
    tx_state = TX_IDLE;
    tx_pending_ctrl = 0;
    rx_bad = false;
    rx_sum = 0;
    tx_sum = 0;
    rx_pos = 0;
    tx_pos = 0;
}

void cpnet_ser_reset(void)
{
    ser_ctrl = 0;
    ser_reset_framing();
}

static bool ser_tx_available(void)
{
    if (tx_pending_ctrl != 0)
        return true;
    switch (tx_state) {
    case TX_IDLE:
    case TX_WAIT_ENQ_ACK:
    case TX_WAIT_HDR_ACK:
    case TX_WAIT_DAT_ACK:
        return false;
    default:
        return true;
    }
}

static uint8_t ser_rx_ready(void)
{
    if ((ser_ctrl & 0x03) == 0x03 || (ser_ctrl & 0x60) == 0x40)
        return 0;
    return ser_tx_available() ? 1 : 0;
}

uint8_t cpnet_ser_status(void)
{
    if ((ser_ctrl & 0x03) == 0x03)
        return 0;

    uint8_t status = ACIA_TDRE; /* DCD=0, CTS=0, TDRE=1 */
    if (ser_rx_ready()) {
        status |= ACIA_RDRF;
        if (ser_ctrl & 0x80)
            status |= ACIA_IRQ;
    }
    return status;
}

void cpnet_ser_control(uint8_t data)
{
    if ((data & 0x03) == 0x03)
        ser_reset_framing();
    ser_ctrl = data;
}

uint8_t cpnet_ser_irq_pending(void)
{
    if (!(ser_ctrl & 0x80))
        return 0;
    return ser_rx_ready();
}

static uint8_t pkt_get_hdr(const cpnet_msg_t* p, uint8_t idx)
{
    switch (idx) {
    case 0: return p->fmt;
    case 1: return p->did;
    case 2: return p->sid;
    case 3: return p->fnc;
    default: return p->siz;
    }
}

static void pkt_set_hdr(cpnet_msg_t* p, uint8_t idx, uint8_t val)
{
    switch (idx) {
    case 0: p->fmt = val; break;
    case 1: p->did = val; break;
    case 2: p->sid = val; break;
    case 3: p->fnc = val; break;
    default: p->siz = val; break;
    }
}

uint8_t cpnet_ser_read(void)
{
    if (!ser_rx_ready())
        return 0;

    if (tx_pending_ctrl != 0) {
        uint8_t ch = tx_pending_ctrl;
        tx_pending_ctrl = 0;
        return ch;
    }

    uint8_t ch = 0;
    switch (tx_state) {
    case TX_ENQ:
        ch = ASCII_ENQ;
        tx_state = TX_WAIT_ENQ_ACK;
        break;
    case TX_SOH:
        ch = ASCII_SOH;
        tx_sum = ch;
        tx_pos = 0;
        tx_state = TX_HDR;
        break;
    case TX_HDR:
        ch = pkt_get_hdr(&cpnet_pkt, (uint8_t)tx_pos++);
        tx_sum = (uint8_t)(tx_sum + ch);
        if (tx_pos == 5)
            tx_state = TX_HCS;
        break;
    case TX_HCS:
        ch = (uint8_t)(0u - tx_sum);
        tx_state = TX_WAIT_HDR_ACK;
        break;
    case TX_STX:
        ch = ASCII_STX;
        tx_sum = ch;
        tx_pos = 0;
        tx_state = TX_DAT;
        break;
    case TX_DAT:
        ch = cpnet_pkt.msg[tx_pos++];
        tx_sum = (uint8_t)(tx_sum + ch);
        if (tx_pos > cpnet_pkt.siz)
            tx_state = TX_ETX;
        break;
    case TX_ETX:
        ch = ASCII_ETX;
        tx_sum = (uint8_t)(tx_sum + ch);
        tx_state = TX_DCS;
        break;
    case TX_DCS:
        ch = (uint8_t)(0u - tx_sum);
        tx_state = TX_EOT;
        break;
    case TX_EOT:
        ch = ASCII_EOT;
        tx_state = TX_WAIT_DAT_ACK;
        break;
    default:
        break;
    }
    return ch;
}

static void start_rx_enq(void)
{
    tx_state = TX_IDLE;
    rx_state = RX_SOH;
    tx_pending_ctrl = ASCII_ACK;
}

static void handle_tx_ack(uint8_t data)
{
    if (data == ASCII_ENQ) {
        start_rx_enq();
        return;
    }
    if (data == ASCII_ACK) {
        if (tx_state == TX_WAIT_ENQ_ACK)
            tx_state = TX_SOH;
        else if (tx_state == TX_WAIT_HDR_ACK)
            tx_state = TX_STX;
        else
            tx_state = TX_IDLE;
        return;
    }
    /* On NAK or unexpected control byte, DRI snios.spr restarts RCVMSG waiting for ENQ. */
    if (cpnet_debug)
        printf_P(PSTR("cpnet_ser: tx retry state=%u rx=%02x\n"), tx_state, data);
    tx_state = TX_ENQ;
}

void cpnet_ser_write(uint8_t data)
{
    if ((ser_ctrl & 0x03) == 0x03)
        return;

    if (rx_state == RX_IDLE && (tx_state == TX_WAIT_ENQ_ACK || tx_state == TX_WAIT_HDR_ACK || tx_state == TX_WAIT_DAT_ACK)) {
        handle_tx_ack(data);
        return;
    }

    switch (rx_state) {
    case RX_IDLE:
        if (data == ASCII_ENQ)
            start_rx_enq();
        break;
    case RX_SOH:
        if (data == ASCII_ENQ) {
            tx_pending_ctrl = ASCII_ACK;
        } else if (data == ASCII_SOH) {
            rx_sum = data;
            rx_pos = 0;
            rx_state = RX_HDR;
        } else {
            tx_pending_ctrl = ASCII_NAK;
            rx_state = RX_IDLE;
        }
        break;
    case RX_HDR:
        pkt_set_hdr(&cpnet_pkt, (uint8_t)rx_pos++, data);
        rx_sum = (uint8_t)(rx_sum + data);
        if (rx_pos == 5)
            rx_state = RX_HCS;
        break;
    case RX_HCS:
        rx_sum = (uint8_t)(rx_sum + data);
        if (rx_sum != 0) {
            if (cpnet_debug)
                printf_P(PSTR("cpnet_ser: bad HCS\n"));
            tx_pending_ctrl = ASCII_NAK;
            rx_state = RX_IDLE;
        } else {
            tx_pending_ctrl = ASCII_ACK;
            rx_bad = false;
            rx_state = RX_STX;
        }
        break;
    case RX_STX:
        if (data != ASCII_STX)
            rx_bad = true;
        rx_sum = data;
        rx_pos = 0;
        rx_state = RX_DAT;
        break;
    case RX_DAT:
        cpnet_pkt.msg[rx_pos++] = data;
        rx_sum = (uint8_t)(rx_sum + data);
        if (rx_pos > cpnet_pkt.siz)
            rx_state = RX_ETX;
        break;
    case RX_ETX:
        if (data != ASCII_ETX)
            rx_bad = true;
        rx_sum = (uint8_t)(rx_sum + data);
        rx_state = RX_DCS;
        break;
    case RX_DCS:
        rx_sum = (uint8_t)(rx_sum + data);
        if (rx_sum != 0)
            rx_bad = true;
        rx_state = RX_EOT;
        break;
    case RX_EOT:
        rx_state = RX_IDLE;
        if (data != ASCII_EOT || rx_bad) {
            if (cpnet_debug)
                printf_P(PSTR("cpnet_ser: bad frame EOT=%02x bad=%u\n"), data, rx_bad);
            tx_pending_ctrl = ASCII_NAK;
            break;
        }
        tx_pending_ctrl = ASCII_ACK;
        if (cpnet_dispatch(&cpnet_pkt))
            tx_state = TX_ENQ;
        break;
    default:
        rx_state = RX_IDLE;
        break;
    }
}
