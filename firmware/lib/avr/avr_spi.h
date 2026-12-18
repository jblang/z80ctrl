/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2023 J.B. Langston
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
 * @file avr_spi.h
 * @ingroup peripherals
 * @brief SPI host interface.
 *
 * The AVR128DB64 uses SPI0 with MOSI on PA4, MISO on PA5 and SCK on PA6.
 * The board's chip selects are controlled separately by chipsel.c. Select
 * the device's clock settings while idle, then keep its select asserted
 * through the entire blocking exchange.
 */

#ifndef AVR_SPI_H
/** @brief Include guard for SPI host operations. */
#define AVR_SPI_H

#include <stdint.h>

/** @brief Fixed SPI prescaler choices. */
typedef enum {
    SPI_SLOW, /**< F_CPU divided by 128 on classic AVR or 64 on DB. */
    SPI_FAST  /**< F_CPU divided by 4 on classic AVR or 2 on DB. */
} spi_speed_t;

/** @brief Clock idle polarity in the high bit and sampling phase in the low bit. */
typedef enum {
    SPI_MODE0 = 0, /**< Idle low, sample on the leading edge. */
    SPI_MODE1 = 1, /**< Idle low, sample on the trailing edge. */
    SPI_MODE2 = 2, /**< Idle high, sample on the leading edge. */
    SPI_MODE3 = 3 /**< Idle high, sample on the trailing edge. */
} spi_mode_t;

/** @brief Sampling phase without changing idle polarity. */
typedef enum {
    SPI_PHASE0, /**< Sample on the leading clock edge. */
    SPI_PHASE1  /**< Sample on the trailing clock edge. */
} spi_phase_t;

/** Configure the SPI pins and start the host in fast mode at CPOL=CPHA=0.
 * Initialize chip selects with cs_init() and use cs_activate() to select a device.
 */
void spi_init(void);
/** Select a fixed prescaler relative to F_CPU.
 * @param speed SPI_SLOW or SPI_FAST. The classic divisors are 128 and 4
 * respectively. The DB divisors are 64 and 2.
 */
void spi_speed(spi_speed_t speed);
/** Set clock polarity and phase.
 * @param mode SPI_MODE0 through SPI_MODE3.
 */
void spi_mode(spi_mode_t mode);
/** Change CPHA while preserving CPOL.
 * @param phase SPI_PHASE0 or SPI_PHASE1.
 */
void spi_phase(spi_phase_t phase);

/** @brief Transmit one byte MSB-first and wait for the response.
 * @param value Transmit byte.
 * @return Received byte from the simultaneous exchange.
 */
uint8_t spi_exchange(uint8_t value);
/** @brief Send a byte buffer and wait for each byte to complete.
 * @param buf Input buffer with at least len bytes.
 * @param len Number of bytes to send. Zero and odd lengths are supported.
 */
void spi_send_buf(const uint8_t *buf, uint16_t len);
/** @brief Clock FFh bytes out and save the corresponding received data.
 * @param[out] buf Destination with space for len bytes.
 * @param len Number of bytes to receive. Zero and odd lengths are supported.
 */
void spi_receive_buf(uint8_t *buf, uint16_t len);

/** @brief Borrow the pins for the DS1302's bidirectional data protocol.
 * Starts with SCK low, MOSI high, and the SPI peripheral disabled. Device selection is
 * controlled by the caller.
 */
void miso_multiplex_begin(void);
/** @brief Release MISO as an input and restore hardware SPI operation.
 */
void miso_multiplex_end(void);
/** @brief Sample one byte through the multiplexed MISO line, LSB-first.
 * @return Byte assembled from eight clocked input bits.
 */
uint8_t miso_multiplex_in(void);
/** @brief Drive one byte on MISO and release it after the last bit.
 * @param value Byte to shift out LSB-first.
 */
void miso_multiplex_out(uint8_t value);

#endif
