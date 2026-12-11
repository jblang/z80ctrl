#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#include "avr_uart.h"
#include "ffwrap.h"
#include "io.h"
#include "mcp23s17.h"
#include "msxkey.h"
#include "acia.h"
#include "tms9918.h"
#include "channel.h"
#include "dma.h"
#include "fat.h"

/* Minimal mock GPIO/bus/peripheral environment for testing z8cchan + io + sio end-to-end */
static uint8_t address, bus_in, bus_latch, control;
static bool driving;

static uint16_t mock_rx[2];
static uint16_t mock_tx[2];
static uint16_t mock_txfree[2];
static uint8_t mock_rx_byte[2];
static uint8_t mock_last_tx[2];

static uint8_t mock_iox[8][0x20];
static uint8_t mock_fat_status[FAT_MAX_FILES];
static uint8_t mock_fat_byte[FAT_MAX_FILES];
static uint8_t mock_fat_last_wr[FAT_MAX_FILES];
static uint8_t mock_fat_last_ctl[FAT_MAX_FILES];
static unsigned mock_fat_ctl_calls[FAT_MAX_FILES];

void mock_gpio_direction(uint8_t port, uint8_t mask, bool output)
{
    (void)port;
    (void)mask;
    driving = output;
}

void mock_gpio_write(uint8_t port, uint8_t value)
{
    if (port == A)
        address = value;
    else if (port == C)
        bus_latch = value;
}

uint8_t mock_gpio_read(uint8_t port)
{
    if (port == A)
        return address;
    if (port == C)
        return driving ? bus_latch : bus_in;
    if (port == D)
        return control;
    return 0;
}

void mock_gpio_control(uint8_t port, uint8_t mask, bool high)
{
    (void)port;
    if (port == D && mask == RD) {
        if (high)
            control |= mask;
        else
            control &= ~mask;
    }
}

void mock_gpio_toggle(uint8_t port, uint8_t mask) { (void)port; (void)mask; }
void iox0_set(uint8_t reg, uint8_t mask) { (void)reg; (void)mask; }
void iox0_clear(uint8_t reg, uint8_t mask) { (void)reg; (void)mask; }
void iox0_write(uint8_t reg, uint8_t data) { (void)reg; (void)data; }
uint8_t iox0_read(uint8_t reg) { (void)reg; return 0xff; }
void clk_run(void) {}
void clk_stop(void) {}
uint8_t bus_request(void) { return 1; }
uint8_t bus_release(void) { return 1; }

uint16_t uart_testrx(uint8_t uart) { return mock_rx[uart & 1]; }
uint16_t uart_testtx(uint8_t uart) { return mock_tx[uart & 1]; }
uint16_t uart_txfree(uint8_t uart) { return mock_txfree[uart & 1]; }
uint8_t uart_getc(uint8_t uart)
{
    uart &= 1;
    if (mock_rx[uart] > 0)
        mock_rx[uart]--;
    return mock_rx_byte[uart];
}
void uart_putc(uint8_t uart, uint8_t d) { mock_last_tx[uart & 1] = d; }

FRESULT ffw_open(FIL* f, FILE* stream, const TCHAR* fn, BYTE m)
{
    (void)f; (void)stream; (void)fn; (void)m;
    return FR_DENIED;
}
FRESULT ffw_close(FIL* f) { (void)f; return FR_OK; }
FRESULT ffw_read(FIL* f, void* b, UINT btr, UINT* br) { (void)f; (void)b; (void)btr; *br = 0; return FR_OK; }
FRESULT ffw_write(FIL* f, const void* b, UINT btw, UINT* bw) { (void)f; (void)b; *bw = btw; return FR_OK; }

uint8_t iox_read(uint8_t chipaddr, uint8_t regaddr) { return mock_iox[chipaddr & 7][regaddr & 0x1f]; }
void iox_write(uint8_t chipaddr, uint8_t regaddr, uint8_t data) { mock_iox[chipaddr & 7][regaddr & 0x1f] = data; }

uint8_t fat_chan_status(uint8_t handle) { return mock_fat_status[handle]; }
uint8_t fat_chan_read(uint8_t handle) { return mock_fat_byte[handle]; }
void fat_chan_write(uint8_t handle, uint8_t data) { mock_fat_last_wr[handle] = data; }
void fat_chan_control(uint8_t handle, uint8_t data)
{
    mock_fat_last_ctl[handle] = data;
    mock_fat_ctl_calls[handle]++;
}

uint8_t tms_detect(void) { return TMS_BASE; }
void tms_save_status(uint8_t d) { (void)d; }
void tms_save_reg(uint8_t d) { (void)d; }
uint8_t msxkey_scanrow(void) { return 0; }
void msxkey_setrow(uint8_t r) { (void)r; }
uint8_t floppy_status(void) { return 0; }
uint8_t floppy_sector(void) { return 0; }
uint8_t floppy_read(void) { return 0; }
void floppy_select(uint8_t d) { (void)d; }
void floppy_control(uint8_t d) { (void)d; }
void floppy_write(uint8_t d) { (void)d; }
uint8_t dma_probe(void) { return DMA_MAGIC; }
void dma_command(uint8_t d) { (void)d; }

int printf_P(const char* fmt, ...) { (void)fmt; return 0; }

static uint8_t port_in(uint8_t port)
{
    address = port;
    control = WR;
    bus_in = 0xff;
    return iorq_dispatch();
}

static void port_out(uint8_t port, uint8_t data)
{
    address = port;
    control = RD;
    bus_in = data;
    (void)iorq_dispatch();
}

