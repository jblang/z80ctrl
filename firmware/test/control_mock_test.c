#include <assert.h>
#include <stdarg.h>
#include <stdint.h>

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

volatile uint8_t SREG;

static void test_timer_ports(void)
{
    port_out(CTRL_BASE, 0x10);
    assert(port_in(CTRL_BASE + 1) == 50);
    port_out(CTRL_BASE, 0x14);
    assert(port_in(CTRL_BASE + 1) == 0);

    /* Capture FFh immediately before carry into the second byte. */
    for (unsigned i = 0; i < 510; i++)
        control_timer_tick_100hz();
    port_out(CTRL_BASE, 0x11);
    assert(port_in(CTRL_BASE + 1) == 0xff);
    control_timer_tick_100hz();
    control_timer_tick_100hz();
    port_out(CTRL_BASE, 0x12);
    assert(port_in(CTRL_BASE + 1) == 0); /* previous snapshot */
    port_out(CTRL_BASE, 0x11);
    assert(port_in(CTRL_BASE + 1) == 0);
    port_out(CTRL_BASE, 0x12);
    assert(port_in(CTRL_BASE + 1) == 1);
    port_out(CTRL_BASE + 1, 0xff);
    assert(port_in(CTRL_BASE + 1) == 1);
    control_reset();
    port_out(CTRL_BASE, 0x12);
    assert(port_in(CTRL_BASE + 1) == 0);
    control_reset();
}

int main(void)
{
    bus_in = 0xff;
    test_iox_startup();
    iorq_init();
    test_iox();
    control_reset();
    test_timer_ports();

    return 0;
}
