#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "avr_uart.h"
#include "bdos/bdos.h"
#include "simh/floppy.h"
#include "io.h"
#include "memory.h"
#include "msxkey.h"
#if FEAT_SN76489
#include "sn76489.h"
#endif
#include "tms9918.h"
#include "z80.h"
#include "simh/acia.h"
#include "simh/simh.h"
#include "simh/hdsk.h"
#include "control.h"
#include "dma.h"
#include "fat/fat.h"

static uint8_t address, bus_in, bus_latch, control;
static bool driving;
static bool mock_busrq, mock_iorq = true, mock_wait_stuck_low, mock_busack_released;
static uint8_t mock_iowait_jumper = IOWAIT_ALL;
static uint8_t occupied = 0x76;
static unsigned bus_outputs, busrq_lo_calls;
static unsigned status_reads, reg_writes, bdos_closes, ctrl_resets, dma_runs;
static unsigned simh_image_syncs, simh_image_flushes;
uint8_t acia_attached_units[ACIA_COUNT];
mem_type_t mem_type = MEM_512K_RAM;
static unsigned ctl_reads[4], ctl_writes[4], dat_reads[4], dat_writes[4];
static uint8_t last_data, msx_row;
static const uint8_t* pending_samples;
static size_t samples_left;
static uint8_t asserted, fetch_byte;
static unsigned bus_status_calls;
static uint8_t debug_script_mode;
typedef struct {
    uint16_t addr;
    uint8_t data;
    uint8_t xflags;
    uint8_t strobe; /* RD or WR falling edge */
    uint8_t portb;  /* WAIT and IOXINT levels */
} debug_edge_t;
static const debug_edge_t* debug_edges;
static size_t debug_edge_count, debug_edge_pos;
static debug_edge_t active_edge;
static uint8_t debug_tstate;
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
        return debug_script_mode ? (uint8_t)active_edge.addr : address;
    case B:
        if (debug_script_mode)
            return active_edge.portb;
        /* Supply one timer state per run-loop iteration when scripted. */
        if (samples_left) {
            (void)*pending_samples++;
            if (--samples_left == 0)
                watch_flag = 1;
        }
        {
            bool wait_high = !mock_wait_stuck_low;
            if (wait_high && mock_busrq && !mock_iorq &&
                (mock_iowait_jumper & (1u << (address >> 6))))
                wait_high = false;
            return (mock_busrq ? BUSRQ : 0) | (wait_high ? WAIT : 0);
        }
    case C:
        if (debug_script_mode)
            return active_edge.data;
        /* Immediately after enabling output, PINC can still show the pull-ups. */
        return driving ? 0xff : (address == occupied ? 0x35 : bus_in);
    case D:
        return control | (mock_busack_released ? BUSACK : 0);
    default:
        assert(0);
        return 0;
    }
}

void mock_gpio_control(uint8_t port, uint8_t mask, bool high)
{
    if (port == B) {
        assert(mask == BUSRQ);
        mock_busrq = high;
        if (!high)
            busrq_lo_calls++;
    } else if (port == D && mask == CLK) {
        if (debug_script_mode) {
            if (high) {
                if (debug_tstate == 0) {
                    if (debug_edge_pos < debug_edge_count) {
                        active_edge = debug_edges[debug_edge_pos++];
                        control = RD | WR;
                    } else {
                        watch_flag = 1;
                        control = RD | WR;
                    }
                } else {
                    control = RD | WR;
                }
            } else {
                if (debug_tstate == 0) {
                    control = (RD | WR) & ~active_edge.strobe;
                    debug_tstate = 1;
                } else {
                    control = RD | WR;
                    debug_tstate = 0;
                }
            }
            return;
        }
        assert(pending_samples);
        if (high) {
            /* A single falling /RD edge for a debugger fetch. */
            assert(control & RD);
            control &= ~RD;
        }
    } else {
        assert(port == D && (mask == RD || mask == (RD | WR)));
        if (high)
            control |= mask;
        else
            control &= ~mask;
    }
}

