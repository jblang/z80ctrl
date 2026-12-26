#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#include "avr_uart.h"
#include "ffwrap.h"
#include "io.h"
#include "iox.h"
#include "memory.h"
#include "msxkey.h"
#include "simh/acia.h"
#include "simh/image.h"
#include "simh/hdsk.h"
#include "simh/simh.h"
#include "tms9918.h"
#include "emulation_config.h"
#include "control.h"
#include "dma.h"
#include "rtc.h"

void test_iox_startup(void);
void test_iox(void);

/* Minimal mock GPIO/bus/peripheral environment for testing the z80ctrl ports end-to-end */
mem_type_t mem_type = MEM_512K_RAM;
static uint8_t address, bus_in, bus_latch, control;
static bool driving;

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
static uint8_t mock_divider = 2;
uint8_t get_clkdiv(void) { return mock_divider; }
void set_clkdiv(uint8_t div) { mock_divider = div; }
void clk_run(void) {}
void clk_stop(void) {}
uint8_t bus_request(void) { return 1; }
uint8_t bus_release(void) { return 1; }

uint16_t uart_testrx(uint8_t uart) { (void)uart; return 0; }
uint16_t uart_txfree(uint8_t uart) { (void)uart; return 1; }
uint8_t uart_getc(uint8_t uart) { (void)uart; return 0; }
void uart_putc(uint8_t uart, uint8_t d) { (void)uart; (void)d; }

FRESULT ffw_read(FIL* f, void* b, UINT btr, UINT* br) { (void)f; (void)b; (void)btr; *br = 0; return FR_OK; }
FRESULT ffw_write(FIL* f, const void* b, UINT btw, UINT* bw) { (void)f; (void)b; *bw = btw; return FR_OK; }

uint8_t tms_detect(void) { return 0xbe; }
void tms_save_status(uint8_t d) { (void)d; }
void tms_save_reg(uint8_t d) { (void)d; }
uint8_t msxkey_scanrow(void) { return 0; }
void msxkey_setrow(uint8_t r) { (void)r; }
uint8_t simh_floppy_status(void) { return 0; }
uint8_t simh_floppy_sector(void) { return 0; }
uint8_t simh_floppy_read(void) { return 0; }
void simh_floppy_select(uint8_t d) { (void)d; }
void simh_floppy_control(uint8_t d) { (void)d; }
void simh_floppy_write(uint8_t d) { (void)d; }
#if FEAT_SIMH_HDSK
uint8_t simh_hdsk_read(void) { return 0; }
void simh_hdsk_write(uint8_t d) { (void)d; }
#endif
#if FEAT_BLOCK_DISK
static uint8_t block_cmd;
static uint8_t block_ops[6];
void block_control_info(uint8_t unit, uint8_t record[5])
{
    memset(record, 0, 5);
    if (unit < 7) {
        record[0] = unit;
        record[4] = 1;
    }
}
uint8_t block_control_execute(uint8_t cmd, const uint8_t *operands)
{
    block_cmd = cmd;
    memcpy(block_ops, operands, sizeof block_ops);
    return CTRL_ERR_NONE;
}
#endif
#if FEAT_RTC
static rtc_time_t mock_clock;
static unsigned clock_writes;
void rtc_get(rtc_time_t *time) { *time = mock_clock; }
void rtc_set(const rtc_time_t *time) { clock_writes++; mock_clock = *time; }
#endif
#if FEAT_SIMH_PSEUDO
uint8_t simh_read(void) { return 0; }
void simh_write(uint8_t d) { (void)d; }
#endif
static uint32_t millis;
uint32_t timer_millis(void) { return millis; }
static unsigned calls, setters, reset_requests;
static uint16_t selected;
static uint8_t selected_cmd, flag_rodsk, flag_ermode;
void fat_control_start(uint8_t cmd) { (void)cmd; }
void fat_control_set(uint8_t cmd, uint16_t value) { setters++; selected_cmd = cmd; selected = value; }
void fat_control_reset(void) {}
void fat_control_execute(uint8_t cmd, uint8_t *data) { calls++; data[0] = cmd; }
void bdos_control_start(uint8_t cmd) { (void)cmd; }
void bdos_control_set(uint8_t cmd, uint16_t value) { setters++; selected_cmd = cmd; selected = value; }
void bdos_control_flags(uint8_t rodsk, uint8_t error_mode) { setters++; selected_cmd = CTRL_CMD_BDOS_FLAGS; flag_rodsk = rodsk; flag_ermode = error_mode; }
void bdos_control_reset(void) {}
void bdos_control_pending_reset(void) { reset_requests++; }
bool bdos_control_standalone(void) { return false; }
void bdos_control_execute(uint8_t cmd, uint8_t *data) { calls++; data[0] = cmd; }

