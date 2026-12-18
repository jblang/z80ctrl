#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "avr_uart.h"
#include "bdos.h"
#include "cpnet.h"
#include "floppy.h"
#include "io.h"
#include "msxkey.h"
#include "tms9918.h"
#include "z80.h"
#include "acia.h"
#include "control.h"
#include "dma.h"
#include "fat.h"

static uint8_t address, bus_in, bus_latch, control;
static bool driving;
static uint8_t occupied = 0x76;
static unsigned bus_outputs, busrq_lo_calls;
static unsigned status_reads, reg_writes, dma_probes, hdisk_cmds, cpmfs_closes, ctrl_resets;
static unsigned ctl_reads[4], ctl_writes[4], dat_reads[4], dat_writes[4];
#if FEAT_TIMER_IRQ
static unsigned irq_syncs;
static uint8_t timer_pending;
static unsigned irq_latch_writes, irq_asserts, irq_releases;
#endif
static uint8_t last_data, msx_row;
static const uint8_t* pending_samples;
static size_t samples_left;
static uint8_t asserted, fetch_byte;
volatile uint8_t watch_flag;


void mock_gpio_direction(uint8_t port, uint8_t mask, bool output)
{
    assert(port == C && mask == GPIO_ALL);
    driving = output;
    if (output)
        bus_outputs++;
}

void mock_gpio_write(uint8_t port, uint8_t value)
{
    if (port == A) {
        address = value;
    } else {
        assert(port == C);
        bus_latch = value;
    }
}

uint8_t mock_gpio_read(uint8_t port)
{
    switch (port) {
    case A:
        return address;
    case B:
        /* Supply one timer state per run-loop iteration. */
        assert(samples_left);
#if FEAT_TIMER_IRQ
        timer_pending = *pending_samples++;
#else
        (void)*pending_samples++;
#endif
        if (--samples_left == 0)
            watch_flag = 1;
        return WAIT;
    case C:
        /* Immediately after enabling output, PINC can still show the pull-ups. */
        return driving ? 0xff : (address == occupied ? 0x35 : bus_in);
    case D:
        return control;
    default:
        assert(0);
        return 0;
    }
}

void mock_gpio_control(uint8_t port, uint8_t mask, bool high)
{
    if (port == B) {
        assert(mask == BUSRQ);
        if (!high)
            busrq_lo_calls++;
    } else if (port == D && mask == CLK) {
        assert(pending_samples);
        if (high) {
            /* A single falling /RD edge for a debugger fetch. */
            assert(control & RD);
            control &= ~RD;
        }
    } else {
        assert(port == D && mask == RD);
        if (high)
            control |= mask;
        else
            control &= ~mask;
    }
}

void mock_gpio_toggle(uint8_t port, uint8_t mask) { assert(0); }
void iox0_set(uint8_t reg, uint8_t mask)
{
#if FEAT_TIMER_IRQ
    if (mask == INTERRUPT) {
        assert(reg == IOX_IODIR(CTRLX_PORT));
        assert(!timer_pending && irq_asserts == irq_releases + 1);
        irq_releases++;
    } else
#else
    (void)reg;
#endif
        assert(mask == IORQ);
}
void iox0_clear(uint8_t reg, uint8_t mask)
{
#if FEAT_TIMER_IRQ
    if (mask == INTERRUPT && reg == IOX_GPIO(CTRLX_PORT))
        irq_latch_writes++;
    else if (mask == INTERRUPT && reg == IOX_IODIR(CTRLX_PORT)) {
        assert(timer_pending && irq_asserts == irq_releases);
        irq_asserts++;
    } else
#else
    (void)reg;
#endif
        assert(mask == IORQ);
}
void iox0_write(uint8_t reg, uint8_t data)
{
    assert(reg == IOX_INTCON(CTRLX_PORT) || reg == IOX_DEFVAL(CTRLX_PORT) ||
           reg == IOX_GPINTEN(CTRLX_PORT));
}
uint8_t iox0_read(uint8_t reg) { assert(reg == IOX_INTCAP(CTRLX_PORT)); return ~asserted; }
bus_stat bus_status(void)
{
    return (bus_stat){ .flags = control, .xflags = (uint8_t)~(asserted | M1),
        .addr = 0x1000, .data = fetch_byte };
}
void bus_log(bus_stat status) { assert(status.addr == 0x1000); }
void disasm_mem(uint32_t start, uint32_t end) { assert(start == 0x1000 && end == start); }
void uart_flush(void) {}
void clk_run(void) {}
void clk_stop(void) {}
uint8_t bus_request(void) { assert(pending_samples); return 1; }
uint8_t bus_release(void) { assert(pending_samples); return 1; }
void acia_reset(void) {}
void fat_close_all(void) {}
void dma_on_z80_start(void)
{
#if FEAT_TIMER_IRQ
    timer_pending = 0;
#endif
}
void dma_mailbox_reset(void) {}
void dma_timer_reset(void)
{
#if FEAT_TIMER_IRQ
    timer_pending = 0;
#endif
}
uint8_t dma_timer_irq_pending(void)
{
#if FEAT_TIMER_IRQ
    return timer_pending;
#else
    return 0;
#endif
}
static char list_buf[2048];
static size_t list_len;

