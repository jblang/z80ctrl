/* Exercise GPIO ports and the MCP23S17 at the SPI wire boundary. */
#include <assert.h>
#include <stdint.h>
#include "avr_spi.h"
#include "control.h"
#include "io.h"
#include "memory.h"
#include <string.h>
#include "iox.h"
#include "chipsel.h"
#include "mcp23s17.h"

static uint8_t regs[8][OLATB + 1], opcode, reg, phase;
static unsigned frames, startup_selects;
static bool selected, initializing = true;

#ifdef IOX_SPI_MASKS
static const uint8_t masks[8] = { 0, IOX_SPI_MASKS };
#else
static const uint8_t masks[8] = { 0 };
#endif
static uint8_t tx[256], active, last_pin, last_chip;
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
        uint8_t result = regs[chip][chip && reg == GPIOA ? OLATA : chip && reg == GPIOB ? OLATB : reg];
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
    control_sel_write(selector);
    control_dat_write(data);
}

static uint8_t get(uint8_t selector)
{
    control_sel_write(selector);
    return control_dat_read();
}

static void test_gpio(void)
{
    const uint8_t regs_read[] = { IODIRA, GPIOA, GPPUA, IPOLA };
    for (uint8_t chip = 1; chip <= 7; chip++) {
        for (uint8_t bank = 0; bank < 2; bank++) {
            for (uint8_t offset = 0; offset < 4; offset++) {
                uint8_t cmd = 0x80 + 8 * chip + 4 * bank + offset;
                uint8_t target = regs_read[offset] + bank;
                uint8_t expected = 0x35;
                if (bank) {
                    if (offset < 2)
                        expected |= masks[chip];
                    else
                        expected &= ~masks[chip];
                }
                unsigned before = frames;
                set(cmd, 0x35);
                assert(control_sel_read() == 0);
                assert(opcode == (0x40 | chip << 1));
                uint8_t wire = offset == 0 ? ~expected : expected;
                assert(regs[chip][offset == 1 ? OLATA + bank : target] == wire);
                assert(get(cmd) == expected);
                assert(control_sel_read() == 0 && control_dat_read() == 255);
                assert(frames == before + 2 && !selected);
            }
        }
    }
}

static void test_spi(void)
{
    uint8_t data[4] = { 0xc1, 1, 0, 0 };
    unsigned before = pulses;
    assert(iox_spi_transfer(data) == 2 && pulses == before);
    data[0] = 2;
    assert(iox_spi_transfer(data) == 2 && pulses == before);
    data[0] = 1;
    data[1] = 0;
    data[2] = data[3] = 255;
    assert(iox_spi_transfer(data) == 2 && pulses == before);

    uint8_t chip = 1;
    while (chip <= 7 && !masks[chip])
        chip += 2;
    data[1] = 1;
    data[2] = data[3] = 0;
    if (chip > 7) {
        assert(iox_spi_transfer(data) == 4 && pulses == before);
        return;
    }
    uint8_t pin = 0;
    while (!(masks[chip] & (0x10 << pin)))
        pin++;
    uint8_t buffer[256];
    memset(buffer, 0xa5, sizeof buffer);
    const uint16_t lengths[] = {1, 255, 256};
    for (unsigned rate = 0; rate < 2; rate++) {
        for (unsigned i = 0; i < 3; i++) {
            uint16_t len = lengths[i];
            uint16_t addr = 0x10000UL - len;
            mem_write16(addr, buffer, len);
            data[0] = chip | (pin << 3) | (rate << 5);
            data[1] = len;
            data[2] = addr;
            data[3] = addr >> 8;
            assert(iox_spi_transfer(data) == 0);
            assert(pulses == ++before && count == len);
            assert(last_chip == chip && last_pin == (0x10 << pin));
            assert(last_speed == (rate ? SPI_FAST : SPI_SLOW));
            assert(!active && speed == SPI_FAST);
            for (unsigned j = 0; j < len; j++)
                assert(tx[j] == 0xa5);
            uint8_t result[256];
            mem_read16(addr, result, len);
            for (unsigned j = 0; j < len; j++)
                assert(result[j] == (0xa5 ^ 0x55));
        }
    }
}

void test_iox(void)
{
    unsigned before = frames;
    for (unsigned cmd = 0x80; cmd < 0x88; cmd++) {
        set(cmd, 0x35);
        assert(control_dat_read() == 255 && !control_sel_read());
        assert(frames == before);
    }
    test_gpio();
    test_spi();
    control_reset();
    assert(control_sel_read() == 0);
}

unsigned iox_frames(void)
{
    return frames;
}
