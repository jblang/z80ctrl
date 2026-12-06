#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "rtc.h"
#include "z8csys.h"

static uint8_t mock_clkdiv = 2;
static unsigned clk_runs = 0;
static unsigned uart_flushes = 0;
static uint8_t last_uart = 0xff;
static uint32_t last_baud = 0;
static uint8_t reject_baud = 0;

uint8_t get_clkdiv(void)
{
    return mock_clkdiv;
}

void set_clkdiv(uint8_t div)
{
    mock_clkdiv = div;
}

void clk_run(void)
{
    clk_runs++;
}

void uart_flush(void)
{
    uart_flushes++;
}

uint8_t uart_init(uint8_t uart, uint32_t baud)
{
    last_uart = uart;
    last_baud = baud;
    return reject_baud ? 0 : 1;
}

#ifdef USE_RTC
static struct tm mock_date = {
    .tm_sec = 45,
    .tm_min = 32,
    .tm_hour = 14,
    .tm_mday = 5,
    .tm_mon = 12,
    .tm_wday = 6,
    .tm_year = 26,
};
static uint8_t mock_nvram[31];

void rtc_get_date(struct tm* date)
{
    *date = mock_date;
}

void rtc_set_date(struct tm* date)
{
    mock_date = *date;
}

uint8_t rtc_nvram_size(void)
{
    return sizeof mock_nvram;
}

uint8_t rtc_nvram_read(uint8_t idx)
{
    return idx < sizeof mock_nvram ? mock_nvram[idx] : 0xff;
}

void rtc_nvram_write(uint8_t idx, uint8_t value)
{
    if (idx < sizeof mock_nvram)
        mock_nvram[idx] = value;
}
#endif

static void test_z8csys(void)
{
    mock_clkdiv = 4; /* 20MHz / 4 = 5000 kHz */
    z8csys_on_z80_start();

    z8c_sys_mailbox_t sys = { 0 };
    z8csys_get_info(&sys);
    assert(sys.status == 0);
#ifdef USE_RTC
    assert(sys.features == (Z8C_SYS_FEAT_CLKDIV | Z8C_SYS_FEAT_UART | Z8C_SYS_FEAT_SCTIM | Z8C_SYS_FEAT_WBWRTC));
    assert(sys.nvram_size == 31);
#else
    assert(sys.features == (Z8C_SYS_FEAT_CLKDIV | Z8C_SYS_FEAT_UART | Z8C_SYS_FEAT_SCTIM));
    assert(sys.nvram_size == 0);
#endif
    assert(sys.clkdiv == 4 && sys.base_clkdiv == 4 && sys.cpukhz == 5000u);
    assert(sys.uart_baud[0] == 0x19 && sys.uart_baud[1] == 0x19);

    /* Reject invalid clkdiv < 2 */
    unsigned prev_runs = clk_runs;
    sys.clkdiv = 1;
    z8csys_set_clkdiv(&sys);
    assert(sys.status == 2 && sys.clkdiv == 4 && clk_runs == prev_runs);

    /* Accept valid clkdiv >= 2 without changing base_clkdiv */
    sys.clkdiv = 2;
    z8csys_set_clkdiv(&sys);
    assert(sys.status == 0 && sys.clkdiv == 2 && sys.base_clkdiv == 4 && sys.cpukhz == 10000u);
    assert(clk_runs == prev_runs + 1);

    /* UART0/1 baud R/W */
    z8c_baud_mailbox_t bmb = { .uart = 1, .baud_code = 0x07 }; /* SER_BAUD9600 */
    z8csys_set_baud(&bmb);
    assert(bmb.status == 0 && bmb.baud_code == 0x07);
    assert(last_uart == 1 && last_baud == 9600UL && uart_flushes == 1);

    z8csys_get_info(&sys);
    assert(sys.uart_baud[0] == 0x19 && sys.uart_baud[1] == 0x07);

    reject_baud = 1;
    bmb = (z8c_baud_mailbox_t){ .uart = 1, .baud_code = 0x1F };
    z8csys_set_baud(&bmb);
    assert(bmb.status == 2 && bmb.baud_code == 0x07);
    assert(last_uart == 1 && last_baud == 7372800UL && uart_flushes == 2);
    reject_baud = 0;

    bmb = (z8c_baud_mailbox_t){ .uart = 2, .baud_code = 0x07 };
    z8csys_set_baud(&bmb);
    assert(bmb.status == 2);
}

