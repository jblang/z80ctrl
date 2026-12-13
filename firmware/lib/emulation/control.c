/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2026 J.B. Langston
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

/**
 * @file
 * @ingroup guest
 * @brief z80ctrl selector and data ports for the timer, RTC and external expanders.
 */

#include <string.h>
#include "control.h"
#include "avr_spi.h"
#include "dma.h"
#include "harvard.h"
#include "mcp23s17.h"
#ifdef USE_RTC
#include "rtc.h"
#endif

/** @brief Read-only z80ctrl selectors for polling the guest timer. */
enum {
    TIMER_HZ = 0x10,     /**< Ticks per second. */
    TIMER_LOW = 0x11,    /**< Reading the low byte captures the whole counter. */
    TIMER_HIGH = 0x14    /**< Last of the three latched upper bytes. */
};

/** @brief Last selector written, including invalid selections. */
static uint8_t current_selector = IOX_GPIOSEL;
/** @brief The three upper bytes latched by the last low-byte read. */
static uint8_t tick_high[3];

/** @brief Read the timer without touching the DMA mailbox.
 * @param reg Timer selector 10h–14h.
 * @return Frequency, fresh low byte or a previously captured upper byte.
 */
static uint8_t timer_read(uint8_t reg)
{
    if (reg == TIMER_HZ)
        return DMA_TMR_FREQ;
    if (reg == TIMER_LOW) {
        uint32_t ticks = dma_timer_ticks();
        tick_high[0] = ticks >> 8;
        tick_high[1] = ticks >> 16;
        tick_high[2] = ticks >> 24;
        return (uint8_t)ticks;
    }
    return tick_high[reg - TIMER_LOW - 1];
}

#ifdef USE_RTC
/** @brief RTC port selectors. Seconds through year run opposite to the DMA layout. */
enum {
    CLOCK_SECOND = 0,     /**< Read first to latch, write last to commit. */
    CLOCK_DAY = 3,        /**< Day of month, starting at one. */
    CLOCK_MONTH = 4,      /**< Month, starting at one. */
    CLOCK_YEAR = 5,       /**< Last field in the reversed sequence. */
    CLOCK_WEEKDAY = 6,    /**< Weekday follows the year. */
    RTC_CAPACITY = 8,     /**< Number of bytes of battery-backed RAM. */
    RTC_INDEX = 9,        /**< Zero-based RAM index. */
    RTC_DATA = 10         /**< Read or write the indexed byte. */
};

/** @brief The read latch and pending writes share one BCD calendar. */
static rtc_time_t snapshot;
/** @brief Current use of the calendar buffer. */
enum {
    CLOCK_IDLE,    /**< No pending reads or writes. */
    CLOCK_READING, /**< Seconds latched the remaining fields. */
    CLOCK_WRITING  /**< Waiting for seconds to commit the pending fields. */
};
/** @brief State of the shared calendar buffer. */
static uint8_t clock_mode;
/** @brief Invalid until the guest selects an NVRAM byte. */
static uint8_t nv_index = 0xff;

/** @brief Check the complete calendar before exposing it or writing it to the RTC.
 * @return True for valid clock fields including a weekday.
 */
static bool snapshot_valid(void)
{
    return snapshot.weekday >= 1 && snapshot.weekday <= 7 && rtc_valid_time(&snapshot);
}

/** @brief Map a binary port selector to the corresponding BCD calendar byte.
 * @param reg Calendar selector 00h–06h.
 * @return Address of the field in the snapshot.
 */
static uint8_t* clock_field(uint8_t reg)
{
    return &((uint8_t*)&snapshot)[reg == CLOCK_WEEKDAY ? reg : CLOCK_YEAR - reg];
}

/** @brief Read a binary clock field or NVRAM byte.
 * @param reg Selector in the range 00h–0Ah.
 * @return Requested byte or FFh for unavailable data.
 */
static uint8_t clock_read(uint8_t reg)
{
    if (reg == RTC_CAPACITY)
        return rtc_nvram_size();
    if (reg == RTC_INDEX)
        return nv_index;
    if (reg == RTC_DATA)
        return rtc_nvram_read(nv_index);
    if (reg > CLOCK_WEEKDAY)
        return 0xff;

    if (reg == CLOCK_SECOND || clock_mode != CLOCK_READING) {
        rtc_get(&snapshot);
        clock_mode = reg == CLOCK_SECOND ? CLOCK_READING : CLOCK_IDLE;
    }
    return snapshot_valid() ? rtc_to_decimal(*clock_field(reg)) : 0xff;
}