static void mock_reset_list(void)
{
    list_len = 0;
    list_buf[0] = '\0';
}

int printf_P(const char* format, ...)
{
    char fmt[128];
    size_t j = 0;
    for (size_t i = 0; format[i] != '\0' && j + 1 < sizeof fmt; i++) {
        if (format[i] == '%' && format[i + 1] == 'S') {
            fmt[j++] = '%';
            fmt[j++] = 's';
            i++;
        } else {
            fmt[j++] = format[i];
        }
    }
    fmt[j] = '\0';

    va_list args;
    va_start(args, format);
    int n = vsnprintf(list_buf + list_len, sizeof list_buf - list_len, fmt, args);
    va_end(args);
    if (n > 0 && list_len + (size_t)n < sizeof list_buf)
        list_len += (size_t)n;
    return 0;
}

uint8_t tms_detect(void) { return TMS_BASE; }

void tms_save_status(uint8_t data)
{
    status_reads++;
    last_data = data;
}

void tms_save_reg(uint8_t data)
{
    reg_writes++;
    last_data = data;
}

uint8_t msxkey_scanrow(void) { return 0xc7; }
void msxkey_setrow(uint8_t row) { msx_row = row; }

/* Other devices are linked into the production tables. */
void acia_init(void)
{
    iorq_assign(ACIA_PORT(0), ACIA0_CTL);
    iorq_assign(ACIA_PORT(1), ACIA1_CTL);
}
bool acia_attached(uint8_t unit) { return unit < 2; }
void ctrl_reset(void) { ctrl_resets++; }
uint8_t ctrl_sel_read(void) { return 0x90; }
uint8_t ctrl_dat_read(void) { return 0x91; }
void ctrl_sel_write(uint8_t d) { last_data = d; }
void ctrl_dat_write(uint8_t d) { last_data = d; }
#define STUB_ACIA(n)                                                                 \
    uint8_t acia_ctl##n##_read(void) { ctl_reads[n]++; return (uint8_t)(0xa0 + n); } \
    void acia_ctl##n##_write(uint8_t data) { ctl_writes[n]++; last_data = data; } \
    uint8_t acia_dat##n##_read(void) { dat_reads[n]++; return (uint8_t)(0xb0 + n); } \
    void acia_dat##n##_write(uint8_t data) { dat_writes[n]++; last_data = data; }
STUB_ACIA(0)
STUB_ACIA(1)
STUB_ACIA(2)
STUB_ACIA(3)
uint8_t floppy_status(void) { assert(0); return 0; }
uint8_t floppy_sector(void) { assert(0); return 0; }
uint8_t floppy_read(void) { assert(0); return 0; }
void floppy_select(uint8_t data) { assert(0); }
void floppy_control(uint8_t data) { assert(0); }
void floppy_write(uint8_t data) { assert(0); }
FRESULT cpmfs_close_all(void) { cpmfs_closes++; return FR_OK; }
uint8_t dma_probe(void) { dma_probes++; return DMA_MAGIC; }
void dma_command(uint8_t data) { hdisk_cmds++; last_data = data; }

#if FEAT_TIMER_IRQ
static void mock_irq_sync(void)
{
    /* Must run while Z80 is still held in /WAIT, before BUSRQ_LO releases it. */
    assert(busrq_lo_calls == 0);
    irq_syncs++;
}
#endif