static void test_z8cwrtc(void)
{
    z8c_rtc_mailbox_t rmb = { 0 };
    z8c_nvram_mailbox_t nmb = { 0 };
#ifdef USE_RTC
    z8cwrtc_get_time(&rmb);
    assert(rmb.status == 0 && rmb.nvram_size == 31);
    assert(rmb.bcd[0] == 0x26 && rmb.bcd[1] == 0x12 && rmb.bcd[2] == 0x05);
    assert(rmb.bcd[3] == 0x14 && rmb.bcd[4] == 0x32 && rmb.bcd[5] == 0x45 && rmb.bcd[6] == 0x06);

    /* Modify BCD fields and commit */
    rmb.bcd[0] = 0x27;
    rmb.bcd[1] = 0x01;
    rmb.bcd[2] = 0x09;
    rmb.bcd[3] = 0x08;
    rmb.bcd[4] = 0x15;
    rmb.bcd[5] = 0x30;
    rmb.bcd[6] = 0x06;
    z8cwrtc_set_time(&rmb);
    assert(rmb.status == 0 && rmb.nvram_size == 31);
    assert(mock_date.tm_year == 27 && mock_date.tm_mon == 1 && mock_date.tm_mday == 9);
    assert(mock_date.tm_hour == 8 && mock_date.tm_min == 15 && mock_date.tm_sec == 30 && mock_date.tm_wday == 6);

    /* NVRAM R/W and bounds */
    nmb = (z8c_nvram_mailbox_t){ .index = 0, .value = 0x5A };
    z8cwrtc_nvram_write(&nmb);
    assert(nmb.status == 0 && nmb.size == 31);

    nmb = (z8c_nvram_mailbox_t){ .index = 30, .value = 0xC3 };
    z8cwrtc_nvram_write(&nmb);
    assert(nmb.status == 0);

    nmb = (z8c_nvram_mailbox_t){ .index = 31, .value = 0x99 };
    z8cwrtc_nvram_write(&nmb);
    assert(nmb.status == 2);

    nmb = (z8c_nvram_mailbox_t){ .index = 0 };
    z8cwrtc_nvram_read(&nmb);
    assert(nmb.status == 0 && nmb.value == 0x5A);

    nmb = (z8c_nvram_mailbox_t){ .index = 30 };
    z8cwrtc_nvram_read(&nmb);
    assert(nmb.status == 0 && nmb.value == 0xC3);

    nmb = (z8c_nvram_mailbox_t){ .index = 31 };
    z8cwrtc_nvram_read(&nmb);
    assert(nmb.status == 2 && nmb.value == 0xff);
#else
    z8cwrtc_get_time(&rmb);
    assert(rmb.status == 4 && rmb.nvram_size == 0);
    z8cwrtc_set_time(&rmb);
    assert(rmb.status == 4);
    nmb = (z8c_nvram_mailbox_t){ .index = 0, .value = 0x5A };
    z8cwrtc_nvram_write(&nmb);
    assert(nmb.status == 4 && nmb.size == 0);
    nmb = (z8c_nvram_mailbox_t){ .index = 0 };
    z8cwrtc_nvram_read(&nmb);
    assert(nmb.status == 4 && nmb.value == 0xff);
#endif
}

static void test_sctim(void)
{
    sctim_reset();
    assert(!sctim_irq_pending());
    uint8_t s0 = sctim_read();
    assert((s0 & 0x80) == 0x80);

    /* Disabled timer still advances tick at 50 Hz (100 Hz / 2) for SCTIM_DETECT */
    sctim_tick_100hz();
    sctim_tick_100hz();
    uint8_t s1 = sctim_read();
    assert(!sctim_irq_pending());
    assert((s1 & 0x80) == 0x80);
    assert((s1 & 0x03) == ((s0 + 1) & 0x03));

    /* Enable IRQ */
    sctim_write(0xff);
    assert(!sctim_irq_pending());
    assert((sctim_read() & 0x80) == 0x80);

    /* Every two 100 Hz ticks assert 50 Hz IRQ */
    sctim_tick_100hz();
    assert(sctim_irq_pending());
    assert((sctim_read() & 0x80) == 0x00);
    assert((sctim_read() & 0x03) == ((s1 + 1) & 0x03));

    /* Write $FF acknowledges and keeps enabled; write $00 disables & clears */
    sctim_write(0xff);
    assert(!sctim_irq_pending());
    sctim_tick_100hz();
    sctim_tick_100hz();
    assert(sctim_irq_pending());
    sctim_write(0x00);
    assert(!sctim_irq_pending());
    sctim_tick_100hz();
    sctim_tick_100hz();
    assert(!sctim_irq_pending());

    sctim_write(0xff);
    sctim_tick_100hz();
    sctim_tick_100hz();
    assert(sctim_irq_pending());
    sctim_reset();
    assert(!sctim_irq_pending());
}

int main(void)
{
    test_z8csys();
    test_z8cwrtc();
    test_sctim();
    return 0;
}
