#include <assert.h>
#include <stdbool.h>
#include <string.h>

#include "avr_spi.h"
#include "chipsel.h"
#include "rtc.h"
#include "rtc_ds1302.h"

static uint8_t tx[2 + 1 + RTC_CLKSIZE];
static uint8_t rx[RTC_CLKSIZE] = { 0x59, 0x58, 0x23, 0x22, 0x11, 6, 0x26, 0 };
static unsigned starts, ends, tx_count, rx_count;
static bool multiplexed, selected;

static void reset(void)
{
    assert(!multiplexed && !selected);
    starts = ends = tx_count = rx_count = 0;
}

void cs_activate(chipsel_t device)
{
    assert(multiplexed);
    if (device == CS_RTC) {
        assert(!selected);
        selected = true;
    } else {
        assert(device == CS_IDLE && selected);
        selected = false;
    }
}

void miso_multiplex_begin(void)
{
    assert(!multiplexed && !selected);
    multiplexed = true;
    starts++;
}

void miso_multiplex_end(void)
{
    assert(multiplexed && !selected);
    multiplexed = false;
    ends++;
}

void miso_multiplex_out(uint8_t byte)
{
    assert(multiplexed && selected && tx_count < sizeof tx);
    tx[tx_count++] = byte;
}

uint8_t miso_multiplex_in(void)
{
    assert(multiplexed && selected && rx_count < sizeof rx);
    return rx[rx_count++];
}

static void check_set_date(void)
{
    reset();
    rtc_time_t date = { .second = 0x59, .minute = 0x58, .hour = 0x23, .day = 0x22,
        .month = 0x11, .weekday = 6, .year = 0x26 };
    rtc_set(&date);
    assert(starts == 2 && ends == 2 && tx_count == sizeof tx && rx_count == 0);
    assert(tx[0] == RTC_WPREG && tx[1] == 0 && tx[2] == RTC_CLKBURST);
    assert(memcmp(tx + 3, rx, sizeof rx) == 0);
}

static void check_clock(void)
{
    rx[0] |= 0x80; /* DS1302 clock-halt control bit. */
    for (unsigned h = 0; h < 24; ++h) {
        uint8_t twelve = rtc_from_decimal(h % 12 ? h % 12 : 12);
        rx[2] = (1 << RTC_1224) | (h >= 12 ? 1 << RTC_AMPM : 0) | twelve;
        reset();
        rtc_time_t date;
        rtc_get(&date);
        assert(starts == 1 && ends == 1 && tx_count == 1 && rx_count == RTC_CLKSIZE);
        assert(tx[0] == (RTC_CLKBURST | RTC_READ));
        assert(date.hour == rtc_from_decimal(h) && date.second == 0x59 && date.minute == 0x58);
        assert(date.year == 0x26 && date.month == 0x11 && date.day == 0x22 && date.weekday == 6);
    }
    rx[0] = 0x59;
    rx[2] = 0x23;
}

static void check_nvram(void)
{
    assert(rtc_nvram_size() == RTC_RAMSIZE);

    reset();
    uint8_t val = rtc_nvram_read(5);
    assert(starts == 1 && ends == 1 && tx_count == 1 && rx_count == 1);
    assert(tx[0] == ((RTC_RAMBASE + (5 << 1)) | RTC_READ) && val == rx[0]);

    reset();
    val = rtc_nvram_read(RTC_RAMSIZE);
    assert(starts == 0 && ends == 0 && tx_count == 0 && rx_count == 0 && val == 0xff);

    reset();
    rtc_nvram_write(RTC_RAMSIZE - 1, 0x57);
    assert(starts == 2 && ends == 2 && tx_count == 4 && rx_count == 0);
    assert(tx[0] == RTC_WPREG && tx[1] == 0);
    assert(tx[2] == (RTC_RAMBASE + ((RTC_RAMSIZE - 1) << 1)) && tx[3] == 0x57);

    reset();
    rtc_nvram_write(RTC_RAMSIZE, 0x12);
    assert(starts == 0 && ends == 0 && tx_count == 0 && rx_count == 0);
}

int main(void)
{
    check_set_date();
    check_clock();
    check_nvram();
    return 0;
}
