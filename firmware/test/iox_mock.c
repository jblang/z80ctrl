/* Exercise the IOX ports and MCP23S17 together at the SPI wire boundary. */
#include <assert.h>
#include <stdint.h>
#include "avr_spi.h"
#include "control.h"
#include "chipsel.h"
#include "dma.h"
#include "mcp23s17.h"

static uint8_t regs[8][OLATB + 1], opcode, reg, phase;
static unsigned frames, startup_selects;
static bool selected, initializing = true;

#ifdef IOX_SPI_MASKS
static const uint8_t masks[8] = { 0, IOX_SPI_MASKS };
#else
static const uint8_t masks[8] = { 0 };
#endif
static uint8_t tx[16], count, active, last_pin, last_chip;
static unsigned pulses;
static spi_speed_t speed = SPI_FAST, last_speed;

void spi_speed(spi_speed_t s) { speed = s; }
void cs_init(void) {}
void spi_init(void) {}

void cs_activate(chipsel_t device)
{
    if (device == CS_IOX) {
        assert(!selected && speed == SPI_FAST);
        if (active) {
            assert(count > 0);
            active = 0;
        }
        selected = true;
        phase = 0;
        frames++;
    } else {
        assert(device == CS_IDLE && selected && phase >= 3);
        selected = false;
        for (unsigned chip = 1; chip <= 7; chip++) {
            uint8_t low = masks[chip] & ~regs[chip][IODIRB] & ~regs[chip][OLATB];
            if (!low)
                continue;
            if (initializing) {
                startup_selects++;
                continue;
            }
            assert(!active && !(low & (low - 1)));
            active = last_pin = low;
            last_chip = chip;
            count = 0;
            pulses++;
        }
    }
}

uint8_t spi_exchange(uint8_t value)
{
    if (!selected) {
        assert(active && count < sizeof tx);
        last_speed = speed;
        tx[count++] = value;
        return value ^ 0x55;
    }
    if (++phase == 1) {
        opcode = value;
        assert((opcode & 0xf0) == 0x40);
        return 0;
    }
    if (phase == 2) {
        reg = value;
        assert(reg <= OLATB);
        return 0;
    }
    uint8_t chip = (opcode >> 1) & 7;
    if (opcode & 1) {
        for (unsigned i = 0; i < 8; i++)
            assert((regs[i][IOCONA] & (HAEN | BANK)) == HAEN);
        uint8_t result = regs[chip][reg];
        reg ^= 1;  // Paired read with BANK=0 and SEQOP=1.
        return result;
    }
    for (unsigned i = 0; i < 8; i++) {
        uint8_t config = regs[i][IOCONA];
        // Simulate the A2 erratum on chip 4 with HAEN off.
        if (chip != ((config & HAEN) ? i : (i == 4 ? 4 : 0)))
            continue;
        if (config & BANK) {
            assert(initializing && reg == 5 && value == 0);
            regs[i][IOCONA] = 0;
        } else {
            if (reg == IODIRB)
                assert((regs[i][OLATB] & masks[i]) == masks[i]);
            regs[i][reg] = value;
            if (reg == GPIOA || reg == GPIOB)
                regs[i][reg + 2] = value;
        }
    }
    return 0;
}

void test_iox_startup(void)
{
    for (unsigned i = 0; i < 8; i++) {
        regs[i][IOCONA] = (i & 1 ? HAEN : 0) | (i & 2 ? BANK : 0);
        regs[i][OLATB] = 0x09;
        regs[i][GPPUB] = 0xff;
        regs[i][IODIRA] = regs[i][IODIRB] = 0xff;
    }
    iox_init();
    iox0_write(GPINTENB, 0x87);
    iox0_write(GPIOB, 0x40);
    assert(!startup_selects);
#ifdef IOX_SPI_MASKS
    // J11 at VCC, AVR reset while SPI1 was selected. The first ten
    // writes normalize BANK and HAEN. Only the OLATB read may follow.
    unsigned first = masks[1] ? 1 : 7;
    regs[first][OLATB] &= ~0x10;
    regs[first][IOCONA] = HAEN;
#endif
    iox_init();
#ifdef IOX_SPI_MASKS
    assert(startup_selects == 11);
#endif
    iox0_set(GPIOB, 2);
    iox0_write(GPIOA, 0xab);
    assert(regs[0][GPINTENB] == 0x87);
    assert(iox0_read16(GPIOA) == 0x42ab);
    for (unsigned i = 1; i <= 7; i++) {
        assert(regs[i][IOCONA] == (HAEN | SEQOP));
        assert(regs[i][OLATB] == (0x09 | masks[i]));
        assert((regs[i][IODIRB] ^ masks[i]) == 0xff);
        assert((regs[i][GPPUB] ^ masks[i]) == 0xff);
    }
    initializing = false;
}

static void set(uint8_t selector, uint8_t data)
{
    ctrl_sel_write(selector);
    ctrl_dat_write(data);
}