void mock_gpio_toggle(uint8_t port, uint8_t mask) { assert(0); }
void iox0_set(uint8_t reg, uint8_t mask)
{
    (void)reg;
    {
        assert(mask == IORQ || mask == (IORQ | MREQ));
        if (mask & IORQ)
            mock_iorq = true;
    }
}
void iox0_clear(uint8_t reg, uint8_t mask)
{
    (void)reg;
    {
        assert(mask == IORQ || mask == MWAIT);
        if (mask == IORQ)
            mock_iorq = false;
    }
}
void iox0_write(uint8_t reg, uint8_t data)
{
    assert(reg == IOX_INTCON(CTRLX_PORT) || reg == IOX_DEFVAL(CTRLX_PORT) ||
           reg == IOX_GPINTEN(CTRLX_PORT));
}
uint8_t iox0_read(uint8_t reg) { assert(reg == IOX_INTCAP(CTRLX_PORT)); return ~asserted; }
bus_stat bus_status(void)
{
    bus_status_calls++;
    if (debug_script_mode)
        return (bus_stat){ .flags = control, .xflags = active_edge.xflags,
            .addr = active_edge.addr, .data = active_edge.data };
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
static bool simh_running;
void timing_run_start(void) { assert(!simh_running); simh_running = true; }
void timing_run_drain(void) {}
void timing_run_stop(void) { simh_running = false; }
void timing_end(void) {}
#if FEAT_SIMH_PSEUDO
static uint8_t simh_command;
static unsigned simh_ends;
uint8_t simh_read(void) { return simh_command; }
void simh_write(uint8_t data) { simh_command = data; }
void simh_end(void) { simh_command = 0; simh_ends++; }
#endif
#if FEAT_SIMH_HDSK
static uint8_t hdsk_command;
uint8_t simh_hdsk_read(void) { return hdsk_command; }
void simh_hdsk_write(uint8_t data) { hdsk_command = data; }
void simh_hdsk_reset(void) { hdsk_command = 0; }
#endif
FRESULT fat_close_all(void) { return FR_OK; }
void simh_image_sync_all(bool flush_floppy)
{
    simh_image_syncs++;
    if (flush_floppy)
        simh_image_flushes++;
}
void bdos_finish(void) {}
void simh_image_lock(bool locked) { (void)locked; }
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

uint8_t tms_detect(void) { return 0xbe; }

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
    memset(acia_attached_units, 0, sizeof acia_attached_units);
    acia_attached_units[0] = 1;
}
void control_reset(void) { ctrl_resets++; }
uint8_t control_sel_read(void) { return 0x90; }
uint8_t control_dat_read(void) { return 0x91; }
void control_sel_write(uint8_t d) { last_data = d; }
void control_dat_write(uint8_t d) { last_data = d; }
uint8_t acia_status(uint8_t n) { ctl_reads[n]++; return (uint8_t)(0xa0 + n); }
void acia_control(uint8_t n, uint8_t data) { ctl_writes[n]++; last_data = data; }
uint8_t acia_read(uint8_t n) { dat_reads[n]++; return (uint8_t)(0xb0 + n); }
void acia_write(uint8_t n, uint8_t data) { dat_writes[n]++; last_data = data; }
uint8_t simh_floppy_status(void) { assert(0); return 0; }
uint8_t simh_floppy_sector(void) { assert(0); return 0; }
uint8_t simh_floppy_read(void) { assert(0); return 0; }
void simh_floppy_select(uint8_t data) { assert(0); }
void simh_floppy_control(uint8_t data) { assert(0); }
void simh_floppy_write(uint8_t data) { assert(0); }
FRESULT bdos_close_all(bool force_search_close) { assert(force_search_close); bdos_closes++; return FR_OK; }


static uint8_t request(uint8_t port, uint8_t signals, uint8_t data)
{
    address = port;
    control = signals;
    bus_in = data;
    bus_outputs = 0;
    busrq_lo_calls = 0;
    iorq_dispatch();
    uint8_t result = iorq_last_data;
    assert(!driving);
    if (bus_outputs)
        assert(result == bus_latch);
    return result;
}

