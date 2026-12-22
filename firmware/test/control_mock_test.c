#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#include "avr_uart.h"
#include "ffwrap.h"
#include "io.h"
#include "memory.h"
#include "msxkey.h"
#include "simh/acia.h"
#include "tms9918.h"
#include "emulation_config.h"
#include "control.h"
#include "dma.h"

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
uint8_t simh_floppy_status(void) { return 0; }
uint8_t simh_floppy_sector(void) { return 0; }
uint8_t simh_floppy_read(void) { return 0; }
void simh_floppy_select(uint8_t d) { (void)d; }
void simh_floppy_control(uint8_t d) { (void)d; }
void simh_floppy_write(uint8_t d) { (void)d; }
static uint32_t millis;
uint32_t timer_millis(void) { return millis; }
uint32_t uart_get_baud(uint8_t unit) { return unit ? 9600 : 115200; }
static unsigned calls, setters, reset_requests;
static uint16_t selected;
static uint8_t selected_cmd;
void fat_control_start(uint8_t cmd) { (void)cmd; }
void fat_control_set(uint8_t cmd, uint16_t value) { setters++; selected_cmd = cmd; selected = value; }
void fat_control_reset(void) {}
void fat_control_execute(uint8_t cmd, uint8_t *data) { calls++; data[0] = cmd; }
void bdos_control_start(uint8_t cmd) { (void)cmd; }
void bdos_control_set(uint8_t cmd, uint16_t value) { setters++; selected_cmd = cmd; selected = value; }
void bdos_control_reset(void) {}
void bdos_control_pending_reset(void) { reset_requests++; }
bool bdos_control_standalone(void) { return false; }
uint8_t bdos_control_operands(uint8_t func) { return func == 15 ? 1 : func == 37 ? 2 : (func == 255 || func == 13) ? 0 : 255; }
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
    assert(timer_read(0x13) == 0xffff);
    port_out(CTRL_BASE, 0x12);
    for (unsigned i = 0; i < 4; i++)
        port_out(CTRL_BASE + 1, i == 0 ? 100 : 0);
    assert(timer_read(0x11) == 100);
    port_out(CTRL_BASE, 0x12);
    port_out(CTRL_BASE + 1, 0);
    assert(timer_read(0x11) == 104);
    millis = 0xffffffff;
    assert(timer_read(0x13) == 0xffffffff);
    assert(timer_read(0x13) == 3);
    control_reset();
    assert(timer_read(0x11) == 7);
}

static void test_decoder(void)
{
    port_out(CTRL_BASE, 1);
    assert(port_in(CTRL_BASE) == 53);
    assert(port_in(CTRL_BASE + 1) == 'Z');
    assert(port_in(CTRL_BASE + 1) == '8');
    assert(port_in(CTRL_BASE + 1) == 1);
    assert(port_in(CTRL_BASE) == 50);
    for (unsigned i = 3; i < 18; i++)
        port_in(CTRL_BASE + 1);
    assert(port_in(CTRL_BASE) == 35);
    for (unsigned i = 0; i < 35; i++)
        port_in(CTRL_BASE + 1);
    assert(port_in(CTRL_BASE) == 0);
    assert(port_in(CTRL_BASE + 1) == 255);

    for (unsigned cmd = 0; cmd <= 255; cmd++) {
        control_sel_write(cmd);
        unsigned left = control_sel_read();
        bool valid = cmd == 1 || cmd == 0x11 || cmd == 0x12 || cmd == 0x13 ||
            (cmd >= 0x30 && cmd <= 0x52) ||
            (cmd >= 0x54 && cmd <= 0x57) || cmd == 0x60 ||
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
    assert(port_in(CTRL_BASE) == 1);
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
    port_out(CTRL_BASE, 0x1b);
    for (unsigned i = 0; i < 4; i++)
        port_out(CTRL_BASE + 1, i);
    assert(!control_sel_read() && control_dat_read() == 0xff && !DMA_PENDING_GET());
}

int main(void)
{
    bus_in = 0xff;
    test_iox_startup();
    iorq_init();
    test_iox();
    control_reset();
    test_timer_ports();
    test_decoder();
    test_setters();

    return 0;
}