static uint8_t guest[0x10000];
void mem_read16(uint16_t addr, void *buf, uint16_t len) { memcpy(buf, guest + addr, len); }
void mem_write16(uint16_t addr, const void *buf, uint16_t len) { memcpy(guest + addr, buf, len); }

int printf_P(const char* fmt, ...) { (void)fmt; return 0; }

static uint8_t port_in(uint8_t port)
{
    address = port;
    control = WR;
    bus_in = 0xff;
    iorq_dispatch();
    return iorq_last_data;
}

static void port_out(uint8_t port, uint8_t data)
{
    address = port;
    control = RD;
    bus_in = data;
    iorq_dispatch();
}

volatile uint8_t SREG;

static uint32_t timer_read(uint8_t cmd)
{
    uint32_t value = 0;
    port_out(CTRL_BASE, cmd);
    for (unsigned i = 0; i < 4; i++) {
        assert(port_in(CTRL_BASE) == 4 - i);
        value |= (uint32_t)port_in(CTRL_BASE + 1) << (8 * i);
        millis++;
    }
    assert(port_in(CTRL_BASE) == 0);
    return value;
}

static void test_timer_ports(void)
{
    millis = 0xffff;
    assert(timer_read(CTRL_CMD_UPTIME_MS) == 0xffff);
    millis = 0xffffffff;
    assert(timer_read(CTRL_CMD_UPTIME_MS) == 0xffffffff);
    millis = 3;
    assert(timer_read(CTRL_CMD_UPTIME_MS) == 3);
    /* Reserved timer slot 16h must report 0 bytes. */
    port_out(CTRL_BASE, 0x16);
    assert(port_in(CTRL_BASE) == 0 && !DMA_PENDING_GET());
}

static void test_speed_ports(void)
{
    mock_divider = 2;
    port_out(CTRL_BASE, CTRL_CMD_GET_SPEED);
    assert(port_in(CTRL_BASE) == 2 && !DMA_PENDING_GET());
    uint8_t lo = port_in(CTRL_BASE + 1);
    uint8_t hi = port_in(CTRL_BASE + 1);
    assert((lo | ((uint16_t)hi << 8)) == 10000);
    timing_run_start();
    port_out(CTRL_BASE, CTRL_CMD_SET_SPEED);
    assert(port_in(CTRL_BASE) == 2 && !DMA_PENDING_GET());
    port_out(CTRL_BASE + 1, 0xa0);
    port_out(CTRL_BASE + 1, 0x0f); /* 4000 kHz */
    assert(mock_divider == 5 && !DMA_PENDING_GET());
    timing_run_stop();
    timing_end();
    assert(mock_divider == 2);
}