/** @brief Stage binary fields and commit them in a single validated RTC burst.
 * @param reg Selector in the range 00h–0Ah.
 * @param data Field value, index or NVRAM byte.
 */
static void clock_write(uint8_t reg, uint8_t data)
{
    if (reg == RTC_INDEX) {
        nv_index = data;
    } else if (reg == RTC_DATA) {
        rtc_nvram_write(nv_index, data);
    } else if (reg <= CLOCK_WEEKDAY) {
        static const uint8_t maximum[] PROGMEM = { 59, 59, 23, 31, 12, 99, 7 };
        if (data > pgm_read_byte(&maximum[reg]) ||
            (!data && (reg == CLOCK_DAY || reg == CLOCK_MONTH || reg == CLOCK_WEEKDAY)))
            return;

        // Preserve unspecified fields from the start of this write sequence.
        if (clock_mode != CLOCK_WRITING)
            rtc_get(&snapshot);
        *clock_field(reg) = rtc_from_decimal(data);
        clock_mode = CLOCK_WRITING;
        if (reg == CLOCK_SECOND) {
            // Check month length and leap years only after all fields are staged.
            if (snapshot_valid())
                rtc_set(&snapshot);
            clock_mode = CLOCK_IDLE;
        }
    }
}
#endif

/** @brief Maximum number of SPI controllers. */
#define IOX_SPI_COUNT 4

/** @brief Shared GPIO and SPI chip address, including invalid selections. */
static uint8_t gpio_chip = 1;

/** @brief Return the GPB pins wired to populated SPI headers.
 * @param chip Validated external address, 1 through 7.
 * @return Reserved GPB4–7 mask. A GPIO-only build omits the exchange code.
 */
static uint8_t reserved_pins(uint8_t chip)
{
#ifdef IOX_SPI_MASKS
    static const uint8_t masks[] PROGMEM = { IOX_SPI_MASKS };
    _Static_assert(sizeof masks == 7, "supply one IOX SPI mask per address");
    return pgm_read_byte(&masks[chip - 1]) & 0xf0;
#else
    (void)chip;
    return 0;
#endif
}

void iox_init(void)
{
    iox_init_chips(reserved_pins);
}

/** @brief Translate the six validated GPIO selectors to register pairs.
 * @param selector IOX_DDRA through IOX_PUEB.
 * @return BANK=0 register number.
 */
static uint8_t gpio_reg(uint8_t selector)
{
    uint8_t base = selector <= IOX_DDRB ? IODIRA : selector <= IOX_GPIOB ? GPIOA : GPPUA;
    return base + ((selector - IOX_DDRA) & 1);
}

/** @brief Length minus one and speed for each SPI controller. */
static uint8_t spi_config[IOX_SPI_COUNT];
/** @brief Guest-enabled subset of each controller's reserved pins. */
static uint8_t spi_enabled[IOX_SPI_COUNT];
/** @brief In-place transmit and receive buffer for one assertion of CS. */
static uint8_t spi_bytes[16];
/** @brief Next byte to collect or deliver. */
static uint8_t spi_pos;
/** @brief True while the buffer contains received bytes. */
static bool spi_replying;

/** @brief Discard partial transmit data and unread SPI replies. */
static void spi_cancel(void)
{
#ifdef IOX_SPI_MASKS
    spi_pos = 0;
    spi_replying = false;
#endif
}

/** @brief Complete one mode 0, MSB-first exchange before returning to the Z80.
 * @param chip Validated external address.
 * @param pins All reserved GPB select bits on this chip.
 * @param pin Single enabled GPB select bit.
 * @param len Number of bytes to exchange.
 * @param fast Use the normal expander clock instead of the slow clock.
 */
static void spi_transfer(uint8_t chip, uint8_t pins, uint8_t pin, uint8_t len, bool fast)
{
    uint8_t idle = iox_read(chip, OLATB) | pins;
    // Releasing IOXCS returns the decoder to AUXCS2 and asserts the header.
    iox_write(chip, OLATB, idle & ~pin);
    if (!fast)
        spi_speed(SPI_SLOW);
    for (uint8_t i = 0; i < len; i++)
        spi_bytes[i] = spi_exchange(spi_bytes[i]);
    if (!fast)
        spi_speed(SPI_FAST);
    iox_write(chip, OLATB, idle);
}

/** @brief Access one SPI setting or buffered header.
 * @param chip External chip selected by GPIOSEL.
 * @param selector SPIEN, SPICFG or SPI1–4.
 * @param write True for an OUT.
 * @param data Transmitted byte for an OUT.
 * @return Selected setting, reply byte or FFh if unavailable.
 */