static uint8_t request(uint8_t port, uint8_t signals, uint8_t data)
{
    address = port;
    control = signals;
    bus_in = data;
    bus_outputs = 0;
    busrq_lo_calls = 0;
    uint8_t result = iorq_dispatch();
    assert(!driving);
    if (bus_outputs)
        assert(result == bus_latch);
    return result;
}

static void check_serial_ports(void)
{
    for (uint8_t i = 0; i < ACIA_COUNT; i++) {
        assert(request(i, WR, 0xff) == 0xff && !bus_outputs);
        uint8_t port = ACIA_PORT(i);
        if (i >= 2) {
            assert(!iorq_at(port) && !iorq_at(port + 1));
            assert(iorq_assign(port, ACIA_DEVICE(i)));
        }
        assert(request(port, WR, 0xff) == 0xa0 + i && ctl_reads[i] == 1 && bus_outputs);
        request(port, RD, 0x11);
        assert(ctl_writes[i] == 1 && last_data == 0x11 && !bus_outputs);
        assert(request(port + 1, WR, 0xff) == 0xb0 + i && dat_reads[i] == 1 && bus_outputs);
        request(port + 1, RD, 0x22);
        assert(dat_writes[i] == 1 && last_data == 0x22 && !bus_outputs);
    }
    assert(request(4, WR, 0xff) == 0xff && !bus_outputs);
    assert(request(5, WR, 0xff) == 0x90);
    request(5, RD, 0x55);
    assert(last_data == 0x55);
    assert(request(6, WR, 0xff) == 0x91);
    request(6, RD, 0x66);
    assert(last_data == 0x66);
    if (!FEAT_SIMH_FLOPPY)
        for (uint8_t i = 8; i <= 10; i++)
            assert(request(i, WR, 0xff) == 0xff && !bus_outputs);
}

static void check_other_ports(void)
{
    if (FEAT_TMS9918) {
        assert(request(TMS_BASE + 1, WR, 0x4d) == 0x4d);
        assert(status_reads == 1 && reg_writes == 0 && last_data == 0x4d && bus_outputs == 0);
        request(TMS_BASE + 1, RD, 0x5e);
        assert(status_reads == 1 && reg_writes == 1 && last_data == 0x5e && bus_outputs == 0);
    }

    assert(request(0x75, WR, 0xff) == 0xff && bus_outputs == 0);
    assert(!iorq_assign(0x76, DEV_UNASSIGNED));
    assert(request(0x76, WR, 0x35) == 0x35 && bus_outputs == 0);
    assert(status_reads == FEAT_TMS9918);

    assert(request(MSX_KEY_BASE, WR, 0xff) == 0xc7 && bus_outputs == 1);
    request(MSX_KEY_BASE + 1, RD, 0x04);
    assert(msx_row == 0x04 && bus_outputs == 0);

    assert(request(0x07, WR, 0xff) == DMA_MAGIC && bus_outputs == 1);
    assert(dma_probes == 1);
    request(0x07, RD, 0x42);
    assert(hdisk_cmds == 1 && last_data == 0x42 && bus_outputs == 0);

    assert(request(0x0C, WR, 0xff) == 0xff && bus_outputs == 0);
    assert(request(0x0F, WR, 0xff) == 0xff && bus_outputs == 0);

#if FEAT_TIMER_IRQ
    irq_sync_function = mock_irq_sync;
    assert(request(0x07, WR, 0xff) == DMA_MAGIC && bus_outputs == 1);
    assert(dma_probes == 2 && irq_syncs == 1 && busrq_lo_calls == 1);
    request(0x07, RD, 0x42);
    assert(hdisk_cmds == 2 && last_data == 0x42 && irq_syncs == 2 && busrq_lo_calls == 1);
    irq_sync_function = NULL;
#endif
}