static void check_serial_ports(void)
{
    for (uint8_t i = 0; i < ACIA_COUNT; i++) {
        assert(request(i, WR, 0xff) == 0xff && !bus_outputs);
        uint8_t port = ACIA_CTL_PORT(i);
        if (!iorq_port_enabled(ACIA_BASE)) {
            assert(request(port, WR, 0x33) == 0x33 && !bus_outputs && !ctl_reads[i]);
            request(port + 1, RD, 0x44);
            assert(!bus_outputs && !dat_writes[i]);
            continue;
        }
        if (!acia_attached(i)) {
            /* Detached ACIA ports fall through to the external/pull-up path. */
            assert(request(port, WR, 0x33) == 0x33 && !bus_outputs && !ctl_reads[i]);
            request(port + 1, RD, 0x44);
            assert(!bus_outputs && !dat_writes[i]);
            acia_attached_units[i] = 1;
        }
        assert(request(port, WR, 0xff) == 0xa0 + i && ctl_reads[i] == 1 && bus_outputs);
        request(port, RD, 0x11);
        assert(ctl_writes[i] == 1 && last_data == 0x11 && !bus_outputs);
        assert(request(port + 1, WR, 0xff) == 0xb0 + i && dat_reads[i] == 1 && bus_outputs);
        request(port + 1, RD, 0x22);
        assert(dat_writes[i] == 1 && last_data == 0x22 && !bus_outputs);
    }
    memset(acia_attached_units, 0, sizeof acia_attached_units);
    acia_attached_units[0] = 1;
    assert(request(4, WR, 0xff) == 0xff && !bus_outputs);
    if (iorq_port_enabled(CTRL_BASE)) {
        assert(request(5, WR, 0xff) == 0x90);
        request(5, RD, 0x55);
        assert(last_data == 0x55);
        assert(request(6, WR, 0xff) == 0x91);
        request(6, RD, 0x66);
        assert(last_data == 0x66);
    } else {
        assert(request(5, WR, 0xff) == 0xff && !bus_outputs);
        assert(request(6, WR, 0xff) == 0xff && !bus_outputs);
    }
    if (!FEAT_SIMH_FLOPPY || !iorq_port_enabled(DISK_BASE))
        for (uint8_t i = 8; i <= 10; i++)
            assert(request(i, WR, 0xff) == 0xff && !bus_outputs);
}

static void check_other_ports(void)
{
#if FEAT_SIMH_HDSK
    hdsk_command = 0;
    if (iorq_port_enabled(SIMH_HDSK_PORT)) {
        request(SIMH_HDSK_PORT, RD, 0x04);
        assert(request(SIMH_HDSK_PORT, WR, 0xff) == 0x04 && bus_outputs == 1);
    } else {
        request(SIMH_HDSK_PORT, RD, 0x04);
        assert(hdsk_command == 0);
        assert(request(SIMH_HDSK_PORT, WR, 0xff) == 0xff && !bus_outputs);
    }
#else
    assert(request(0xfd, WR, 0xff) == 0xff && !bus_outputs);
#endif
#if FEAT_SIMH_PSEUDO
    simh_command = 0;
    if (iorq_port_enabled(SIMH_PORT)) {
        request(SIMH_PORT, RD, 0x06);
        assert(request(SIMH_PORT, WR, 0xff) == 0x06 && bus_outputs == 1);
    } else {
        request(SIMH_PORT, RD, 0x06);
        assert(simh_command == 0);
        assert(request(SIMH_PORT, WR, 0xff) == 0xff && !bus_outputs);
    }
#else
    assert(request(0xfe, WR, 0xff) == 0xff && !bus_outputs);
    occupied = 0xfe;
    assert(request(0xfe, WR, 0xff) == 0x35 && !bus_outputs);
    occupied = 0x76;
#endif
    if (FEAT_TMS9918) {
        assert(request(0xbf, WR, 0x4d) == 0x4d);
        assert(status_reads == 1 && reg_writes == 0 && last_data == 0x4d && bus_outputs == 0);
        request(0xbf, RD, 0x5e);
        assert(status_reads == 1 && reg_writes == 1 && last_data == 0x5e && bus_outputs == 0);
    }

    assert(request(0x75, WR, 0xff) == 0xff && bus_outputs == 0);
    assert(request(0x76, WR, 0x35) == 0x35 && bus_outputs == 0);
    assert(status_reads == FEAT_TMS9918);

#if FEAT_MSX_KEY
    if (iorq_port_enabled(MSX_KEY_BASE)) {
        assert(request(MSX_KEY_BASE, WR, 0xff) == 0xc7 && bus_outputs == 1);
        request(MSX_KEY_BASE + 1, RD, 0x04);
        assert(msx_row == 0x04 && bus_outputs == 0);
    } else {
        msx_row = 0x12;
        assert(request(MSX_KEY_BASE, WR, 0xff) == 0xff && !bus_outputs);
        request(MSX_KEY_BASE + 1, RD, 0x04);
        assert(msx_row == 0x12 && !bus_outputs);
    }
#endif

    assert(request(0x07, WR, 0xff) == 0xff && bus_outputs == 0);
    request(0x07, RD, 0x42);
    assert(bus_outputs == 0);

    assert(request(0x0C, WR, 0xff) == 0xff && bus_outputs == 0);
    assert(request(0x0F, WR, 0xff) == 0xff && bus_outputs == 0);

}

