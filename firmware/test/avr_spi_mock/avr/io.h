#ifndef AVR_SPI_TEST_IO_H
#define AVR_SPI_TEST_IO_H

#include <stdint.h>

#if __AVR_ARCH__ < 100
extern volatile uint8_t SPCR, SPSR, SPDR, PORTB, PINB, DDRB;
#define SPE 6
#define MSTR 4
#define SPIF 7
#define SPI2X 0
#define SPR1 1
#define SPR0 0
#define CPOL 3
#define CPHA 2
#else
typedef struct {
    volatile uint8_t CTRLA, CTRLB, INTCTRL, INTFLAGS, DATA;
} spi_mock_t;
extern spi_mock_t SPI0;
#define SPI_ENABLE_bm 0x01
#define SPI_MASTER_bm 0x20
#define SPI_CLK2X_bm 0x10
#define SPI_PRESC_gm 0x06
#define SPI_PRESC_DIV4_gc 0x00
#define SPI_PRESC_DIV128_gc 0x06
#define SPI_MODE_gm 0x03
#define SPI_MODE0_bm 0x01
#define SPI_SSD_bm 0x04
#define SPI_IF_bm 0x80
#endif

#endif