static uint8_t get(uint8_t selector)
{
    ctrl_sel_write(selector);
    return ctrl_dat_read();
}

static void test_selectors(void)
{
    assert(ctrl_sel_read() == 0x20 && ctrl_dat_read() == 1);
    unsigned before = frames;
    for (unsigned s = 0; s < 256; s++) {
        if ((s >= 0x20 && s <= 0x26) || (s >= 0x28 && s <= 0x2d))
            continue;
        ctrl_sel_write(0x23);
        uint8_t data = get(s);
        assert(ctrl_sel_read() == s);
        if (s >= 0x10 && s <= 0x14)
            assert(data == (s == 0x10 ? 50 : 0));
        else if (s >= 0x0b || s == 7)
            assert(data == 0xff);
#ifndef USE_RTC
        else
            assert(data == 0xff);
#endif
        ctrl_dat_write(0x35);
        assert(frames == before && ctrl_sel_read() == s);
    }

    // Invalid targets replace the previous selection and must never alias it.
    for (unsigned target = 0; target < 256; target++) {
        set(0x20, target);
        assert(get(0x20) == target);
        if (target >= 1 && target <= 7)
            continue;
        for (unsigned reg = 0; reg < 6; reg++) {
            set(0x21 + reg, 0x35);
            assert(ctrl_dat_read() == 0xff);
            set(0x28 + reg, 0x35);
            assert(ctrl_dat_read() == 0xff);
        }
        assert(frames == before);
    }
    ctrl_reset();
}

static void test_gpio(void)
{
    const uint8_t gpio[] = { IODIRA, IODIRB, GPIOA, GPIOB, GPPUA, GPPUB };
    for (unsigned chip = 1; chip <= 7; chip++) {
        set(0x20, chip);
        assert(get(0x20) == chip);
        for (unsigned offset = 0; offset < 6; offset++) {
            unsigned before = frames;
            set(0x21 + offset, 0x35);
            assert(opcode == (0x40 | chip << 1) && reg == gpio[offset]);
            uint8_t expected = 0x35;
            if (offset == 1 || offset == 3)
                expected |= masks[chip];
            if (offset == 5)
                expected &= ~masks[chip];
            uint8_t wire = offset < 2 ? ~expected : expected;
            assert(regs[chip][reg] == wire);
            assert(ctrl_dat_read() == expected);
            assert(opcode == (0x41 | chip << 1) && (reg ^ 1) == gpio[offset]);
            assert(frames == before + 2 && !selected);
        }
    }
}

static void test_spi_settings(void)
{
    unsigned before = frames;
    for (unsigned chip = 1; chip <= 7; chip++) {
        set(0x20, chip);
        assert(get(0x28) == 0 && get(0x29) == 0);
        for (unsigned header = 0x2a; header <= 0x2d; header++) {
            set(header, 0x35);
            assert(ctrl_dat_read() == 0xff);
        }
        set(0x28, 0xff);
        set(0x29, 0xf0 + chip);
    }
    for (unsigned chip = 1; chip <= 7; chip++) {
        set(0x20, chip);
        uint8_t pins = (chip & 1) ? masks[chip] : 0;
        assert(get(0x28) == pins);
        assert(get(0x29) == (pins ? 0x10 + chip : 0));
        if (!pins) {
            for (unsigned header = 0x2a; header <= 0x2d; header++) {
                set(header, 0x35);
                assert(ctrl_dat_read() == 0xff);
            }
        }
    }
    assert(frames == before);
    ctrl_reset();
}