int main(void)
{
    bus_in = 0xff;
    iorq_init();

    /* Default channel info */
    channel_mailbox_t mb = { .chan = 0 };
    channel_info(&mb);
    assert(mb.status == DMA_ST_OK && mb.type == CHANNEL_UART && mb.unit == 0);
    assert(mb.ctrl_port == 0x00 && mb.data_port == 0x01);

    mb = (channel_mailbox_t){ .chan = 2 };
    channel_info(&mb);
    assert(mb.status == DMA_ST_OK && mb.type == CHANNEL_IOX && mb.unit == 1);
    assert(mb.ctrl_port == 0x04 && mb.data_port == 0x05);

    mb = (channel_mailbox_t){ .chan = 3 };
    channel_info(&mb);
    assert(mb.status == DMA_ST_OK && mb.type == CHANNEL_NONE);
    assert(mb.ctrl_port == 0xff && mb.data_port == 0xff);

    /* Ch 0 UART mode via 0x00/0x01 */
    mock_rx[0] = 2;
    mock_txfree[0] = 16;
    mock_tx[0] = 0;
    mock_rx_byte[0] = 'K';
    assert(port_in(0x00) == 0x07);
    assert(port_in(0x01) == 'K');
    port_out(0x01, 'Z');
    assert(mock_last_tx[0] == 'Z');
    port_out(0x00, 0x01); /* flush remaining RX */
    assert(mock_rx[0] == 0);

    /* Ch 2 IOX mode via 0x04/0x05 */
    mock_iox[1][GPIOA] = 0x3c;
    port_out(0x04, GPIOA);
    assert(port_in(0x04) == GPIOA);
    assert(port_in(0x05) == 0x3c);
    port_out(0x05, 0xa5);
    assert(mock_iox[1][GPIOA] == 0xa5);

    /* Altair 0x10..0x13 aliases */
    assert(port_in(0x10) == 0x06);
    port_out(0x10, 0x01); /* read-only at 0x10: ignored */

    /* Reconfigure Ch 3 to FAT handle 2 on ports 0x30/0x31 with AUTO_RESET */
    mock_fat_status[2] = 0x03;
    mock_fat_byte[2] = 0x7e;
    mb = (channel_mailbox_t){
        .chan = 3, .type = CHANNEL_FAT, .unit = 2, .reg = 0,
        .flags = CHANNEL_F_AUTO_RESET, .ctrl_port = 0x30, .data_port = 0x31,
    };
    channel_cfg(&mb);
    assert(mb.status == DMA_ST_OK && mb.ctrl_port == 0x30 && mb.data_port == 0x31);
    assert(mock_fat_ctl_calls[2] == 1 && mock_fat_last_ctl[2] == 0x01);
    assert(port_in(0x30) == 0x03);
    assert(port_in(0x31) == 0x7e);
    port_out(0x31, 'F');
    assert(mock_fat_last_wr[2] == 'F');

    /* Move Ch 3 to 0x32/0x33 in SIO mode: old 0x30/0x31 must become unassigned */
    mock_rx[1] = 1;
    mock_txfree[1] = 8;
    mb = (channel_mailbox_t){
        .chan = 3, .type = CHANNEL_ACIA, .unit = 1, .reg = 0x80,
        .flags = CHANNEL_F_RO_CTRL, .ctrl_port = 0x32, .data_port = 0x33,
    };
    channel_cfg(&mb);
    assert(mb.status == DMA_ST_OK && mb.ctrl_port == 0x32 && mb.data_port == 0x33);
    assert(iorq_find_device(Z80CTRL_CTL3) == 0x32);
    assert(port_in(0x30) == 0xff && port_in(0x31) == 0xff);
    assert(port_in(0x32) == 0x83); /* SIO RX+TX+IRQ */
    port_out(0x32, 0x03); /* RO_CTRL: master reset write ignored */
    assert(port_in(0x32) == 0x83);

    /* Guardrails: reject protected/busy/invalid args atomically */
    mb = (channel_mailbox_t){
        .chan = 3, .type = CHANNEL_UART, .unit = 0, .ctrl_port = 0x07, .data_port = 0x34,
    };
    channel_cfg(&mb);
    assert(mb.status == DMA_ST_RO);

    mb = (channel_mailbox_t){
        .chan = 3, .type = CHANNEL_UART, .unit = 0, .ctrl_port = TMS_BASE, .data_port = 0x34,
    };
    channel_cfg(&mb);
    assert(mb.status == DMA_ST_RO);

    mb = (channel_mailbox_t){
        .chan = 3, .type = CHANNEL_UART, .unit = 0, .ctrl_port = 0x08, .data_port = 0x34,
    };
    channel_cfg(&mb);
    assert(mb.status == DMA_ST_RO);

    mb = (channel_mailbox_t){
        .chan = 3, .type = CHANNEL_IOX, .unit = 0, .ctrl_port = 0x34, .data_port = 0x35,
    };
    channel_cfg(&mb);
    assert(mb.status == DMA_ST_RANGE);

    mb = (channel_mailbox_t){
        .chan = 3, .type = CHANNEL_UART, .unit = 0, .ctrl_port = 0x34, .data_port = 0x34,
    };
    channel_cfg(&mb);
    assert(mb.status == DMA_ST_RANGE);

    /* State remained intact after rejected calls */
    assert(port_in(0x34) == 0xff);
    mb = (channel_mailbox_t){ .chan = 3 };
    channel_info(&mb);
    assert(mb.type == CHANNEL_ACIA && mb.ctrl_port == 0x32 && mb.data_port == 0x33);

    /* channel_reset() removes dynamic ports and restores defaults */
    channel_reset();
    assert(port_in(0x32) == 0xff && port_in(0x33) == 0xff);
    mb = (channel_mailbox_t){ .chan = 3 };
    channel_info(&mb);
    assert(mb.type == CHANNEL_NONE && mb.ctrl_port == 0xff && mb.data_port == 0xff);

    return 0;
}
