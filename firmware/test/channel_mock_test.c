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

#ifdef USE_RTC
#include "rtc.h"
#endif

void test_iox_startup(void);
void test_iox(void);

/* Minimal mock GPIO/bus/peripheral environment for testing z8cchan + io + sio end-to-end */
static uint8_t address, bus_in, bus_latch, control;
static bool driving;

static uint16_t mock_rx[2];
static uint16_t mock_tx[2];
static uint16_t mock_txfree[2];
static uint8_t mock_rx_byte[2];
static uint8_t mock_last_tx[2];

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

static uint32_t timer_ticks;
static unsigned tick_samples;

uint32_t dma_timer_ticks(void)
{
    tick_samples++;
    return timer_ticks;
}

static void test_timer_ports(void)
{
    channel_mailbox_t mb = { .chan = 3, .type = CHANNEL_IOX, .reg = 0x0c,
                             .ctrl_port = 0x34, .data_port = 0x35 };
    channel_cfg(&mb);
    assert(mb.status == DMA_ST_OK);
    tick_samples = 0;
    port_out(4, 0x0b);
    assert(port_in(5) == 50);
    port_out(4, 0x0f);
    assert(port_in(5) == 0 && tick_samples == 0);

    timer_ticks = 0x123456ff;
    port_out(4, 0x0c);
    assert(port_in(5) == 0xff);
    timer_ticks++;
    assert(port_in(5) == 0 && port_in(4) == 0x0c);
    timer_ticks = UINT32_MAX;
    assert(port_in(0x35) == 0xff);
    timer_ticks++;
    assert(tick_samples == 3);

    // Interleave two snapshots and write every selector. Only reading 0Ch resamples.
    for (uint8_t reg = 0x0b; reg <= 0x0f; reg++) {
        port_out(4, reg);
        port_out(5, 0);
    }
    assert(port_in(5) == 0x12);
    port_out(4, 0x0d);
    assert(port_in(5) == 0x57);
    port_out(4, 0x0e);
    assert(port_in(5) == 0x34 && port_in(5) == 0x34);
    port_out(0x34, 0x0f);
    assert(port_in(0x35) == 0xff && tick_samples == 3);
    port_out(4, 0x0c);
    assert(port_in(5) == 0 && tick_samples == 4);
    port_out(4, 0x0f);
    assert(port_in(5) == 0);

    mb.reg = 0x0f;
    channel_cfg(&mb);
    assert(mb.status == DMA_ST_OK && port_in(0x35) == 0);
    timer_ticks = UINT32_MAX;
    port_out(4, 0x0c);
    assert(port_in(5) == 0xff);
    channel_iox_reset();
    port_out(4, 0x0d);
    assert(port_in(5) == 0);
    channel_reset();
}

#ifdef USE_RTC
static rtc_time_t clock_value;
static unsigned clock_reads, clock_writes;
static uint8_t ram[96], capacity;

void rtc_get(rtc_time_t* value) { *value = clock_value; clock_reads++; }
void rtc_set(const rtc_time_t* value) { clock_value = *value; clock_writes++; }
uint8_t rtc_nvram_size(void) { return capacity; }
uint8_t rtc_nvram_read(uint8_t index) { return index < capacity ? ram[index] : 0xff; }
void rtc_nvram_write(uint8_t index, uint8_t data) { if (index < capacity) ram[index] = data; }

static uint8_t read_field(uint8_t selector)
{
    port_out(4, selector);
    return port_in(5);
}

static void write_field(uint8_t selector, uint8_t data)
{
    port_out(4, selector);
    port_out(5, data);
}