static uint8_t spi_access(uint8_t chip, uint8_t selector, bool write, uint8_t data)
{
    // U2 must be strapped to address 1, 3, 5 or 7 to drive SPI headers.
    uint8_t pins = reserved_pins(chip);
    if (!(chip & 1) || !pins)
        return selector <= IOX_SPICFG ? 0 : 0xff;
    uint8_t index = chip >> 1;
    if (selector == IOX_SPICFG) {
        if (write)
            spi_config[index] = data & 0x1f;
        return spi_config[index];
    }
    if (selector == IOX_SPIEN) {
        if (write)
            spi_enabled[index] = data & pins;
        return spi_enabled[index];
    }
    uint8_t pin = 0x10u << (selector - IOX_SPI1);
    if (!(spi_enabled[index] & pin))
        return 0xff;

    uint8_t config = spi_config[index];
    uint8_t len = (config & 15) + 1;
    if (write && spi_replying)
        spi_cancel();
    if (write) {
        spi_bytes[spi_pos++] = data;
        if (spi_pos < len)
            return 0;
    } else if (!spi_replying) {
        memset(spi_bytes + spi_pos, 0xff, len - spi_pos);
    }
    if (!spi_replying) {
        spi_transfer(chip, pins, pin, len, config & 0x10);
        spi_replying = true;
        spi_pos = 0;
        if (write)
            return 0;
    }
    uint8_t result = spi_bytes[spi_pos++];
    if (spi_pos == len)
        spi_cancel();
    return result;
}

/** @brief Decode a guest or monitor access without exposing chip zero.
 * @param selector GPIO or SPI selector.
 * @param write True for a write.
 * @param data Byte supplied for a write.
 * @return Read byte or FFh for an invalid selector. Writes discard the result.
 */
static uint8_t iox_access(uint8_t selector, bool write, uint8_t data)
{
    if (selector == IOX_GPIOSEL) {
        if (write) {
            // The monitor can change chips without writing the guest selector.
            spi_cancel();
            gpio_chip = data;
        }
        return gpio_chip;
    }
    uint8_t chip = gpio_chip;
    if (chip == 0 || chip > 7)
        return 0xff;
    if (selector >= IOX_SPIEN && selector <= IOX_SPI4)
        return spi_access(chip, selector, write, data);
    if (!iox_gpio_valid(selector))
        return 0xff;

    uint8_t reg = gpio_reg(selector);
    if (!write) {
        data = iox_read(chip, reg);
        return reg <= IODIRB ? ~data : data;
    }
    if (reg <= IODIRB)
        data = ~data;
    if (reg & 1) {
        uint8_t pins = reserved_pins(chip);
        data = reg == GPIOB ? data | pins : data & ~pins;
    }
    iox_write(chip, reg, data);
    return 0;
}

uint8_t iox_gpio_read(uint8_t selector)
{
    if (!iox_gpio_valid(selector))
        return 0xff;
    return iox_access(selector, false, 0);
}

void iox_gpio_write(uint8_t selector, uint8_t data)
{
    if (!iox_gpio_valid(selector))
        return;
    iox_access(selector, true, data);
}

uint8_t ctrl_sel_read(void)
{
    return current_selector;
}

void ctrl_sel_write(uint8_t data)
{
    spi_cancel();
    current_selector = data;
}

uint8_t ctrl_dat_read(void)
{
    if (current_selector >= IOX_GPIOSEL)
        return iox_access(current_selector, false, 0);
    if (current_selector >= TIMER_HZ && current_selector <= TIMER_HIGH)
        return timer_read(current_selector);
#ifdef USE_RTC
    if (current_selector <= RTC_DATA)
        return clock_read(current_selector);
#endif
    return 0xff;
}

void ctrl_dat_write(uint8_t data)
{
    if (current_selector >= IOX_GPIOSEL)
        iox_access(current_selector, true, data);
#ifdef USE_RTC
    else if (current_selector <= RTC_DATA)
        clock_write(current_selector, data);
#endif
}

void ctrl_reset(void)
{
    current_selector = IOX_GPIOSEL;
    gpio_chip = 1;
#ifdef IOX_SPI_MASKS
    memset(spi_config, 0, sizeof spi_config);
    memset(spi_enabled, 0, sizeof spi_enabled);
#endif
    spi_cancel();
    memset(tick_high, 0, sizeof tick_high);
#ifdef USE_RTC
    clock_mode = CLOCK_IDLE;
    nv_index = 0xff;
#endif
}
