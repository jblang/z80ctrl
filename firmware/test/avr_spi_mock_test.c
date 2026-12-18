/* Host register mock for the actual SPI implementation. Run with
 * clang -std=c11 -O1 -g -fsanitize=address,undefined -D__AVR_ARCH__=5 \
 *   -D__AVR_ATmega1284P__ \
 *   -Itest/avr_spi_mock -Ilib/avr test/avr_spi_mock_test.c \
 *   -o /tmp/avr-spi-test && /tmp/avr-spi-test
 * and repeat with -D__AVR_ARCH__=104 -D__AVR_AVR128DB64__ for DB.
 */
#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include <avr/io.h>

#define AVR_GPIO_H
#define GPIO_PIN0 0x01
#define GPIO_PIN1 0x02
#define GPIO_PIN2 0x04
#define GPIO_PIN3 0x08
#define GPIO_PIN4 0x10
#define GPIO_PIN5 0x20
#define GPIO_PIN6 0x40
#define GPIO_PIN7 0x80

#if __AVR_ARCH__ < 100
volatile uint8_t SPCR, SPSR, SPDR, PORTB, PINB, DDRB;
#define GPIO_OUTPUT(P, V) (DDRB |= (V))
#define GPIO_INPUT(P, V) (DDRB &= ~(V))
#define GPIO_PULLUP_ON(P, V) (PORTB |= (V))
#define GPIO_SET(P, V) (PORTB |= (V))
#define GPIO_CLEAR(P, V) (PORTB &= ~(V))
#define GPIO_READ(P) PINB
#define GPIO_LATCH_READ(P) PORTB
#define GPIO_WRITE(P, V) (PORTB = (V))
#else
spi_mock_t SPI0;
static uint8_t port_a_out, port_d_out, port_a_dir, port_d_dir;
static uint8_t port_a_in;
static void set_A(uint8_t mask) { port_a_out |= mask; }
static void set_D(uint8_t mask) { port_d_out |= mask; }
static void clear_A(uint8_t mask) {
    assert((port_a_out & 0x80) && ((port_d_out & 0xc0) == 0xc0));
    port_a_out &= ~mask;
}
static void clear_D(uint8_t mask) {
    assert((port_a_out & 0x80) && ((port_d_out & 0xc0) == 0xc0));
    port_d_out &= ~mask;
}
static void output_A(uint8_t mask) { port_a_dir |= mask; }
static void output_D(uint8_t mask) { port_d_dir |= mask; }
static void input_A(uint8_t mask) { port_a_dir &= ~mask; }
static void pullup_A(uint8_t mask) { (void)mask; }
#define GPIO_OUTPUT(P, V) output_##P(V)
#define GPIO_INPUT(P, V) input_##P(V)
#define GPIO_PULLUP_ON(P, V) pullup_##P(V)
#define GPIO_SET(P, V) set_##P(V)
#define GPIO_CLEAR(P, V) clear_##P(V)
#define GPIO_READ(P) port_a_in
#endif

#include "../lib/avr/avr_spi.c"
#include "../lib/peripherals/chipsel.c"

static void check_buffers(void)
{
    const uint16_t lengths[] = {0, 1, 2, 3, 16, 512};
    for (size_t i = 0; i < sizeof(lengths) / sizeof(lengths[0]); ++i) {
        uint8_t buf[514] = {0};
        buf[0] = 0x42;
        buf[513] = 0x24;
        uint16_t n = lengths[i];
        spi_receive_buf(buf + 1, n);
        assert(buf[0] == 0x42 && buf[513] == 0x24);
        for (uint16_t j = 0; j < n; ++j)
            assert(buf[j + 1] == 0xff);
        for (uint16_t j = 0; j < n; ++j)
            buf[j + 1] = (uint8_t)(j + 1);
        SPI_DATA = 0;
        spi_send_buf(buf + 1, n);
        assert(buf[0] == 0x42 && buf[513] == 0x24);
        if (n > 0)
            assert(SPI_DATA == buf[n]);
    }
    spi_receive_buf(NULL, 0);
    spi_send_buf(NULL, 0);
}