static void check_device_lookup_and_listing(void)
{
    assert((iorq_deviceid("floppy") != DEV_INVALID) == FEAT_SIMH_FLOPPY);
    assert(iorq_deviceid("none") == DEV_UNASSIGNED);
    assert(iorq_deviceid("ACIA0") == ACIA0_CTL);
    assert(iorq_deviceid("acia3dat") == DEV_INVALID);
    assert(iorq_deviceid("msxkey") == EMU_MSXKEY_COL);
    assert(iorq_deviceid("z80ctrl") == CTRL_SEL);
    assert(iorq_deviceid("iox") == DEV_INVALID);
    assert(iorq_deviceid("ctrl") == DEV_INVALID);
    assert(iorq_deviceid("disk") == DEV_INVALID);
    assert(iorq_deviceid("extern") == DEV_INVALID);
    assert(iorq_deviceid("") == DEV_INVALID);
    assert(!iorq_assign(0x20, ACIA3_DAT));
    assert(!iorq_assign(0xff, ACIA3_CTL));
    assert(!iorq_assign(0x75, ACIA3_CTL));  // External device at 76h
    assert(!iorq_assign(0x77, CTRL_SEL));    // Write-only bank register
    assert(!iorq_assign(0x11, DEV_UNASSIGNED)); // Active ACIA
    assert(!iorq_assign(0x0e, CTRL_SEL));   // Only the third port is occupied
    assert(!iorq_assign(0xfe, CTRL_SEL));
    assert(!iorq_assign(0x20, CTRL_DMA));
    assert(iorq_at(5) == CTRL_SEL && iorq_at(6) == CTRL_DAT && iorq_at(7) == CTRL_DMA);
    assert(iorq_assign(0x20, CTRL_SEL));
    assert(!iorq_at(5) && !iorq_at(6) && !iorq_at(7));
    assert(request(0x20, WR, 0xff) == 0x90 && request(0x21, WR, 0xff) == 0x91);
    assert(request(0x22, WR, 0xff) == DMA_MAGIC);
    assert(iorq_assign(0x22, DEV_UNASSIGNED));
    assert(!iorq_at(0x20) && !iorq_at(0x21) && !iorq_at(0x22));
    assert(iorq_assign(5, CTRL_SEL));
    assert(iorq_assign(0x60, ACIA3_CTL));
    assert(!iorq_at(0x16) && !iorq_at(0x17));
    assert(iorq_at(0x60) == ACIA3_CTL && iorq_at(0x61) == ACIA3_DAT);
    assert(iorq_assign(0x61, DEV_UNASSIGNED));
    assert(!iorq_at(0x60) && !iorq_at(0x61));
    assert(iorq_assign(0x60, ACIA3_CTL));
    assert(iorq_assign(0x61, ACIA3_CTL));
    assert(!iorq_at(0x60) && iorq_at(0x62) == ACIA3_DAT);
#if FEAT_SIMH_FLOPPY
    assert(!iorq_assign(0xfe, EMU_88DSK_STATUS));
    assert(!iorq_assign(0x0e, EMU_88DSK_STATUS));
    assert(iorq_at(0x0a) == EMU_88DSK_DATA && !iorq_at(0x0e));
    assert(iorq_assign(0x40, EMU_88DSK_STATUS));
    assert(iorq_at(0x42) == EMU_88DSK_DATA && !iorq_at(0x09));
#endif
    mock_reset_list();
    iorq_list();
    assert(strstr(list_buf, "05-07 z80ctrl"));
#if FEAT_SIMH_FLOPPY
    assert(strstr(list_buf, "40-42 floppy"));
#endif
    assert(strstr(list_buf, "10-11 acia0"));
    assert(strstr(list_buf, "12-13 acia1"));
    assert(strstr(list_buf, "61-62 acia3"));
    assert(strstr(list_buf, "   FF sn76489"));

    // An external response on just one port suppresses the whole default.
    bus_in = 0xff;
    occupied = 0x11;
    iorq_init();
    assert(!iorq_at(0x10) && iorq_at(0x11) == EXT_UNKNOWN);
    occupied = 0x0a;
    iorq_init();
    assert(!iorq_at(8) && !iorq_at(9) && iorq_at(10) == EXT_UNKNOWN);
    for (occupied = 5; occupied <= 7; occupied++) {
        iorq_init();
        for (uint8_t port = 5; port <= 7; port++)
            assert(iorq_at(port) == (port == occupied ? EXT_UNKNOWN : DEV_UNASSIGNED));
    }
}

