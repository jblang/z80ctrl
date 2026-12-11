#include <assert.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "avr_spi.h"
#include "chipsel.h"
#include "rtc.h"
#include "rtc_ds1306.h"
#include "z80ctrl.h"

static uint8_t regs[RTC_RAM_BASE + RTC_RAM_SIZE];
static bool selected;
static spi_speed_t cur_speed = SPI_FAST;
static spi_phase_t cur_phase = SPI_PHASE0;
static uint8_t burst_idx;
static bool burst_started, burst_write;

void spi_speed(spi_speed_t speed) { cur_speed = speed; }
void spi_phase(spi_phase_t phase) { cur_phase = phase; }

void cs_activate(chipsel_t device)
{
    if (device == CS_RTC) {
        assert(!selected && cur_speed == SPI_SLOW && cur_phase == SPI_PHASE1);
        selected = true;
        burst_started = false;
    } else {
        assert(device == CS_IDLE && selected);
        selected = false;
    }
}

uint8_t spi_exchange(uint8_t data)
{
    assert(selected);
    if (!burst_started) {
        burst_started = true;
        burst_write = (data & RTC_WRITE) != 0;
        burst_idx = data & ~RTC_WRITE;
        return 0;
    }
    assert(burst_idx < sizeof regs);
    if (burst_write) {
        assert(burst_idx == RTC_CONTROL || !(regs[RTC_CONTROL] & (1 << RTC_WP)));
        regs[burst_idx++] = data;
    }
    else
        return regs[burst_idx++];
    return 0;
}

static char output[128];

int printf_P(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    size_t used = strlen(output);
    int len = vsnprintf(output + used, sizeof output - used, format, args);
    va_end(args);
    assert(len >= 0 && (size_t)len < sizeof output - used);
    return len;
}

static void check_date_command(void)
{
    char* args[] = { "date", "+0009", "12", "18", "4", "7", "05", "59" };
    cli_date(8, args);
    const uint8_t expected[] = { 0x59, 0x05, 0x07, 0x04, 0x18, 0x12, 0x09 };
    assert(memcmp(regs, expected, sizeof expected) == 0);
    cli_date(1, args);
    assert(strcmp(output, "The time is 7:05:59 on 12/18/09\n"
                          "usage: date <yy mm dd wd hh mm ss>\n") == 0);

    args[1] = "26";
    char* invalid[] = { "5a", "60", "101", "", "+", "-1", "0x12" };
    for (unsigned i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        args[7] = invalid[i];
        output[0] = 0;
        cli_date(8, args);
        assert(strcmp(output, "invalid argument\n") == 0);
        assert(memcmp(regs, expected, sizeof expected) == 0);
    }
    args[7] = "59";
    args[2] = "02";
    args[3] = "29"; /* February 2026 has only 28 days. */
    output[0] = 0;
    cli_date(8, args);
    assert(strcmp(output, "invalid argument\n") == 0);
    assert(memcmp(regs, expected, sizeof expected) == 0);

    args[3] = "28";
    args[4] = "0";
    output[0] = 0;
    cli_date(8, args);
    assert(strcmp(output, "invalid argument\n") == 0);
    assert(memcmp(regs, expected, sizeof expected) == 0);
}

int main(void)
{
    rtc_time_t date = {
        .second = 0x59, .minute = 0x42, .hour = 0x21,
        .day = 0x17, .month = 9, .year = 0x26, .weekday = 4
    };
    regs[RTC_CONTROL] = (1 << RTC_WP) | (1 << RTC_HZ);
    rtc_set(&date);
    assert(regs[RTC_CONTROL] == ((1 << RTC_WP) | (1 << RTC_HZ)));
    assert(!selected && cur_speed == SPI_FAST && cur_phase == SPI_PHASE0);
    assert(regs[RTC_SEC] == 0x59 && regs[RTC_MIN] == 0x42 && regs[RTC_HOUR] == 0x21);
    assert(regs[RTC_WEEKDAY] == 4 && regs[RTC_DAY] == 0x17 && regs[RTC_MONTH] == 0x09 && regs[RTC_YEAR] == 0x26);

    rtc_time_t out;
    rtc_get(&out);
    assert(memcmp(&out, &date, sizeof date) == 0);

    for (unsigned h = 0; h < 24; ++h) {
        uint8_t twelve = rtc_from_decimal(h % 12 ? h % 12 : 12);
        regs[RTC_HOUR] = (1 << RTC_1224) | (h >= 12 ? 1 << RTC_AMPM : 0) | twelve;
        rtc_time_t time;
        rtc_get(&time);
        assert(time.hour == rtc_from_decimal(h) && time.year == 0x26 && time.minute == 0x42);
    }

    assert(rtc_nvram_size() == RTC_RAM_SIZE);
    regs[RTC_CONTROL] = (1 << RTC_WP);
    rtc_nvram_write(0, 0x57);
    rtc_nvram_write(RTC_RAM_SIZE - 1, 0xa5);
    rtc_nvram_write(RTC_RAM_SIZE, 0x11);
    assert((regs[RTC_CONTROL] & (1 << RTC_WP)) == 0);
    assert(rtc_nvram_read(0) == 0x57);
    assert(rtc_nvram_read(RTC_RAM_SIZE - 1) == 0xa5);
    assert(rtc_nvram_read(RTC_RAM_SIZE) == 0xff);
    check_date_command();
    return 0;
}