static void test_decoder(void)
{
    port_out(CTRL_BASE, CTRL_CMD_SYSINFO);
    assert(port_in(CTRL_BASE) == CONTROL_SYSINFO_SIZE && CONTROL_SYSINFO_SIZE == 16);
    assert(port_in(CTRL_BASE + 1) == 'Z');
    assert(port_in(CTRL_BASE + 1) == '8');
    assert(port_in(CTRL_BASE + 1) == CONTROL_REVISION && CONTROL_REVISION == 2);
    uint8_t features = port_in(CTRL_BASE + 1);
    assert((features & CTRL_FEAT_BLOCK_DISK) == (FEAT_BLOCK_DISK ? CTRL_FEAT_BLOCK_DISK : 0));
#if FEAT_SIMH_PSEUDO
    assert((features & CTRL_FEAT_SIMH_PSEUDO) == (iorq_port_enabled(SIMH_PORT) ? CTRL_FEAT_SIMH_PSEUDO : 0));
#else
    assert(!(features & CTRL_FEAT_SIMH_PSEUDO));
#endif
    assert((features & CTRL_FEAT_RTC) == (FEAT_RTC ? CTRL_FEAT_RTC : 0));
    assert(port_in(CTRL_BASE) == 12);
    for (unsigned i = 4; i < 9; i++)
        port_in(CTRL_BASE + 1);
    for (uint8_t i = 1; i <= 7; i++)
        assert(port_in(CTRL_BASE + 1) == iox_reserved_pins(i));
    assert(port_in(CTRL_BASE) == 0);
    assert(port_in(CTRL_BASE + 1) == 255);

    for (unsigned cmd = 0; cmd <= 255; cmd++) {
        control_sel_write(cmd);
        unsigned left = control_sel_read();
        bool valid = (cmd >= 0x01 && cmd <= 0x05) ||
            (cmd >= 0x10 && cmd <= 0x15) || cmd == 0x17 ||
            ((cmd & 0xf0) == 0x20 && cmd != 0x27 && cmd != 0x2f) ||
            (cmd >= 0x30 && cmd <= 0x57) ||
            (cmd >= 0x88 && cmd <= 0xbf);
        assert((left != 0) == valid);
        if (DMA_PENDING_GET()) {
            /* Simulate a lost bus grant. No completed request can leak. */
            dma_function = NULL;
            DMA_PENDING_CLEAR();
            assert(control_dat_read() == 255);
        }
        control_sel_write(0);
        assert(control_sel_read() == 0 && control_dat_read() == 255);
    }
    unsigned before = calls;
    port_out(CTRL_BASE, 0x50);
    assert(port_in(CTRL_BASE) == 6);
    port_out(CTRL_BASE + 1, 37);
    assert(port_in(CTRL_BASE) == 5);
    assert(port_in(CTRL_BASE + 1) == 255 && port_in(CTRL_BASE) == 5);
    port_out(CTRL_BASE + 1, 0x50);
    port_out(CTRL_BASE + 1, 0x51);
    assert(calls == before + 1 && port_in(CTRL_BASE) == 3);
    assert(port_in(CTRL_BASE + 1) == 0x50 && port_in(CTRL_BASE) == 2);
    unsigned resets = reset_requests;
    control_sel_write(0x50);
    control_dat_write(37);
    control_dat_write(2);
    assert(reset_requests == resets && !DMA_PENDING_GET());
    control_dat_write(0);
    assert(reset_requests == resets + 1 && DMA_PENDING_GET());
    dma_function = NULL; /* Grant lost after a complete request. */
    DMA_PENDING_CLEAR();
    assert(control_dat_read() == 0xff && control_dat_read() == 1 && control_dat_read() == 0);
    control_sel_write(0x50);
    control_dat_write(13);
    control_dat_write(0);
    control_dat_write(0);
    assert(reset_requests == resets + 2 && DMA_PENDING_GET());
    dma_function = NULL;
    DMA_PENDING_CLEAR();
    assert(control_dat_read() == 0xff && control_dat_read() == 1 && control_dat_read() == 0);
}

static void test_setters(void)
{
    const uint8_t commands[] = {0x32, 0x33, 0x51, 0x52};
    for (unsigned i = 0; i < sizeof commands; i++) {
        unsigned before = setters, dispatched = calls;
        port_out(CTRL_BASE, commands[i]);
        port_out(CTRL_BASE + 1, 0x60);
        assert(setters == before && control_sel_read() == 1);
        port_out(CTRL_BASE, 0);
        assert(setters == before && !DMA_PENDING_GET());
        port_out(CTRL_BASE, commands[i]);
        port_out(CTRL_BASE + 1, 0x50);
        port_out(CTRL_BASE + 1, 0x52);
        assert(setters == before + 1 && selected_cmd == commands[i] && selected == 0x5250);
        assert(!control_sel_read() && control_dat_read() == 0xff);
        assert(calls == dispatched && !DMA_PENDING_GET());
    }
    unsigned before = setters;
    port_out(CTRL_BASE, CTRL_CMD_BDOS_FLAGS);
    port_out(CTRL_BASE + 1, 0x05);
    assert(setters == before && control_sel_read() == 1);
    port_out(CTRL_BASE + 1, 0x03);
    assert(setters == before + 1 && selected_cmd == CTRL_CMD_BDOS_FLAGS &&
           flag_rodsk == 0x05 && flag_ermode == 0x03 && !DMA_PENDING_GET());
    port_out(CTRL_BASE, 0x1b);
    for (unsigned i = 0; i < 4; i++)
        port_out(CTRL_BASE + 1, i);
    assert(!control_sel_read() && control_dat_read() == 0xff && !DMA_PENDING_GET());
}

