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
#include "ctrl_ports.h"
#include "dma.h"

#ifdef USE_RTC
#include "rtc.h"
#endif

void test_iox_startup(void);
void test_iox(void);

/* Minimal mock GPIO/bus/peripheral environment for testing the z80ctrl ports end-to-end */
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
    tick_samples = 0;
    port_out(CTRL_PORT, 0x0b);
    assert(port_in(CTRL_PORT + 1) == 50);
    port_out(CTRL_PORT, 0x0f);
    assert(port_in(CTRL_PORT + 1) == 0 && tick_samples == 0);

    timer_ticks = 0x123456ff;
    port_out(CTRL_PORT, 0x0c);
    assert(port_in(CTRL_PORT + 1) == 0xff);
    timer_ticks++;
    assert(port_in(CTRL_PORT + 1) == 0 && port_in(CTRL_PORT) == 0x0c);
    // Writes to the timer selectors must not disturb the snapshot.
    timer_ticks = 0;
    for (uint8_t reg = 0x0b; reg <= 0x0f; reg++) {
        port_out(CTRL_PORT, reg);
        port_out(CTRL_PORT + 1, 0);
    }
    assert(port_in(CTRL_PORT + 1) == 0x12);
    port_out(CTRL_PORT, 0x0d);
    assert(port_in(CTRL_PORT + 1) == 0x57);
    port_out(CTRL_PORT, 0x0e);
    assert(port_in(CTRL_PORT + 1) == 0x34 && port_in(CTRL_PORT + 1) == 0x34);
    port_out(CTRL_PORT, 0x0c);
    assert(port_in(CTRL_PORT + 1) == 0 && tick_samples == 3);
    port_out(CTRL_PORT, 0x0f);
    assert(port_in(CTRL_PORT + 1) == 0);

    timer_ticks = UINT32_MAX;
    port_out(CTRL_PORT, 0x0c);
    assert(port_in(CTRL_PORT + 1) == 0xff);
    ctrl_ports_reset();
    port_out(CTRL_PORT, 0x0d);
    assert(port_in(CTRL_PORT + 1) == 0);
    ctrl_ports_reset();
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
    port_out(CTRL_PORT, selector);
    return port_in(CTRL_PORT + 1);
}

static void write_field(uint8_t selector, uint8_t data)
{
    port_out(CTRL_PORT, selector);
    port_out(CTRL_PORT + 1, data);
}

static void test_clock(void)
{
    const uint8_t fields[] = { 24, 2, 29, 23, 58, 59, 5 };
    clock_reads = clock_writes = 0;
    clock_value = (rtc_time_t){ 0x24, 2, 0x29, 0x23, 0x58, 0x59, 5 };
    assert(read_field(7) == 0 && read_field(5) == 59);
    clock_value.second = 0x12;
    assert(port_in(CTRL_PORT + 1) == 12 && port_in(CTRL_PORT) == 5);
    write_field(5, 59);
    assert(!clock_writes && clock_value.second == 0x12);
    clock_value.second = 0x59;
    write_field(7, 1);
    assert(port_in(CTRL_PORT + 1) == 1 && clock_reads == 3);
    timer_ticks = 0xabcdef12;
    assert(read_field(0x0c) == 0x12 && read_field(0x0f) == 0xab);
    clock_value = (rtc_time_t){ 0x24, 3, 1, 0, 0, 0, 6 };
    for (uint8_t i = 0; i < sizeof fields; i++)
        assert(read_field(i) == fields[i]);
    assert(clock_reads == 3);

    // Never apply invalid dates, non-BCD values or a partially edited calendar.
    write_field(0, 23);
    write_field(7, 2);
    assert(!clock_writes && port_in(CTRL_PORT + 1) == 1);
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
    assert(clock_writes == 1 && port_in(CTRL_PORT + 1) == 0);
    assert(clock_value.day == 0x29 && clock_value.second == 0x37);

    write_field(7, 1);
    write_field(5, 1);
    write_field(7, 0);
    assert(read_field(5) == 37 && clock_writes == 1);
    for (unsigned n = 0; n < 2; n++) {
        capacity = n ? 96 : 31;
        assert(read_field(8) == capacity);
        write_field(9, capacity - 1);
        assert(port_in(CTRL_PORT + 1) == capacity - 1);
        write_field(10, 0x9a);
        assert(port_in(CTRL_PORT + 1) == 0x9a && ram[capacity - 1] == 0x9a && !ram[1]);
        write_field(9, capacity);
        write_field(10, 1);
        assert(port_in(CTRL_PORT + 1) == 0xff);
        assert(ram[capacity - 1] == 0x9a && !ram[0]);
    }
    write_field(7, 1);
    write_field(9, 1);
    ctrl_ports_reset();
    assert(read_field(7) == 0 && read_field(9) == 0xff && clock_writes == 1);
    ctrl_ports_reset();
}
#endif

int main(void)
{
    bus_in = 0xff;
    test_iox_startup();
    iorq_init();
    test_iox();
    ctrl_ports_reset();
    test_timer_ports();

#ifdef USE_RTC
    test_clock();
#endif

    return 0;
}