static void check_device_lookup_and_listing(void)
{
    bus_in = 0xff;
    occupied = 0x76;
    mem_type = MEM_512K_RAM;
    memset(acia_attached_units, 0, sizeof acia_attached_units);
    acia_attached_units[0] = 1;
    mock_reset_list();
    iorq_survey();
    assert(strstr(list_buf, "Board: z80ctrl REV6\n"));
    const char* mem_pos = strstr(list_buf, "Memory: 512K RAM (banked)\n");
    const char* wait_pos = strstr(list_buf,
        (IOWAIT_RANGE) == IOWAIT_00_3F ? "I/O wait: 00-3F\n" :
        (IOWAIT_RANGE) == IOWAIT_C0_FF ? "I/O wait: C0-FF\n" :
                                         "I/O wait: 00-FF\n");
    assert(mem_pos && wait_pos && mem_pos < wait_pos);
    assert(!strstr(list_buf, "Features:"));
    assert(strstr(list_buf, iorq_port_enabled(CTRL_BASE)
        ? "  05-06 z80ctrl\n" : "  05-06 z80ctrl (disabled)\n"));
#if FEAT_SIMH_FLOPPY
    assert(strstr(list_buf, iorq_port_enabled(DISK_BASE)
        ? "  08-0A floppy\n" : "  08-0A floppy (disabled)\n"));
#endif
    assert(strstr(list_buf, iorq_port_enabled(ACIA_BASE)
        ? "  10-11 acia0\n" : "  10-11 acia0 (disabled)\n"));
    assert(strstr(list_buf, iorq_port_enabled(ACIA_BASE)
        ? "  12-13 acia1 (unattached)\n" : "  12-13 acia1 (disabled)\n"));
#if FEAT_SIMH_HDSK
    assert(strstr(list_buf, iorq_port_enabled(SIMH_HDSK_PORT)
        ? "  FD    hdsk\n" : "  FD    hdsk (disabled)\n"));
#else
    assert(!strstr(list_buf, "hdsk"));
#endif
#if FEAT_SIMH_PSEUDO
    assert(strstr(list_buf, iorq_port_enabled(SIMH_PORT)
        ? "  FE    simh\n" : "  FE    simh (disabled)\n"));
#else
    assert(!strstr(list_buf, "simh"));
#endif
    assert(strstr(list_buf, iorq_port_enabled(ACIA_BASE)
        ? "  14-15 acia2 (unattached)\n" : "  14-15 acia2 (disabled)\n"));
    assert(strstr(list_buf, iorq_port_enabled(ACIA_BASE)
        ? "  16-17 acia3 (unattached)\n" : "  16-17 acia3 (disabled)\n"));
    assert(strstr(list_buf, iorq_port_enabled(MSX_KEY_BASE)
        ? "  A9-AA msxkey\n" : "  A9-AA msxkey (disabled)\n"));
    assert(strstr(list_buf, "  76    extern\n"));
    assert(strstr(list_buf, "  78    512k ram\n"));
#if FEAT_TMS9918
    assert(strstr(list_buf, "  BE-BF tms9918\n"));
#endif
#if FEAT_SN76489
    assert(strstr(list_buf, "  FF    sn76489\n"));
#endif
    /* Verify strict numerical ordering in hardware section. */
    const char* p76 = strstr(list_buf, "  76    extern");
    const char* p78 = strstr(list_buf, "  78    512k ram");
    assert(p76 && p78 && p76 < p78);
#if FEAT_SN76489
    const char* pff = strstr(list_buf, "  FF    sn76489");
    assert(pff && p78 < pff);
#endif

    /* 4-window ROM/RAM card displays 78-7C range. */
    mem_type = MEM_512K_ROM_RAM;
    occupied = 0x76;
    mock_reset_list();
    iorq_survey();
    assert(strstr(list_buf, "Memory: 512K ROM/RAM (banked)\n"));
    assert(strstr(list_buf, "  78-7C 512k rom/ram\n"));

    /* Unbanked 64K fallback does not hide an external device on MEM_BANK_BASE. */
    mem_type = MEM_64K;
    occupied = 0x78;
    mock_reset_list();
    iorq_survey();
    assert(strstr(list_buf, "Memory: 64K RAM (unbanked)\n"));
    assert(strstr(list_buf, "  78    extern\n"));
    assert(!strstr(list_buf, "512k ram"));

    /* No writable RAM reported cleanly. */
    mem_type = MEM_NONE;
    mock_reset_list();
    iorq_survey();
    assert(strstr(list_buf, "Memory: none\n"));
    mem_type = MEM_512K_RAM;
}