static void test_rtc_ports(void)
{
    uint8_t sample[6] = { 0x24, 0x02, 0x29, 0x12, 0x34, 0x56 };
    uint8_t reply_buf[7];

    port_out(CTRL_BASE, CTRL_CMD_GET_RTC);
    assert(port_in(CTRL_BASE) == 7 && !DMA_PENDING_GET());
    for (unsigned i = 0; i < 7; i++)
        reply_buf[i] = port_in(CTRL_BASE + 1);
    assert(port_in(CTRL_BASE) == 0 && reply_buf[0] == 0xf7);
    for (unsigned i = 1; i < 7; i++)
        assert(reply_buf[i] == 0);

    port_out(CTRL_BASE, CTRL_CMD_SET_RTC);
    for (unsigned i = 0; i < 6; i++) {
        assert(port_in(CTRL_BASE) == 7 - i);
        assert(port_in(CTRL_BASE + 1) == 0xff && port_in(CTRL_BASE) == 7 - i);
        port_out(CTRL_BASE + 1, sample[i]);
    }
    assert(!DMA_PENDING_GET() && port_in(CTRL_BASE) == 1);
#if FEAT_RTC
    assert(port_in(CTRL_BASE + 1) == 0 && clock_writes == 1);
    assert(mock_clock.weekday == 5 && mock_clock.year == 0x24 && mock_clock.day == 0x29);

    port_out(CTRL_BASE, CTRL_CMD_GET_RTC);
    assert(port_in(CTRL_BASE) == 7 && port_in(CTRL_BASE + 1) == 0);
    for (unsigned i = 0; i < 6; i++)
        assert(port_in(CTRL_BASE + 1) == sample[i]);

    const uint8_t invalid[][6] = {
        { 0x78, 0x01, 0x01, 0x00, 0x00, 0x00 },
        { 0x23, 0x02, 0x29, 0x12, 0x34, 0x56 },
        { 0x24, 0x02, 0x29, 0x12, 0x34, 0x1a },
    };
    for (unsigned c = 0; c < 3; c++) {
        port_out(CTRL_BASE, CTRL_CMD_SET_RTC);
        for (unsigned i = 0; i < 6; i++)
            port_out(CTRL_BASE + 1, invalid[c][i]);
        assert(port_in(CTRL_BASE + 1) == 0xf7 && clock_writes == 1);
    }

    port_out(CTRL_BASE, CTRL_CMD_SET_RTC);
    port_out(CTRL_BASE + 1, 0x25);
    port_out(CTRL_BASE, 0);
    assert(!DMA_PENDING_GET() && clock_writes == 1 && mock_clock.year == 0x24);

    mock_clock.year = 0x78;
    port_out(CTRL_BASE, CTRL_CMD_GET_RTC);
    assert(port_in(CTRL_BASE) == 7 && port_in(CTRL_BASE + 1) == 0xf7);
    for (unsigned i = 0; i < 6; i++)
        assert(port_in(CTRL_BASE + 1) == 0);
#else
    assert(port_in(CTRL_BASE + 1) == 0xf7);
#endif
}

static uint32_t read_u32_and_byte(uint8_t cmd, uint8_t *extra)
{
    uint32_t value = 0;
    port_out(CTRL_BASE, cmd);
    assert(port_in(CTRL_BASE) == 5 && !DMA_PENDING_GET());
    for (unsigned i = 0; i < 4; i++)
        value |= (uint32_t)port_in(CTRL_BASE + 1) << (8 * i);
    *extra = port_in(CTRL_BASE + 1);
    assert(port_in(CTRL_BASE) == 0);
    return value;
}

static void write_u32(uint8_t cmd, uint32_t value)
{
    port_out(CTRL_BASE, cmd);
    for (unsigned i = 0; i < 4; i++) {
        assert(port_in(CTRL_BASE) == 4 - i);
        port_out(CTRL_BASE + 1, (uint8_t)(value >> (8 * i)));
    }
    assert(port_in(CTRL_BASE) == 0 && !DMA_PENDING_GET());
}

