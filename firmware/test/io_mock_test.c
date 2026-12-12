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
#include "channel.h"
#include "dma.h"
#include "fat.h"

static uint8_t address, bus_in, bus_latch, control;
static bool driving;
static unsigned bus_outputs, busrq_lo_calls;
static unsigned status_reads, reg_writes, dma_probes, hdisk_cmds, cpmfs_closes, chan_resets;
static unsigned ctl_reads[4], ctl_writes[4], dat_reads[4], dat_writes[4];
static unsigned irq_syncs;
static uint8_t last_data, msx_row;
static const uint8_t* pending_samples;
static size_t samples_left;
static uint8_t timer_pending;
static uint8_t asserted;
static unsigned irq_latch_writes, irq_asserts, irq_releases;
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
        timer_pending = *pending_samples++;
        if (--samples_left == 0)
            watch_flag = 1;
        return WAIT;
    case C:
        return driving ? bus_latch : bus_in;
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
    if (mask == INTERRUPT) {
        assert(reg == IOX_IODIR(CTRLX_PORT));
        assert(!timer_pending && irq_asserts == irq_releases + 1);
        irq_releases++;
    } else
        assert(mask == IORQ);
}
void iox0_clear(uint8_t reg, uint8_t mask)
{
    if (mask == INTERRUPT && reg == IOX_GPIO(CTRLX_PORT))
        irq_latch_writes++;
    else if (mask == INTERRUPT && reg == IOX_IODIR(CTRLX_PORT)) {
        assert(timer_pending && irq_asserts == irq_releases);
        irq_asserts++;
    } else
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
    return (bus_stat){ .flags = control, .xflags = (uint8_t)~(asserted | M1), .addr = 0x1000 };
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
void dma_on_z80_start(void) { timer_pending = 0; }
void dma_mailbox_reset(void) {}
void dma_timer_reset(void) { timer_pending = 0; }
uint8_t dma_timer_irq_pending(void) { return timer_pending; }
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
        } else if (format[i] == '%' && format[i + 1] == '-' &&
                   format[i + 2] == '8' && format[i + 3] == 'S') {
            memcpy(fmt + j, "%-8s", 4);
            j += 4;
            i += 3;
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
void channel_init(void) {}
void channel_iox_reset(void) {}
void channel_reset(void) { chan_resets++; }
#define STUB_CHAN(n)                                                                 \
    uint8_t channel_ctl##n##_read(void) { ctl_reads[n]++; return (uint8_t)(0xa0 + n); } \
    void channel_ctl##n##_write(uint8_t data) { ctl_writes[n]++; last_data = data; } \
    uint8_t channel_dat##n##_read(void) { dat_reads[n]++; return (uint8_t)(0xb0 + n); } \
    void channel_dat##n##_write(uint8_t data) { dat_writes[n]++; last_data = data; }
STUB_CHAN(0)
STUB_CHAN(1)
STUB_CHAN(2)
STUB_CHAN(3)
uint8_t floppy_status(void) { assert(0); return 0; }
uint8_t floppy_sector(void) { assert(0); return 0; }
uint8_t floppy_read(void) { assert(0); return 0; }
void floppy_select(uint8_t data) { assert(0); }
void floppy_control(uint8_t data) { assert(0); }
void floppy_write(uint8_t data) { assert(0); }
FRESULT cpmfs_close_all(void) { cpmfs_closes++; return FR_OK; }
uint8_t dma_probe(void) { dma_probes++; return DMA_MAGIC; }
void dma_command(uint8_t data) { hdisk_cmds++; last_data = data; }

static void mock_irq_sync(void)
{
    /* Must run while Z80 is still held in /WAIT, before BUSRQ_LO releases it. */
    assert(busrq_lo_calls == 0);
    irq_syncs++;
}

static uint8_t request(uint8_t port, uint8_t signals, uint8_t data)
{
    address = port;
    control = signals;
    bus_in = data;
    bus_outputs = 0;
    busrq_lo_calls = 0;
    uint8_t result = iorq_dispatch();
    assert(!driving);
    return result;
}

static void check_channel_ports_and_helpers(void)
{
    /* Quadrant 0 channels 0..2 at 0x00..0x05 */
    assert(request(0x00, WR, 0xff) == 0xa0 && ctl_reads[0] == 1 && bus_outputs == 1);
    request(0x00, RD, 0x11);
    assert(ctl_writes[0] == 1 && last_data == 0x11 && bus_outputs == 0);
    assert(request(0x01, WR, 0xff) == 0xb0 && dat_reads[0] == 1 && bus_outputs == 1);
    request(0x01, RD, 0x22);
    assert(dat_writes[0] == 1 && last_data == 0x22 && bus_outputs == 0);

    assert(request(0x02, WR, 0xff) == 0xa1 && ctl_reads[1] == 1 && bus_outputs == 1);
    request(0x02, RD, 0x33);
    assert(ctl_writes[1] == 1 && last_data == 0x33);
    assert(request(0x03, WR, 0xff) == 0xb1 && dat_reads[1] == 1);
    request(0x03, RD, 0x44);
    assert(dat_writes[1] == 1 && last_data == 0x44);

    assert(request(0x04, WR, 0xff) == 0xa2 && ctl_reads[2] == 1);
    request(0x04, RD, 0x55);
    assert(ctl_writes[2] == 1 && last_data == 0x55);
    assert(request(0x05, WR, 0xff) == 0xb2 && dat_reads[2] == 1);
    request(0x05, RD, 0x66);
    assert(dat_writes[2] == 1 && last_data == 0x66);

    /* Port 0x06 is unassigned. */
    assert(request(0x06, WR, 0xff) == 0xff && bus_outputs == 0);
    request(0x06, RD, 0x77);

#if FEAT_SIMH_FLOPPY
    /* Legacy Altair 88-2SIO aliases at 0x10..0x13 (0x10/0x12 read-only) */
    assert(request(0x10, WR, 0xff) == 0xa0 && ctl_reads[0] == 2 && bus_outputs == 1);
    request(0x10, RD, 0x03);
    assert(ctl_writes[0] == 1 && bus_outputs == 0);
    assert(request(0x11, WR, 0xff) == 0xb0 && dat_reads[0] == 2);
    request(0x11, RD, 0x88);
    assert(dat_writes[0] == 2 && last_data == 0x88);

    assert(request(0x12, WR, 0xff) == 0xa1 && ctl_reads[1] == 2 && bus_outputs == 1);
    request(0x12, RD, 0x03);
    assert(ctl_writes[1] == 1 && bus_outputs == 0);
    assert(request(0x13, WR, 0xff) == 0xb1 && dat_reads[1] == 2);
    request(0x13, RD, 0x99);
    assert(dat_writes[1] == 2 && last_data == 0x99);
#else
    const uint8_t ports[] = {0x08, 0x09, 0x0a, 0x10, 0x11, 0x12, 0x13};
    for (unsigned i = 0; i < sizeof ports; ++i) {
        assert(request(ports[i], WR, 0xff) == 0xff && bus_outputs == 0);
        assert(iorq_port_available(ports[i], Z80CTRL_CTL3));
    }
#endif

    /* Legacy ACIA ports 0x40..0x41 and 0x80..0x81 are unassigned by default. */
    assert(request(0x40, WR, 0xff) == 0xff && bus_outputs == 0);
    assert(request(0x41, WR, 0xff) == 0xff && bus_outputs == 0);
    assert(request(0x80, WR, 0xff) == 0xff && bus_outputs == 0);
    assert(request(0x81, WR, 0xff) == 0xff && bus_outputs == 0);
    request(0x80, RD, 0x03);
    assert(ctl_writes[0] == 1);

    /* Helper checks */
    assert(iorq_port_protected(0x07));
    assert(iorq_port_protected(TMS_BASE) == FEAT_TMS9918);
    assert(!iorq_port_protected(0x00));
    assert(!iorq_port_protected(0x08));
    assert(iorq_find_device(Z80CTRL_CTL0) == 0x00);
    assert(iorq_find_device(Z80CTRL_CTL2) == 0x04);
    assert(iorq_find_device(Z80CTRL_CTL3) == -1);
    assert(iorq_port_available(0x40, Z80CTRL_CTL3));
    assert(iorq_port_available(0x00, Z80CTRL_CTL0));
    assert(iorq_port_available(0x10, Z80CTRL_CTL0));
    assert(!iorq_port_available(0x00, Z80CTRL_CTL3));
    assert(!iorq_port_available(0x07, Z80CTRL_CTL3));
    assert(iorq_port_available(0x08, Z80CTRL_CTL3) == !FEAT_SIMH_FLOPPY);
    assert(iorq_port_available(TMS_BASE, Z80CTRL_CTL3) == !FEAT_TMS9918);

    iorq_unassign_device(Z80CTRL_CTL2);
    assert(iorq_find_device(Z80CTRL_CTL2) == -1);
    assert(request(0x04, WR, 0xff) == 0xff && bus_outputs == 0);
    iorq_restore_defaults();
    assert(iorq_find_device(Z80CTRL_CTL2) == 0x04);
    assert(request(0x04, WR, 0xff) == 0xa2 && bus_outputs == 1);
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
    iorq_assign(0x76, IORQ_RW, EXT_UNKNOWN);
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

    irq_sync_function = mock_irq_sync;
    assert(request(0x07, WR, 0xff) == DMA_MAGIC && bus_outputs == 1);
    assert(dma_probes == 2 && irq_syncs == 1 && busrq_lo_calls == 1);
    request(0x07, RD, 0x42);
    assert(hdisk_cmds == 2 && last_data == 0x42 && irq_syncs == 2 && busrq_lo_calls == 1);
    irq_sync_function = NULL;
}

static void check_device_lookup_and_listing(void)
{
    assert((iorq_deviceid("dskstat") != DEV_INVALID) == FEAT_SIMH_FLOPPY);
    assert(iorq_deviceid("none") == DEV_UNASSIGNED);
    assert(iorq_deviceid("Z8CCTL0") == Z80CTRL_CTL0);
    assert(iorq_deviceid("z8cdat3") == Z80CTRL_DAT3);
    assert(iorq_deviceid("uart0d") == DEV_INVALID);
    assert(iorq_deviceid("z8cdev") == DEV_INVALID);
    assert(iorq_deviceid("msxrow") == EMU_MSXKEY_ROW);
    assert((iorq_deviceid("tmsreg") != DEV_INVALID) == FEAT_TMS9918);
    assert(iorq_deviceid("sn76489") == EXT_SN76489);
    assert(iorq_deviceid("z80ctrl") == Z80CTRL_DMA);
    assert(iorq_deviceid("sctim") == DEV_INVALID);
    assert(iorq_deviceid("unknown_dev") == DEV_INVALID);

    iorq_assign(0x60, IORQ_READ, Z80CTRL_CTL3);
    iorq_assign(0x61, IORQ_WRITE, Z80CTRL_DAT3);
    iorq_assign(0xfe, IORQ_RW, EXT_SN76489);
    iorq_assign(0xff, IORQ_RW, EXT_SN76489);

    mock_reset_list();
    iorq_list();
    assert(strstr(list_buf, "   0C ") == NULL);
    assert(strstr(list_buf, "   0F ") == NULL);
    assert(strstr(list_buf, "   40 ") == NULL);
    assert(strstr(list_buf, "   80 ") == NULL);
    assert(strstr(list_buf, "   00 RW z8cctl0") != NULL);
    assert((strstr(list_buf, "   10 R  z8cctl0") != NULL) == FEAT_SIMH_FLOPPY);
    assert((strstr(list_buf, "   12 R  z8cctl1") != NULL) == FEAT_SIMH_FLOPPY);
    assert(strstr(list_buf, "   60 R  z8cctl3") != NULL);
    assert(strstr(list_buf, "   61  W z8cdat3") != NULL);
    assert(strstr(list_buf, "FE-FF RW sn76489") != NULL);
}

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
    assert(cpmfs_closes == 2 * FEAT_BDOS_FAT && chan_resets == 2);
    pending_samples = NULL;
}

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

int main(void)
{
    bus_in = 0xff;
    iorq_init();
    check_channel_ports_and_helpers();
    check_other_ports();
    check_device_lookup_and_listing();
    check_timer_irq();
    check_stops();
    return 0;
}
