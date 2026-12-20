#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#include "avr_uart.h"
#include "ffwrap.h"
#include "io.h"
#include "memory.h"
#include "msxkey.h"
#include "acia.h"
#include "tms9918.h"
#include "emulation_config.h"
#include "control.h"
#include "dma.h"

#if FEAT_RTC
#include "rtc.h"
#endif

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
    port_out(CTRL_BASE, 0x10);
    assert(port_in(CTRL_BASE + 1) == 50);
    port_out(CTRL_BASE, 0x14);
    assert(port_in(CTRL_BASE + 1) == 0 && tick_samples == 0);

    timer_ticks = 0x123456ff;
    port_out(CTRL_BASE, 0x11);
    assert(port_in(CTRL_BASE + 1) == 0xff);
    timer_ticks++;
    assert(port_in(CTRL_BASE + 1) == 0 && port_in(CTRL_BASE) == 0x11);
    // Writes to the timer selectors must not disturb the snapshot.
    timer_ticks = 0;
    for (uint8_t reg = 0x10; reg <= 0x14; reg++) {
        port_out(CTRL_BASE, reg);
        port_out(CTRL_BASE + 1, 0);
    }
    assert(port_in(CTRL_BASE + 1) == 0x12);
    port_out(CTRL_BASE, 0x12);
    assert(port_in(CTRL_BASE + 1) == 0x57);
    port_out(CTRL_BASE, 0x13);
    assert(port_in(CTRL_BASE + 1) == 0x34 && port_in(CTRL_BASE + 1) == 0x34);
    port_out(CTRL_BASE, 0x11);
    assert(port_in(CTRL_BASE + 1) == 0 && tick_samples == 3);
    port_out(CTRL_BASE, 0x14);
    assert(port_in(CTRL_BASE + 1) == 0);

    timer_ticks = UINT32_MAX;
    port_out(CTRL_BASE, 0x11);
    assert(port_in(CTRL_BASE + 1) == 0xff);
    ctrl_reset();
    port_out(CTRL_BASE, 0x12);
    assert(port_in(CTRL_BASE + 1) == 0);
    ctrl_reset();
}

#if FEAT_RTC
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
    port_out(CTRL_BASE, selector);
    return port_in(CTRL_BASE + 1);
}

static void write_field(uint8_t selector, uint8_t data)
{
    port_out(CTRL_BASE, selector);
    port_out(CTRL_BASE + 1, data);
}

static void test_seconds_latch(void)
{
    clock_reads = clock_writes = 0;
    clock_value = (rtc_time_t){ 0x24, 0x12, 0x31, 0x23, 0x59, 0x59, 3 };
    // Until seconds are read, standalone fields still sample the clock.
    assert(read_field(2) == 23 && read_field(5) == 24 && clock_reads == 2);
    assert(read_field(0) == 59);
    clock_value = (rtc_time_t){ 0x25, 1, 1, 0, 0, 0, 4 };
    const uint8_t prior[] = { 59, 23, 31, 12, 24, 3 };
    for (uint8_t i = 0; i < sizeof prior; i++)
        assert(read_field(i + 1) == prior[i]);
    // The retired control register and unrelated ports leave the latch intact.
    assert(read_field(7) == 0xff);
    write_field(7, 1);
    write_field(7, 2);
    assert(read_field(0x10) == 50 && read_field(1) == 59);
    assert(!clock_writes && clock_reads == 3);

    assert(read_field(0) == 0 && read_field(5) == 25 && read_field(6) == 4);
    assert(clock_reads == 4);
    clock_value.month = 0;
    assert(read_field(0) == 0xff);
    clock_value.month = 1;
    assert(read_field(4) == 0xff && clock_reads == 5);
    // Repeated data reads with seconds selected also refresh the latch.
    assert(read_field(0) == 0);
    clock_value.second = 0x12;
    assert(port_in(CTRL_BASE + 1) == 12 && port_in(CTRL_BASE) == 0);
    assert(read_field(4) == 1 && clock_reads == 7);
    clock_value.minute = 0x14;
    ctrl_reset();
    assert(read_field(1) == 14);
}

