/* Exercise the channel and MCP23S17 together at the SPI wire boundary. */
#include <assert.h>
#include <stdint.h>
#include "avr_spi.h"
#include "channel.h"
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
static uint8_t tx[16], count, active, last_pin;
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
    regs[1][OLATB] &= ~0x10;
    regs[1][IOCONA] = HAEN;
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

static void test_selectors(void)
{
    const uint8_t gpio[] = { IODIRA, IODIRB, GPIOA, GPIOB, GPPUA, GPPUB };
    for (unsigned s = 0; s < 256; s++) {
        uint8_t chip = s >> 4, offset = s & 15;
        channel_ctl2_write(0x12);
        unsigned before = frames;
        channel_ctl2_write(s);
        assert(channel_ctl2_read() == s);
        if (chip == 0) {
            // Neither RTC nor timer selectors may reach the onboard MCP.
            uint8_t data = channel_dat2_read();
            if (offset >= 0x0b)
                assert(data == (offset == 0x0b ? 50 : 0));
#ifndef USE_RTC
            else
                assert(data == 0xff);
#endif
            channel_dat2_write(0x35);
            assert(frames == before && channel_ctl2_read() == s);
            continue;
        }
        if (chip >= 1 && chip <= 7 && offset < 6) {
            channel_dat2_write(0x35);
            assert(opcode == (0x40 | chip << 1) && reg == gpio[offset]);
            uint8_t expected = 0x35;
            if (offset == 1 || offset == 3)
                expected |= masks[chip];
            if (offset == 5)
                expected &= ~masks[chip];
            uint8_t wire = offset < 2 ? ~expected : expected;
            assert(regs[chip][reg] == wire);
            assert(channel_dat2_read() == expected);
            assert(opcode == (0x41 | chip << 1) && (reg ^ 1) == gpio[offset]);
            assert(frames == before + 2);
        } else if (chip >= 1 && chip <= 7 && (offset == 6 || offset == 7)) {
            assert(channel_dat2_read() == 0);
            channel_dat2_write(0xff);
            uint8_t config = masks[chip] ? 0x1f : 0;
            assert(channel_dat2_read() == (offset == 6 ? masks[chip] : config));
            channel_dat2_write(0);
            assert(frames == before);
        } else {
            channel_dat2_write(0x35);
            assert(channel_dat2_read() == 0xff);
            assert(frames == before);
        }
        assert(channel_ctl2_read() == s && !selected);
    }
}

#ifdef IOX_SPI_MASKS
static void set(uint8_t selector, uint8_t data)
{
    channel_ctl2_write(selector);
    channel_dat2_write(data);
}

static void test_spi(void)
{
    assert(!pulses);
    set(0x16, 0x10);
    channel_ctl2_write(0x18);
    channel_dat2_write(0x43);
    assert(pulses == 1 && count == 1 && last_pin == 0x10 && last_speed == SPI_SLOW);
    assert(channel_dat2_read() == (0x43 ^ 0x55) && pulses == 1);
    assert(channel_dat2_read() == 0xaa && pulses == 2 && tx[0] == 0xff);
    set(0x19, 0);
    assert(channel_dat2_read() == 0xff && pulses == 2);

    // One CS pulse around the complete three-byte ADC command.
    set(0x17, 2);
    set(0x18, 1);
    channel_dat2_write(0x80);
    assert(!active && pulses == 2);
    channel_dat2_write(0);
    assert(!active && pulses == 3 && count == 3);
    assert(tx[0] == 1 && tx[1] == 0x80 && tx[2] == 0);
    assert(channel_dat2_read() == 0x54);
    assert(channel_dat2_read() == 0xd5);
    assert(channel_dat2_read() == 0x55 && pulses == 3);

    channel_dat2_write(7);
    assert(channel_dat2_read() == (7 ^ 0x55));
    assert(tx[1] == 0xff && tx[2] == 0xff && pulses == 4);
    channel_dat2_write(8);  // Abandon the unread reply.
    assert(channel_dat2_read() == (8 ^ 0x55) && pulses == 5);
    channel_ctl2_write(0x18);
    assert(channel_dat2_read() == 0xaa && pulses == 6);
    set(0x18, 1);
    channel_ctl2_write(0x18);
    assert(channel_dat2_read() == 0xaa && tx[0] == 0xff && pulses == 7);

    // A competing channel may still use GPIO. Rejected bindings leave ownership intact.
    channel_mailbox_t mb = { .chan = 3, .type = CHANNEL_IOX, .reg = 0x18,
                             .ctrl_port = 0xff, .data_port = 0xff };
    channel_cfg(&mb);
    assert(mb.status == DMA_ST_OK && channel_dat3_read() == 0xff);
    channel_dat3_write(0);
    channel_ctl3_write(0x16);
    assert(channel_dat3_read() == 0xff);
    channel_ctl3_write(0x17);
    assert(channel_dat3_read() == 0xff);
    channel_dat3_write(0);
    channel_ctl3_write(0x13);
    channel_dat3_write(5);
    assert(channel_dat3_read() == 0xf5 && pulses == 7);
    mb.chan = 2;
    mb.unit = 1;
    channel_cfg(&mb);
    assert(mb.status == DMA_ST_RANGE);
    assert(channel_dat2_read() == 0xaa && channel_dat2_read() == 0xaa && pulses == 7);
    channel_ctl3_write(0x17);
    assert(channel_dat3_read() == 2);
    channel_dat2_write(1);
    channel_dat3_write(0);
    mb.unit = 0;
    channel_cfg(&mb);
    assert(mb.status == DMA_ST_OK && channel_dat3_read() == 2);
    channel_ctl3_write(0x18);
    assert(channel_dat3_read() == 0xaa && count == 3 && pulses == 8);
    assert(regs[1][OLATB] == 0xf5);
    channel_ctl3_write(0x17);

    set(0x16, 0xff);
    set(0x17, 0x1f);
    for (unsigned h = 0; h < 4; h++) {
        channel_ctl2_write(0x18 + h);
        for (unsigned i = 0; i < 16; i++)
            channel_dat2_write(i);
        assert(last_pin == (0x10 << h) && last_speed == SPI_FAST && count == 16);
        for (unsigned i = 0; i < 16; i++)
            assert(tx[i] == i && channel_dat2_read() == (i ^ 0x55));
        assert(pulses == 9 + h);
    }
    set(0x76, 0xff);
    assert(channel_dat2_read() == 0x80);
    set(0x7b, 0);
    assert(count == 1 && last_speed == SPI_SLOW);
    channel_reset();
    channel_ctl2_write(0x17);
    assert(channel_dat2_read() == 0);
    channel_ctl2_write(0x76);
    assert(channel_dat2_read() == 0);
    channel_ctl2_write(0x7b);
    assert(channel_dat2_read() == 0xff && pulses == 13 && !active);
    set(0x16, 0x10);
    set(0x17, 2);
    set(0x18, 1);
    channel_iox_reset();
    assert(channel_dat2_read() == 0xff && pulses == 13 && !active);
    assert(regs[1][OLATB] == 0xf5 && (regs[7][OLATB] & 0x80));
}
#endif

void test_iox(void)
{
    test_selectors();
#ifdef IOX_SPI_MASKS
    test_spi();
#endif
}