#ifdef IOX_SPI_MASKS
static void test_spi(void)
{
    unsigned first = masks[1] ? 1 : 7;
    assert(!pulses);
    set(0x20, first);
    set(0x28, 0x10);
    ctrl_sel_write(0x2a);
    ctrl_dat_write(0x43);
    assert(last_chip == first);
    assert(pulses == 1 && count == 1 && last_pin == 0x10 && last_speed == SPI_SLOW);
    assert(ctrl_dat_read() == (0x43 ^ 0x55) && pulses == 1);
    assert(ctrl_dat_read() == 0xaa && pulses == 2 && tx[0] == 0xff);
    set(0x2b, 0);
    assert(ctrl_dat_read() == 0xff && pulses == 2);

    // One CS pulse around the complete three-byte ADC command.
    set(0x29, 2);
    set(0x2a, 1);
    ctrl_dat_write(0x80);
    assert(!active && pulses == 2);
    ctrl_dat_write(0);
    assert(!active && pulses == 3 && count == 3);
    assert(tx[0] == 1 && tx[1] == 0x80 && tx[2] == 0);
    assert(ctrl_dat_read() == 0x54);
    assert(ctrl_dat_read() == 0xd5);
    assert(ctrl_dat_read() == 0x55 && pulses == 3);

    ctrl_dat_write(7);
    assert(ctrl_dat_read() == (7 ^ 0x55));
    assert(tx[1] == 0xff && tx[2] == 0xff && pulses == 4);
    ctrl_dat_write(8);  // Abandon the unread reply.
    assert(ctrl_dat_read() == (8 ^ 0x55) && pulses == 5);
    ctrl_sel_write(0x2a);
    assert(ctrl_dat_read() == 0xaa && pulses == 6);
    set(0x2a, 1);
    ctrl_sel_write(0x2a);
    assert(ctrl_dat_read() == 0xaa && tx[0] == 0xff && pulses == 7);

    // Reselecting a register cancels a partial transaction.
    set(0x20, first);
    set(0x24, 5);
    assert(ctrl_dat_read() == 0xf5);
    ctrl_sel_write(0x2a);
    assert(ctrl_dat_read() == 0xaa && count == 3 && pulses == 8);

    set(0x28, 0xff);
    set(0x29, 0x1f);
    for (unsigned h = 0; h < 4; h++) {
        ctrl_sel_write(0x2a + h);
        for (unsigned i = 0; i < 16; i++)
            ctrl_dat_write(i);
        assert(last_pin == (0x10 << h) && last_speed == SPI_FAST && count == 16);
        for (unsigned i = 0; i < 16; i++)
            assert(tx[i] == i && ctrl_dat_read() == (i ^ 0x55));
        assert(pulses == 9 + h);
    }

    // Select another chip without inheriting the first chip's settings.
    unsigned other = first == 1 ? 7 : 3;
    set(0x20, other);
    assert(get(0x28) == 0 && get(0x29) == 0);
    set(0x28, 0xff);
    assert(ctrl_dat_read() == masks[other]);
    set(0x2d, 0);
    if (masks[other])
        assert(last_chip == other && last_pin == 0x80 && count == 1 && last_speed == SPI_SLOW);
    unsigned expected = masks[other] ? 13 : 12;
    ctrl_reset();
    assert(ctrl_sel_read() == 0x20 && ctrl_dat_read() == 1);
    set(0x20, other);
    assert(get(0x28) == 0);
    assert(get(0x2d) == 0xff && pulses == expected && !active);
    set(0x20, first);
    assert(get(0x29) == 0);
    set(0x28, 0x10);
    set(0x29, 2);
    set(0x2a, 1);
    set(0x20, other);
    set(0x20, first);
    set(0x2a, 2);
    ctrl_dat_write(3);
    assert(pulses == expected);

    // Monitor GPIOSEL writes bypass the guest selector during a debug stop.
    iox_gpio_write(0x20, other);
    iox_gpio_write(0x20, first);
    ctrl_dat_write(4);
    assert(pulses == expected);
    assert(ctrl_dat_read() == (4 ^ 0x55) && tx[1] == 0xff && tx[2] == 0xff);
    expected++;
    iox_gpio_write(0x20, other);
    iox_gpio_write(0x20, first);
    assert(ctrl_dat_read() == 0xaa && pulses == expected + 1);
    expected++;
    ctrl_reset();
    assert(ctrl_sel_read() == 0x20 && ctrl_dat_read() == 1);
    set(0x20, first);
    assert(get(0x2a) == 0xff && pulses == expected && !active);
    assert(regs[first][OLATB] == 0xf5 && (regs[7][OLATB] & 0x80));
}

static void test_monitor_spi_isolation(void)
{
    unsigned before = pulses;
    unsigned chip = masks[1] ? 1 : 7;
    set(IOX_GPIOSEL, chip);
    set(IOX_SPIEN, 0x30);  // Enable SPI1 and SPI2 for a three-byte transfer.
    set(IOX_SPICFG, 2);
    set(IOX_SPI1, 0x11);

    // Direct monitor writes must not complete the guest command on another header.
    iox_gpio_write(IOX_SPI2, 0x22);
    iox_gpio_write(IOX_SPI2, 0x33);
    assert(pulses == before);
    iox_gpio_write(IOX_SPICFG, 0);
    iox_gpio_write(IOX_SPIEN, 0);
    ctrl_dat_write(0x44);
    assert(pulses == before);
    ctrl_dat_write(0x55);
    assert(pulses == before + 1 && last_chip == chip && last_pin == 0x10);
    assert(count == 3 && tx[0] == 0x11 && tx[1] == 0x44 && tx[2] == 0x55);

    // Direct reads must not consume the queued reply or start a new transfer.
    for (unsigned s = IOX_SPIEN; s <= IOX_SPI4; s++)
        assert(iox_gpio_read(s) == 0xff);
    for (unsigned i = 0; i < 3; i++)
        assert(ctrl_dat_read() == (tx[i] ^ 0x55));
    assert(pulses == before + 1);
    ctrl_reset();
}
#endif

void test_iox(void)
{
    test_selectors();
    test_gpio();
    test_spi_settings();
#ifdef IOX_SPI_MASKS
    test_spi();
    test_monitor_spi_isolation();
#endif
}