static void test_seconds_write(void)
{
    clock_reads = clock_writes = 0;
    clock_value = (rtc_time_t){ 0x23, 1, 0x31, 0, 0, 0, 3 };
    // Set February before replacing January 31. Validate the date only at commit.
    write_field(6, 5);
    write_field(5, 24);
    write_field(4, 2);
    write_field(3, 29);
    write_field(2, 23);
    write_field(1, 58);
    write_field(7, 2);
    assert(clock_reads == 1 && !clock_writes);
    write_field(0, 37);
    const rtc_time_t leap_day = { 0x24, 2, 0x29, 0x23, 0x58, 0x37, 5 };
    assert(clock_writes == 1 && !memcmp(&clock_value, &leap_day, sizeof leap_day));

    // Bad field values leave valid staged data intact. Bad seconds cannot commit.
    write_field(1, 42);
    write_field(1, 60);
    write_field(2, 24);
    write_field(3, 0);
    write_field(3, 32);
    write_field(4, 0);
    write_field(4, 13);
    write_field(5, 100);
    write_field(5, 160);
    write_field(6, 0);
    write_field(6, 8);
    write_field(0, 60);
    // FFh skips a field, including seconds. Only valid seconds end the sequence.
    for (int reg = 6; reg >= 0; reg--)
        write_field(reg, 0xff);
    assert(clock_writes == 1 && !memcmp(&clock_value, &leap_day, sizeof leap_day));
    write_field(0, 59);
    const rtc_time_t updated = { 0x24, 2, 0x29, 0x23, 0x42, 0x59, 5 };
    assert(clock_writes == 2 && !memcmp(&clock_value, &updated, sizeof updated));

    // Individually valid fields can still form an impossible date.
    write_field(5, 23);
    write_field(0, 1);
    write_field(3, 30);
    write_field(0, 2);
    assert(clock_writes == 2 && !memcmp(&clock_value, &updated, sizeof updated));

    // A new write sequence preserves fields from the hardware, even after a read.
    assert(read_field(0) == 59);
    clock_value.hour = 0x12;
    write_field(0, 0);
    assert(clock_writes == 3 && clock_value.hour == 0x12 && !clock_value.second);
    write_field(1, 17);
    assert(read_field(0) == 0 && read_field(1) == 42);
    write_field(0, 3);
    assert(clock_writes == 4 && clock_value.minute == 0x42);
    write_field(1, 18);
    ctrl_reset();
    write_field(0, 4);
    assert(clock_writes == 5 && clock_value.minute == 0x42);
}

static void test_nvram(void)
{
    clock_reads = clock_writes = 0;
    for (unsigned n = 0; n < 2; n++) {
        capacity = n ? 96 : 31;
        assert(read_field(8) == capacity);
        write_field(9, capacity - 1);
        assert(port_in(CTRL_BASE + 1) == capacity - 1);
        write_field(10, 0x9a);
        assert(port_in(CTRL_BASE + 1) == 0x9a && ram[capacity - 1] == 0x9a && !ram[1]);
        write_field(9, capacity);
        write_field(10, 1);
        assert(port_in(CTRL_BASE + 1) == 0xff);
        assert(ram[capacity - 1] == 0x9a && !ram[0]);
    }
    write_field(9, 1);
    ctrl_reset();
    assert(read_field(9) == 0xff && !clock_reads && !clock_writes);
    ctrl_reset();
}
#endif

int main(void)
{
    bus_in = 0xff;
    test_iox_startup();
    iorq_init();
    test_iox();
    ctrl_reset();
    test_timer_ports();

#if FEAT_RTC
    test_seconds_latch();
    test_seconds_write();
    test_nvram();
#endif

    return 0;
}