static void test_clock(void)
{
    const uint8_t fields[] = { 24, 2, 29, 23, 58, 59, 5 };
    clock_reads = clock_writes = 0;
    clock_value = (rtc_time_t){ 0x24, 2, 0x29, 0x23, 0x58, 0x59, 5 };
    assert(read_field(7) == 0 && read_field(5) == 59);
    clock_value.second = 0x12;
    assert(port_in(5) == 12 && port_in(4) == 5);
    write_field(5, 59);
    assert(!clock_writes && clock_value.second == 0x12);
    clock_value.second = 0x59;
    write_field(7, 1);
    assert(port_in(5) == 1 && clock_reads == 3);
    timer_ticks = 0xabcdef12;
    assert(read_field(0x0c) == 0x12 && read_field(0x0f) == 0xab);
    clock_value = (rtc_time_t){ 0x24, 3, 1, 0, 0, 0, 6 };
    for (uint8_t i = 0; i < sizeof fields; i++)
        assert(read_field(i) == fields[i]);
    assert(clock_reads == 3);

    channel_mailbox_t mb = { .chan = 3, .type = CHANNEL_IOX, .reg = 7,
                             .ctrl_port = 0x34, .data_port = 0x35 };
    channel_cfg(&mb);
    assert(mb.status == DMA_ST_OK && port_in(0x35) == 0xff);
    port_out(0x35, 0);
    port_out(0x35, 2);
    assert(read_field(7) == 1 && !clock_writes);

    // Never apply invalid dates, non-BCD values or a partially edited calendar.
    write_field(0, 23);
    write_field(7, 2);
    assert(!clock_writes && port_in(5) == 1);
    write_field(0, 160);
    write_field(7, 2);
    assert(!clock_writes && read_field(0) == 0xff);
    write_field(0, 24);
    write_field(6, 0);
    write_field(7, 2);
    assert(!clock_writes);
    write_field(6, 5);
    write_field(5, 60);
    write_field(7, 2);
    assert(!clock_writes);
    write_field(5, 37);
    write_field(7, 2);
    assert(clock_writes == 1 && port_in(5) == 0);
    assert(clock_value.day == 0x29 && clock_value.second == 0x37);

    write_field(7, 1);
    write_field(5, 1);
    write_field(7, 0);
    assert(read_field(5) == 37 && clock_writes == 1);
    for (unsigned n = 0; n < 2; n++) {
        capacity = n ? 96 : 31;
        assert(read_field(8) == capacity);
        write_field(9, capacity - 1);
        assert(port_in(5) == capacity - 1);
        port_out(0x34, 9);
        port_out(0x35, 1);
        write_field(10, 0x9a);
        assert(port_in(5) == 0x9a && ram[capacity - 1] == 0x9a && !ram[1]);
        write_field(9, capacity);
        write_field(10, 1);
        assert(port_in(5) == 0xff);
        assert(ram[capacity - 1] == 0x9a && !ram[0]);
    }
    write_field(7, 1);
    write_field(9, 1);
    mb.chan = 2;
    mb.ctrl_port = mb.data_port = 0xff;
    channel_cfg(&mb);
    assert(mb.status == DMA_ST_OK && read_field(7) == 0 && read_field(9) == 0xff);
    write_field(7, 1);
    write_field(9, 1);
    channel_iox_reset();
    assert(read_field(7) == 0 && read_field(9) == 0xff);
    write_field(7, 1);
    write_field(9, 1);
    channel_reset();
    assert(read_field(7) == 0 && read_field(9) == 0xff && clock_writes == 1);
    channel_reset();
}
#endif

int main(void)
{
    bus_in = 0xff;
    test_iox_startup();
    iorq_init();
    test_iox();
    channel_reset();
    test_timer_ports();

#ifdef USE_RTC
    test_clock();
#endif

    /* Default channel info */
    channel_mailbox_t mb = { .chan = 0 };
    channel_info(&mb);
    assert(mb.status == DMA_ST_OK && mb.type == CHANNEL_UART && mb.unit == 0);
    assert(mb.ctrl_port == 0x00 && mb.data_port == 0x01);

    mb = (channel_mailbox_t){ .chan = 2 };
    channel_info(&mb);
    assert(mb.status == DMA_ST_OK && mb.type == CHANNEL_IOX && mb.unit == 0 && mb.reg == 0x10);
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
    assert(port_in(0x04) == 0x10);
    port_out(0x04, 0x24);
    port_out(0x05, 0x3c);
    assert(port_in(0x05) == 0x3c);
    port_out(0x04, 0x84);
    port_out(0x05, 0xa5);
    assert(port_in(0x04) == 0x84 && port_in(0x05) == 0xff);
    port_out(0x04, 0x24);
    assert(port_in(0x05) == 0x3c);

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
        .chan = 3, .type = CHANNEL_IOX, .unit = 1, .ctrl_port = 0x34, .data_port = 0x35,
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

    mb = (channel_mailbox_t){
        .chan = 3, .type = CHANNEL_IOX, .reg = 0x24, .flags = CHANNEL_F_RO_CTRL,
        .ctrl_port = 0x34, .data_port = 0x35,
    };
    channel_cfg(&mb);
    assert(mb.status == DMA_ST_OK);
    port_out(0x34, 0x25);
    assert(port_in(0x34) == 0x24 && port_in(0x35) == 0x3c);
    channel_reset();
    return 0;
}