static void mock_dma_cb(void)
{
    assert(busrq_lo_calls == 0);
    dma_runs++;
}

static void check_dma_flag(void)
{
    static const uint8_t samples[] = { 0 };
    pending_samples = samples;
    samples_left = sizeof samples;
    dma_runs = 0;
    iorq_schedule_dma(mock_dma_cb);
    assert(DMA_PENDING_GET());
    assert(request(0x75, WR, 0xff) == 0xff);
    assert(dma_runs == 1 && !dma_function && !DMA_PENDING_GET());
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
            unsigned prev_syncs = simh_image_syncs, prev_flushes = simh_image_flushes;
#if FEAT_SIMH_PSEUDO
            unsigned prev_ends = simh_ends;
            simh_command = 0x06;
#endif
            z80_run();
#if FEAT_SIMH_PSEUDO
            assert(!simh_running);
            assert(simh_ends == prev_ends + (i < 2));
            assert(simh_command == (i < 2 ? 0 : 0x06));
            simh_command = 0x06;
#endif
            assert(simh_image_syncs == prev_syncs + 1 && simh_image_flushes == prev_flushes + (i < 2));
            assert(!watch_flag && !strcmp(list_buf, expected));
            mock_reset_list();
            control = RD | WR;
            prev_syncs = simh_image_syncs;
            prev_flushes = simh_image_flushes;
            z80_debug(1);
#if FEAT_SIMH_PSEUDO
            assert(!simh_running);
            assert(simh_ends == prev_ends + 2 * (i < 2));
            assert(simh_command == (i < 2 ? 0 : 0x06));
#endif
            assert(simh_image_syncs == prev_syncs + 1 && simh_image_flushes == prev_flushes + (i < 2));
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

static unsigned run_debug_edges(const debug_edge_t* edges, size_t count)
{
    debug_script_mode = 1;
    debug_edges = edges;
    debug_edge_count = count;
    debug_edge_pos = 0;
    debug_tstate = 0;
    bus_status_calls = 0;
    control = RD | WR;
    mock_reset_list();
    z80_debug(1);
    debug_script_mode = 0;
    return bus_status_calls;
}

static void check_fast_miss(void)
{
#if (BOARD_REV == 5 || BOARD_REV == 6)
    const uint8_t idle = WAIT | IOXINT;
    const uint8_t normal_m1 = (uint8_t)~M1;

    set_haltmask(HALT);
    watch_mask = 0;
    for (uint8_t i = 0; i < DEBUGCNT; i++)
        breaks[i] = watches[i] = (range)RANGE_DISABLED;
    breaks[OPFETCH] = (range){ 0x10f8, 0x1104 };
    breaks[MEMWR] = (range){ 0x33ff, 0x33ff };

    /* Edge 0 syncs iox_synced. Unmatched NOP reads and RAM writes skip bus_status(). */
    static const debug_edge_t misses[] = {
        { 0x1020, 0x00, normal_m1, RD, idle },
        { 0x1021, 0x00, normal_m1, RD, idle },
        { 0x3020, 0x55, 0xff, WR, idle },
        { 0x1022, 0x00, normal_m1, RD, idle },
    };
    assert(run_debug_edges(misses, sizeof misses / sizeof misses[0]) == 1);

    /* Prefix byte forces bus_status(), and non-FETCH_START forces the follow-up read too. */
    static const debug_edge_t prefixes[] = {
        { 0x1020, 0x00, normal_m1, RD, idle },
        { 0x1021, 0xdd, normal_m1, RD, idle },
        { 0x1022, 0x21, normal_m1, RD, idle },
        { 0x1023, 0x00, normal_m1, RD, idle },
    };
    assert(run_debug_edges(prefixes, sizeof prefixes / sizeof prefixes[0]) == 3);

    /* Page-wrapping range 10f8..1104 matches low byte 02h even at a different page. */
    static const debug_edge_t wrap_hit[] = {
        { 0x1020, 0x00, normal_m1, RD, idle },
        { 0x1102, 0x00, normal_m1, RD, idle },
    };
    assert(run_debug_edges(wrap_hit, sizeof wrap_hit / sizeof wrap_hit[0]) == 2);

    /* IOXINT low forces bus_status() even when ADDRLO misses (catches HALT and IORQ). */
    static const debug_edge_t iox_irq[] = {
        { 0x1020, 0x00, normal_m1, RD, idle },
        { 0x1021, 0x00, (uint8_t)~HALT, RD, WAIT },
    };
    assert(run_debug_edges(iox_irq, sizeof iox_irq / sizeof iox_irq[0]) == 2);

    /* /WAIT low also forces bus_status(). */
    static const debug_edge_t wait_low[] = {
        { 0x1020, 0x00, normal_m1, RD, idle },
        { 0x1021, 0x00, (uint8_t)~HALT, RD, IOXINT },
    };
    assert(run_debug_edges(wait_low, sizeof wait_low / sizeof wait_low[0]) == 2);

    breaks[OPFETCH] = breaks[MEMWR] = (range)RANGE_DISABLED;
#endif
}

static void check_iowait_detection(void)
{
#if (BOARD_REV == 5 || BOARD_REV == 6) && ((IOWAIT_RANGE) == IOWAIT_ALL)
    static const struct {
        uint8_t mask;
        const char* label;
    } cases[] = {
        { IOWAIT_ALL,   "I/O wait: 00-FF\n" },
        { IOWAIT_00_3F, "I/O wait: 00-3F\n" },
        { IOWAIT_40_7F, "I/O wait: 40-7F\n" },
        { IOWAIT_80_BF, "I/O wait: 80-BF\n" },
        { IOWAIT_C0_FF, "I/O wait: C0-FF\n" },
        { IOWAIT_NONE,  "I/O wait: none\n" },
    };

    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        mock_iowait_jumper = cases[i].mask;
        iorq_init();
        assert(!mock_busrq && mock_iorq);
        mock_reset_list();
        iorq_survey();
        assert(strstr(list_buf, cases[i].label));
    }

    /* 00-3F keeps low software peripherals active and disables MSX keyboard. */
    mock_iowait_jumper = IOWAIT_00_3F;
    iorq_init();
    mock_reset_list();
    iorq_survey();
    assert(strstr(list_buf, "  05-06 z80ctrl\n"));
#if FEAT_SIMH_FLOPPY
    assert(strstr(list_buf, "  08-0A floppy\n"));
#endif
    assert(strstr(list_buf, "  10-11 acia0\n"));
    assert(strstr(list_buf, "  14-15 acia2 (unattached)\n"));
#if FEAT_SIMH_HDSK
    assert(strstr(list_buf, "  FD    hdsk (disabled)\n"));
    assert(request(SIMH_HDSK_PORT, WR, 0xff) == 0xff && !bus_outputs);
#endif
#if FEAT_SIMH_PSEUDO
    assert(strstr(list_buf, "  FE    simh (disabled)\n"));
    assert(request(SIMH_PORT, WR, 0xff) == 0xff && !bus_outputs);
#endif
#if FEAT_MSX_KEY
    assert(strstr(list_buf, "  A9-AA msxkey (disabled)\n"));
    msx_row = 0x12;
    assert(request(MSX_KEY_BASE, WR, 0xff) == 0xff && !bus_outputs);
    request(MSX_KEY_BASE + 1, RD, 0x05);
    assert(msx_row == 0x12 && !bus_outputs);
#endif
    assert(request(CTRL_BASE, WR, 0xff) == 0x90 && bus_outputs);
#if FEAT_TMS9918
    /* Passive TMS9918A observation still runs on the narrow-J4 external path. */
    unsigned prev_status = status_reads, prev_reg = reg_writes;
    assert(request(0xbf, WR, 0x7a) == 0x7a && !bus_outputs);
    assert(status_reads == prev_status + 1 && last_data == 0x7a);
    request(0xbf, RD, 0x8b);
    assert(reg_writes == prev_reg + 1 && last_data == 0x8b && !bus_outputs);
#endif

    /* 80-BF disables low software peripherals and keeps MSX keyboard active. */
    mock_iowait_jumper = IOWAIT_80_BF;
    iorq_init();
    mock_reset_list();
    iorq_survey();
    assert(strstr(list_buf, "  05-06 z80ctrl (disabled)\n"));
#if FEAT_SIMH_FLOPPY
    assert(strstr(list_buf, "  08-0A floppy (disabled)\n"));
#endif
    assert(strstr(list_buf, "  10-11 acia0 (disabled)\n"));
    assert(strstr(list_buf, "  12-13 acia1 (disabled)\n"));
    assert(strstr(list_buf, "  14-15 acia2 (disabled)\n"));
    assert(strstr(list_buf, "  16-17 acia3 (disabled)\n"));
#if FEAT_MSX_KEY
    assert(strstr(list_buf, "  A9-AA msxkey\n"));
    assert(request(MSX_KEY_BASE, WR, 0xff) == 0xc7 && bus_outputs);
#endif
    assert(request(CTRL_BASE, WR, 0xff) == 0xff && !bus_outputs);
    assert(request(CTRL_BASE + 2, WR, 0xff) == 0xff && !bus_outputs);
    assert(request(ACIA_CTL_PORT(0), WR, 0xff) == 0xff && !bus_outputs);

    /* NONE disables all software peripherals. */
    mock_iowait_jumper = IOWAIT_NONE;
    iorq_init();
    mock_reset_list();
    iorq_survey();
    assert(strstr(list_buf, "  05-06 z80ctrl (disabled)\n"));
#if FEAT_MSX_KEY
    assert(strstr(list_buf, "  A9-AA msxkey (disabled)\n"));
    assert(request(MSX_KEY_BASE, WR, 0xff) == 0xff && !bus_outputs);
#endif
    assert(request(CTRL_BASE, WR, 0xff) == 0xff && !bus_outputs);

    /* Safety fallbacks keep IOWAIT_ALL when /WAIT is stuck low or /BUSACK releases. */
    mock_iowait_jumper = IOWAIT_NONE;
    mock_wait_stuck_low = true;
    iorq_init();
    mock_wait_stuck_low = false;
    mock_reset_list();
    iorq_survey();
    assert(strstr(list_buf, "I/O wait: 00-FF\n"));

    mock_iowait_jumper = IOWAIT_NONE;
    mock_busack_released = true;
    iorq_init();
    mock_busack_released = false;
    mock_reset_list();
    iorq_survey();
    assert(strstr(list_buf, "I/O wait: 00-FF\n"));

    /* Non-standard detected mask normalizes to IOWAIT_ALL everywhere. */
    mock_iowait_jumper = 0x03;
    iorq_init();
    mock_reset_list();
    iorq_survey();
    assert(strstr(list_buf, "I/O wait: 00-FF\n"));
    assert(iorq_port_enabled(CTRL_BASE));
#if FEAT_MSX_KEY
    assert(iorq_port_enabled(MSX_KEY_BASE));
    assert(request(MSX_KEY_BASE, WR, 0xff) == 0xc7 && bus_outputs);
#endif
    assert(request(CTRL_BASE, WR, 0xff) == 0x90 && bus_outputs);

    mock_iowait_jumper = IOWAIT_ALL;
    iorq_init();
#endif
}

int main(void)
{
    bus_in = 0xff;
    iorq_init();
    check_serial_ports();
    check_other_ports();
    check_device_lookup_and_listing();
    check_iowait_detection();
    check_dma_flag();
    check_stops();
    check_prefixes();
    check_fast_miss();
    return 0;
}
