/* Exercise GPIO ports, SPI DMA and the MCP23S17 together at the SPI wire boundary. */
#include <assert.h>
#include <stdint.h>
#include "emulation_config.h"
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
static uint8_t tx[DMA_SPI_MAX_LEN], active, last_pin, last_chip;
static unsigned count, pulses;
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
    if (phase == 4 && !(regs[chip][IOCONA] & BANK))
        reg ^= 1;  // Paired write with BANK=0 and SEQOP=1.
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
    assert(iox0_read16(GPIOB) == 0xab42);
    unsigned before = frames;
    iox0_write(GPIOA, 0xab);
    iox0_set(GPIOB, 2);
    iox0_clear(GPIOB, 1);
    assert(frames == before);
    iox0_write(GPIOA, 0xac);
    assert(frames == before + 1 && regs[0][GPIOA] == 0xac);
    iox0_write16(GPIOA, 0x12, 0x34);
    assert(frames == before + 2 && regs[0][GPIOA] == 0x12 && regs[0][GPIOB] == 0x34);
    iox0_write16(GPIOA, 0x12, 0x34);
    assert(frames == before + 2);
    iox0_write_clear16(GPIOB, 0x56, 0x02);
    assert(frames == before + 3 && regs[0][GPIOB] == 0x56 && regs[0][GPIOA] == 0x10);
    iox0_set_write16(GPIOA, 0x01, 0x42);
    assert(frames == before + 4 && regs[0][GPIOA] == 0x11 && regs[0][GPIOB] == 0x42);
    iox0_write_clear16(GPIOB, 0x42, 0x02);
    assert(frames == before + 4);
    iox0_write16(GPIOA, 0xab, 0x42);
    assert(frames == before + 5);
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
        if (s >= 0x20 && s <= 0x26)
            continue;
        ctrl_sel_write(0x23);
        uint8_t data = get(s);
        assert(ctrl_sel_read() == s);
        if (s >= 0x10 && s <= 0x14)
            assert(data == (s == 0x10 ? 50 : 0));
        else if (s >= 0x0b || s == 7)
            assert(data == 0xff);
#if !FEAT_RTC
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

void test_iox(void)
{
    test_selectors();
    test_gpio();
    ctrl_reset();
    assert(ctrl_sel_read() == 0x20 && ctrl_dat_read() == 1);
}

unsigned iox_frames(void)
{
    return frames;
}

void check_spi_exchange(const dma_spi_mailbox_t* mb, const uint8_t* sent)
{
    static unsigned expected;
    assert(pulses == ++expected && !active && !selected && speed == SPI_FAST);
    assert(last_chip == mb->chip && last_pin == (0x10 << (mb->header - 1)));
    assert(last_speed == (mb->flags ? SPI_FAST : SPI_SLOW));
    assert(count == (mb->len ? mb->len : 256));
    for (unsigned i = 0; i < count; i++)
        assert(tx[i] == sent[i]);
    // Preserve the other outputs and return every reserved pin to idle.
    assert(regs[last_chip][OLATB] == (0x09 | masks[last_chip]));
}
