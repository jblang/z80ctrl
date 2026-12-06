#include <assert.h>
#include <stdbool.h>
#include <string.h>

#include "avr_spi.h"
#include "chipsel.h"
#include "rtc.h"
#include "rtc_ds1302.h"

static uint8_t tx[2 + 1 + RTC_CLKSIZE];
static const uint8_t rx[RTC_CLKSIZE] = { 0x59, 0x58, 0x23, 0x22, 0x11, 6, 0x26, 0 };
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

static void check_bursts(void)
{
    const uint8_t lengths[] = {0, 1, RTC_CLKSIZE};
    uint8_t bytes[RTC_CLKSIZE];
    for (unsigned i = 0; i < sizeof lengths; i++) {
        uint8_t len = lengths[i];
        reset();
        memset(bytes, 0xaa, sizeof bytes);
        rtc_read_burst(RTC_CLKBURST, len, len == 0 ? NULL : bytes);
        assert(starts == 1 && ends == 1 && tx_count == 1 && rx_count == len);
        assert(tx[0] == (RTC_CLKBURST | RTC_READ) && memcmp(bytes, rx, len) == 0);
        if (len < sizeof bytes)
            assert(bytes[len] == 0xaa);

        reset();
        rtc_write_burst(RTC_CLKBURST | RTC_READ, len, len == 0 ? NULL : bytes);
        assert(starts == 1 && ends == 1 && tx_count == len + 1u && rx_count == 0);
        assert(tx[0] == RTC_CLKBURST && memcmp(tx + 1, bytes, len) == 0);
    }
}

static void check_set_date(void)
{
    reset();
    struct tm date = { .tm_sec = 59, .tm_min = 58, .tm_hour = 23, .tm_mday = 22,
        .tm_mon = 11, .tm_wday = 6, .tm_year = 26 };
    rtc_set_date(&date);
    assert(starts == 2 && ends == 2 && tx_count == sizeof tx && rx_count == 0);
    assert(tx[0] == RTC_WPREG && tx[1] == 0 && tx[2] == RTC_CLKBURST);
    assert(memcmp(tx + 3, rx, sizeof rx) == 0);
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
    check_bursts();
    check_set_date();
    check_nvram();
    return 0;
}