int main(void)
{
#if __AVR_ARCH__ < 100
    SPSR = (1 << SPIF);
    PORTB = 0xa7;
    PINB = 0;
    cs_activate(CS_MMC);
    assert(PORTB == 0xaf); /* PB outputs/pull-ups follow the latch, not PINB. */
    cs_activate(CS_RTC);
    assert(PORTB == 0xb7);
    cs_init();
    assert(SPCR == 0 && SPSR == (1 << SPIF));
    assert((DDRB & 0x18) == 0x18 && (PORTB & 0x18) == 0x18);
    spi_init();
    assert((PORTB & 0x18) == 0x18 && (DDRB & 0x18) == 0x18);
    assert((SPCR & ((1 << SPE) | (1 << MSTR))) == ((1 << SPE) | (1 << MSTR)));
    assert((SPSR & (1 << SPI2X)) != 0);
    spi_speed(SPI_SLOW);
    assert((SPCR & 3) == 3 && (SPSR & (1 << SPI2X)) == 0);
    spi_speed(SPI_FAST);
    assert((SPCR & 3) == 0 && (SPSR & (1 << SPI2X)) != 0);
    for (int mode = 0; mode < 4; ++mode) {
        spi_mode((spi_mode_t)mode);
        assert(!!(SPCR & (1 << CPOL)) == !!(mode & 2));
        assert(!!(SPCR & (1 << CPHA)) == !!(mode & 1));
    }
    spi_phase(SPI_PHASE0);
    assert((SPCR & (1 << CPOL)) && !(SPCR & (1 << CPHA)));
#else
    SPI0.INTFLAGS = SPI_IF_bm;
    cs_init();
    assert(SPI0.CTRLA == 0 && SPI0.CTRLB == 0 && SPI0.INTCTRL == 0);
    assert((port_a_out & 0x80) && (port_d_out & 0xc0) == 0xc0);
    assert((port_a_dir & 0x80) && (port_d_dir & 0xc0) == 0xc0);
    spi_init();
    assert(SPI0.CTRLB == SPI_SSD_bm && SPI0.INTCTRL == 0);
    assert(SPI0.CTRLA == (SPI_MASTER_bm | SPI_ENABLE_bm | SPI_CLK2X_bm));
    assert((port_a_dir & 0xd0) == 0xd0 && (port_d_dir & 0xc0) == 0xc0);
    cs_activate(CS_IOX);
    assert(!(port_d_out & 0x80) && (port_d_out & 0x40) && (port_a_out & 0x80));
    cs_activate(CS_MMC);
    assert((port_d_out & 0xc0) == 0xc0 && !(port_a_out & 0x80));
    cs_activate(CS_RTC);
    assert((port_d_out & 0x80) && !(port_d_out & 0x40) && (port_a_out & 0x80));
    cs_activate(CS_IDLE);
    assert((port_d_out & 0xc0) == 0xc0 && (port_a_out & 0x80));
    spi_speed(SPI_SLOW);
    assert((SPI0.CTRLA & (SPI_PRESC_gm | SPI_CLK2X_bm)) ==
           (SPI_PRESC_DIV128_gc | SPI_CLK2X_bm));
    spi_speed(SPI_FAST);
    assert((SPI0.CTRLA & (SPI_PRESC_gm | SPI_CLK2X_bm)) == SPI_CLK2X_bm);
    for (int mode = 0; mode < 4; ++mode) {
        spi_mode((spi_mode_t)mode);
        assert((SPI0.CTRLB & SPI_MODE_gm) == mode);
    }
    spi_phase(SPI_PHASE0);
    assert((SPI0.CTRLB & SPI_MODE_gm) == 2);
#endif
    check_buffers();
    return 0;
}