#if FEAT_TIMER_IRQ
static void check_timer_irq(void)
{
    static const uint8_t polling[] = { 0, 0, 0 };
    static const uint8_t with_interrupts[] = { 1, 1, 0, 1 };
    set_haltmask(0);
    pending_samples = polling;
    samples_left = sizeof polling;
    z80_run();
    assert(irq_latch_writes == 0 && irq_asserts == 0 && irq_releases == 0);

    pending_samples = with_interrupts;
    samples_left = sizeof with_interrupts;
    z80_run();
    /* ACK releases the first interrupt. Session teardown releases the second. */
    assert(irq_asserts == 2 && irq_releases == 2 && !timer_pending);
    assert(irq_sync_function == NULL);
    assert(cpmfs_closes == 2 * FEAT_CPM_FAT && ctrl_resets == 2);
    pending_samples = NULL;
}
#endif

static void check_stops(void)
{
    /* The first two port B samples read /WAIT and /IOXINT. A third
     * requests a key stop if the signal didn't stop the run. */
    static const uint8_t samples[] = { 0, 0, 0 };
    static const uint8_t bits[] = { HALT, RESET, INTERRUPT, NMI };
    static const char* names[] = { "halt", "reset", "int", "nmi" };
    for (unsigned i = 0; i < sizeof bits; i++) {
        asserted = bits[i];
        set_haltmask(asserted);
        for (unsigned j = 0; j < sizeof bits; j++) {
            char expected[64] = "";
            watch_mask = bits[j];
            if (i == j)
                snprintf(expected, sizeof expected, "breaking due to %s signal\n", names[i]);
            mock_reset_list();
            pending_samples = samples;
            samples_left = sizeof samples;
            z80_run();
            assert(!watch_flag && !strcmp(list_buf, expected));
            mock_reset_list();
            control = RD | WR;
            z80_debug(1);
            assert(!strcmp(list_buf, expected));
        }
        /* A watch alone cannot stop the guest or report the fallback key. */
        watch_mask = asserted;
        set_haltmask(0);
        mock_reset_list();
        pending_samples = samples;
        samples_left = sizeof samples;
        z80_run();
        assert(watch_flag && !list_len);
    }

#if FEAT_TIMER_IRQ
    /* The locally driven timer interrupt has no captured input bit. */
    static const uint8_t timer[] = { 1, 1, 1 };
    asserted = 0;
    set_haltmask(INTERRUPT);
    watch_mask = INTERRUPT;
    pending_samples = timer;
    samples_left = sizeof timer;
    z80_run();
    assert(!watch_flag && !strcmp(list_buf, "breaking due to int signal\n"));
    assert(irq_asserts == irq_releases && !timer_pending);
#endif

    /* An address breakpoint stops regardless of the trace range. */
    const uint8_t events[] = { MEMRD, OPFETCH };
    for (unsigned i = 0; i < sizeof events; i++) {
        uint8_t event = events[i];
        breaks[event] = (range)RANGE_ALL;
        for (unsigned match = 0; match <= 1; match++) {
            watches[event] = (range){ 0, match ? 0x1000 : 0x0fff };
            mock_reset_list();
            control = RD | WR;
            z80_debug(1);
            assert((strstr(list_buf, "break at 1000") != NULL) == match);
        }
        watches[event] = breaks[event] = (range)RANGE_DISABLED;
    }
}

/* Stop after each M1 so prefix state must survive a return to the monitor.
 * A watched opfetch reports only the first M1 of each instruction. */
static void check_fetch(uint8_t byte, bool first)
{
    fetch_byte = byte;
    control = RD | WR;
    mock_reset_list();
    z80_debug(1);
    assert((strstr(list_buf, "opfetch break") != NULL) == first);
}

static void check_prefixes(void)
{
    watches[OPFETCH] = breaks[OPFETCH] = breaks[MEMRD] = (range)RANGE_ALL;
    check_fetch(0xdd, true);
    check_fetch(0xfd, false);
    check_fetch(0xcb, false);
    /* The next two bytes are non-M1 reads. */
    check_fetch(0x00, true);
    check_fetch(0xcb, true);
    check_fetch(0xdd, false);
    check_fetch(0xfd, true);
    check_fetch(0xed, false);
    check_fetch(0xcb, false);
    check_fetch(0xc9, true);
}

int main(void)
{
    bus_in = 0xff;
    iorq_init();
    check_serial_ports();
    check_other_ports();
    check_device_lookup_and_listing();
#if FEAT_TIMER_IRQ
    check_timer_irq();
#endif
    check_stops();
    check_prefixes();
    return 0;
}