static void test_hbios_timer_ports(void)
{
    uint8_t extra = 0;
    control_reset();
    millis = 1000; /* 50 raw ticks = 1 sec, 0 sub-ticks */
    assert(read_u32_and_byte(CTRL_CMD_GET_TICKS, &extra) == 50 && extra == 50);
    assert(read_u32_and_byte(CTRL_CMD_GET_SECS, &extra) == 1 && extra == 0);

    millis = 1340; /* 67 raw ticks = 1 sec, 17 sub-ticks */
    assert(read_u32_and_byte(CTRL_CMD_GET_TICKS, &extra) == 67 && extra == 50);
    assert(read_u32_and_byte(CTRL_CMD_GET_SECS, &extra) == 1 && extra == 17);

    /* Setting ticks must not disturb seconds. */
    write_u32(CTRL_CMD_SET_TICKS, 5000);
    assert(read_u32_and_byte(CTRL_CMD_GET_TICKS, &extra) == 5000 && extra == 50);
    assert(read_u32_and_byte(CTRL_CMD_GET_SECS, &extra) == 1 && extra == 17);

    /* Setting seconds must not disturb ticks. */
    write_u32(CTRL_CMD_SET_SECS, 100);
    assert(read_u32_and_byte(CTRL_CMD_GET_TICKS, &extra) == 5000 && extra == 50);
    assert(read_u32_and_byte(CTRL_CMD_GET_SECS, &extra) == 100 && extra == 17);

    /* Advancing 1000 ms moves both counters. */
    millis = 2340;
    assert(read_u32_and_byte(CTRL_CMD_GET_TICKS, &extra) == 5050 && extra == 50);
    assert(read_u32_and_byte(CTRL_CMD_GET_SECS, &extra) == 101 && extra == 17);

    /* Cancelled partial write must leave offsets intact. */
    port_out(CTRL_BASE, CTRL_CMD_SET_SECS);
    port_out(CTRL_BASE + 1, 0);
    port_out(CTRL_BASE, 0);
    assert(read_u32_and_byte(CTRL_CMD_GET_SECS, &extra) == 101 && extra == 17);

    /* control_reset clears both offsets. */
    control_reset();
    assert(read_u32_and_byte(CTRL_CMD_GET_TICKS, &extra) == 117 && extra == 50);
    assert(read_u32_and_byte(CTRL_CMD_GET_SECS, &extra) == 2 && extra == 17);
}

static void test_block_ports(void)
{
    port_out(CTRL_BASE, 0x2f);
    assert(port_in(CTRL_BASE) == 0);
    port_out(CTRL_BASE, 0x27);
    assert(port_in(CTRL_BASE) == 0);

    /* 02h DISK_INFO: synchronous 1-byte write, 5-byte reply. */
    uint8_t info[5];
    for (unsigned unit = 0; unit <= 7; unit++) {
        port_out(CTRL_BASE, CTRL_CMD_DISK_INFO);
        assert(port_in(CTRL_BASE) == 6 && !DMA_PENDING_GET());
        port_out(CTRL_BASE + 1, unit);
        assert(port_in(CTRL_BASE) == 5 && !DMA_PENDING_GET());
        for (unsigned i = 0; i < 5; i++)
            info[i] = port_in(CTRL_BASE + 1);
        assert(port_in(CTRL_BASE) == 0);
#if FEAT_BLOCK_DISK
        if (unit < 7)
            assert(info[0] == unit && info[1] == 0 && info[2] == 0 && info[3] == 0 && info[4] == 1);
        else
            assert(!info[0] && !info[1] && !info[2] && !info[3] && !info[4]);
#else
        assert(!info[0] && !info[1] && !info[2] && !info[3] && !info[4]);
#endif
    }

    const uint8_t ops[6] = { 0x34, 0x12, 0x01, 0x80, 0x00, 0x80 };
    port_out(CTRL_BASE, 0x23);
    port_out(CTRL_BASE + 1, 0xaa);
    port_out(CTRL_BASE, 0);
    assert(!DMA_PENDING_GET());

    for (unsigned pass = 0; pass < 2; pass++) {
        uint8_t cmd = pass ? 0x2e : 0x20;
        if (pass == 0) {
            control_sel_write(cmd);
            for (unsigned i = 0; i < 6; i++) {
                assert(control_sel_read() == 7 - i);
                assert(control_dat_read() == 0xff);
                control_dat_write(ops[i]);
            }
            assert(control_sel_read() == 1 && DMA_PENDING_GET());
            dma_function = NULL;
            DMA_PENDING_CLEAR();
            assert(port_in(CTRL_BASE + 1) == 0xff);
        } else {
            port_out(CTRL_BASE, cmd);
            for (unsigned i = 0; i < 6; i++) {
                assert(port_in(CTRL_BASE) == 7 - i);
                assert(port_in(CTRL_BASE + 1) == 0xff);
                port_out(CTRL_BASE + 1, ops[i]);
            }
            assert(port_in(CTRL_BASE) == 1 && !DMA_PENDING_GET());
#if FEAT_BLOCK_DISK
            assert(block_cmd == cmd && !memcmp(block_ops, ops, sizeof ops));
            assert(port_in(CTRL_BASE + 1) == 0);
#else
            assert(port_in(CTRL_BASE + 1) == 0xf7);
#endif
        }
    }
}

int main(void)
{
    bus_in = 0xff;
    test_iox_startup();
    iorq_init();
    test_iox();
    control_reset();
    test_timer_ports();
    test_speed_ports();
    test_hbios_timer_ports();
    test_decoder();
    test_setters();
    test_rtc_ports();
    test_block_ports();

    return 0;
}
