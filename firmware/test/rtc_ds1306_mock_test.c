#include <assert.h>
#include <stdbool.h>
#include <string.h>

#include "avr_spi.h"
#include "chipsel.h"
#include "rtc.h"
#include "rtc_ds1306.h"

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
    if (burst_write)
        regs[burst_idx++] = data;
    else
        return regs[burst_idx++];
    return 0;
}

int main(void)
{
    struct tm date = {
        .tm_sec = 59, .tm_min = 42, .tm_hour = 21,
        .tm_mday = 17, .tm_mon = 9, .tm_year = 26, .tm_wday = 4
    };
    rtc_set_date(&date);
    assert(!selected && cur_speed == SPI_FAST && cur_phase == SPI_PHASE0);
    assert(regs[RTC_SEC] == 0x59 && regs[RTC_MIN] == 0x42 && regs[RTC_HOUR] == 0x21);
    assert(regs[RTC_WEEKDAY] == 4 && regs[RTC_DAY] == 0x17 && regs[RTC_MONTH] == 0x09 && regs[RTC_YEAR] == 0x26);

    struct tm out = {0};
    rtc_get_date(&out);
    assert(out.tm_sec == 59 && out.tm_min == 42 && out.tm_hour == 21);
    assert(out.tm_mday == 17 && out.tm_mon == 9 && out.tm_year == 26 && out.tm_wday == 4);

    // 12-hour PM encoding on DS1306 (bit 6 = 12/24, bit 5 = AM/PM).
    rtc_write(RTC_HOUR, (1 << RTC_1224) | (1 << RTC_AMPM) | 0x07);
    assert(rtc_read(RTC_HOUR) == ((1 << RTC_1224) | (1 << RTC_AMPM) | 0x07));
    rtc_get_date(&out);
    assert(out.tm_hour == 19);

    assert(rtc_nvram_size() == RTC_RAM_SIZE);
    regs[RTC_CONTROL] = (1 << RTC_WP);
    rtc_nvram_write(0, 0x57);
    rtc_nvram_write(RTC_RAM_SIZE - 1, 0xa5);
    rtc_nvram_write(RTC_RAM_SIZE, 0x11);
    assert((regs[RTC_CONTROL] & (1 << RTC_WP)) == 0);
    assert(rtc_nvram_read(0) == 0x57);
    assert(rtc_nvram_read(RTC_RAM_SIZE - 1) == 0xa5);
    assert(rtc_nvram_read(RTC_RAM_SIZE) == 0xff);
    return 0;
}
