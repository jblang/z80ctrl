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
 * @file
 * @ingroup bus
 * @brief Low-level control of the Z80 bus.
 *
 * Use bus_request() before driving an address, data, or request strobe as
 * bus master. Use bus_release() to let the Z80 resume. The board revision
 * selects the wiring in @ref bus_rev34.h or @ref bus_rev56.h. GET_* macros
 * read live pins. *_STATUS macros use a local bus_stat named status.
 * Active-low signals read as zero when asserted.
 */

#ifndef HARDWARE_BUS_H
/** @brief Include guard for the common classic bus interface. */
#define HARDWARE_BUS_H

#include <avr/io.h>

#include "avr_gpio.h"
#include "mcp23s17.h"

#if (BOARD_REV == 3 || BOARD_REV == 4)
#include "bus_rev34.h"
#elif (BOARD_REV == 5 || BOARD_REV == 6)
#include "bus_rev56.h"
#else
#error "Unsupported board revision. Set BOARD_REV in firmware/avr.ini or your PlatformIO build flags."
#endif

/* Address Bus */

/** @brief AVR port connected to address lines A0 through A7. */
#define ADDRLO_GPIO_PORT A
/** @brief Release the low address lines for another bus master. */
#define ADDRLO_INPUT GPIO_INPUT(ADDRLO_GPIO_PORT, GPIO_ALL)
/** @brief Drive the low address lines from the AVR latch. */
#define ADDRLO_OUTPUT GPIO_OUTPUT(ADDRLO_GPIO_PORT, GPIO_ALL)
/** @brief Sample address lines A0 through A7. */
#define ADDRLO_READ GPIO_READ(ADDRLO_GPIO_PORT)
/** @brief Set the AVR output latch for address lines A0 through A7 to V. */
#define ADDRLO_WRITE(V) GPIO_WRITE(ADDRLO_GPIO_PORT, (V))

/** @brief Release the high address lines by making the expander port inputs. */
#define ADDRHI_INPUT iox0_write(IOX_IODIR(ADDRHI_PORT), 0xFF)
/** @brief Drive the high address lines from the expander. */
#define ADDRHI_OUTPUT iox0_write(IOX_IODIR(ADDRHI_PORT), 0x00)
/** @brief Sample address lines A8 through A15 from the expander. */
#define ADDRHI_READ iox0_read(IOX_GPIO(ADDRHI_PORT))
/** @brief Set the expander output latch for A8 through A15 to the supplied byte. */
#define ADDRHI_WRITE(addr) iox0_write(IOX_GPIO(ADDRHI_PORT), (addr))

/** @brief Release both bytes of the address bus. */
#define ADDR_INPUT    \
    do {              \
        ADDRLO_INPUT; \
        ADDRHI_INPUT; \
    } while (0)
/** @brief Enable both bytes of the address bus as outputs. */
#define ADDR_OUTPUT    \
    do {               \
        ADDRLO_OUTPUT; \
        ADDRHI_OUTPUT; \
    } while (0)
/** @brief Sample and assemble the full 16-bit address. */
#define ADDR_READ (ADDRLO_READ | (ADDRHI_READ << 8))
/** @brief Set both address latches from a 16-bit address. Pass an expression without side effects. */
#define ADDR_WRITE(addr) (ADDRLO_WRITE((addr) & 0xFF), ADDRHI_WRITE((addr) >> 8))

/* Data Bus */

/** @brief AVR port connected to data lines D0 through D7. */
#define DATA_GPIO_PORT C
/** @brief Release the data lines to read the current bus driver. */
#define DATA_INPUT GPIO_INPUT(DATA_GPIO_PORT, GPIO_ALL)
/** @brief Enable the AVR to drive the data lines from its latch. */
#define DATA_OUTPUT GPIO_OUTPUT(DATA_GPIO_PORT, GPIO_ALL)
/** @brief Sample all eight data lines. */
#define DATA_READ GPIO_READ(DATA_GPIO_PORT)
/** @brief Set the data output latch to V. In input mode, high bits enable pull-ups. */
#define DATA_WRITE(V) GPIO_WRITE(DATA_GPIO_PORT, (V))

/* First group of control signals */

/** @brief AVR port carrying the low four bits of the sampled control flags. */
#define CTRL1_GPIO_PORT B
/** @brief Configure pins in mask V as inputs on the AVR CTRL1 port. */
#define CTRL1_INPUT(V) GPIO_INPUT(CTRL1_GPIO_PORT, (V))
/** @brief Configure pins in mask V as outputs on the AVR CTRL1 port. */
#define CTRL1_OUTPUT(V) GPIO_OUTPUT(CTRL1_GPIO_PORT, (V))
/** @brief Sample the port on the AVR CTRL1 port. */
#define CTRL1_READ GPIO_READ(CTRL1_GPIO_PORT)
/** @brief Set the output latch bits in mask V on the AVR CTRL1 port. */
#define CTRL1_SET(V) GPIO_SET(CTRL1_GPIO_PORT, (V))
/** @brief Clear the output latch bits in mask V on the AVR CTRL1 port. */
#define CTRL1_CLEAR(V) GPIO_CLEAR(CTRL1_GPIO_PORT, (V))

/** @brief /BUSREQ bit mask in flags. */
#define BUSRQ (1 << 0)

/** @brief Read the live /BUSREQ level. */
#define GET_BUSRQ (CTRL1_READ & BUSRQ)
/** @brief Read the /BUSREQ level from the flags field of status. */
#define BUSRQ_STATUS (status.flags & BUSRQ)
/** @brief Drive /BUSREQ high, deasserting the signal. */
#define BUSRQ_HI CTRL1_SET(BUSRQ)
/** @brief Drive /BUSREQ low, asserting the signal. */
#define BUSRQ_LO CTRL1_CLEAR(BUSRQ)

/** @brief Bits contributed by the first AVR port to bus_stat.flags. */
#define CTRL1_MASK 0x0F
/** @brief Configure /BUSREQ as an AVR output. */
#define CTRL1_OUTPUT_INIT CTRL1_OUTPUT(BUSRQ)

/* Second group of control signals */

/** @brief AVR port carrying the high four bits of the sampled control flags. */
#define CTRL2_GPIO_PORT D
/** @brief Configure pins in mask V as inputs on the AVR CTRL2 port. */
#define CTRL2_INPUT(V) GPIO_INPUT(CTRL2_GPIO_PORT, (V))
/** @brief Configure pins in mask V as outputs on the AVR CTRL2 port. */
#define CTRL2_OUTPUT(V) GPIO_OUTPUT(CTRL2_GPIO_PORT, (V))
/** @brief Sample the port on the AVR CTRL2 port. */
#define CTRL2_READ GPIO_READ(CTRL2_GPIO_PORT)
/** @brief Set the output latch bits in mask V on the AVR CTRL2 port. */
#define CTRL2_SET(V) GPIO_SET(CTRL2_GPIO_PORT, (V))
/** @brief Clear the output latch bits in mask V on the AVR CTRL2 port. */
#define CTRL2_CLEAR(V) GPIO_CLEAR(CTRL2_GPIO_PORT, (V))
/** @brief Toggle the output latch bits in mask V on the AVR CTRL2 port. */
#define CTRL2_TOGGLE(V) GPIO_TOGGLE(CTRL2_GPIO_PORT, (V))

/** @brief /RD bit mask in flags. */
#define RD (1 << 4)
/** @brief /WR bit mask in flags. */
#define WR (1 << 5)
/** @brief CLK bit mask in flags. */
#define CLK (1 << 6)
/** @brief /BUSACK bit mask in flags. */
#define BUSACK (1 << 7)

/** @brief Read the live /RD level. */
#define GET_RD (CTRL2_READ & RD)
/** @brief Read the /RD level from the flags field of status. */
#define RD_STATUS (status.flags & RD)
/** @brief Drive /RD high, deasserting the signal. */
#define RD_HI CTRL2_SET(RD)
/** @brief Drive /RD low, asserting the signal. */
#define RD_LO CTRL2_CLEAR(RD)

/** @brief Read the live /WR level. */
#define GET_WR (CTRL2_READ & WR)
/** @brief Read the /WR level from the flags field of status. */
#define WR_STATUS (status.flags & WR)
/** @brief Drive /WR high, deasserting the signal. */
#define WR_HI CTRL2_SET(WR)
/** @brief Drive /WR low, asserting the signal. */
#define WR_LO CTRL2_CLEAR(WR)

/** @brief Release both /RD and /WR to the Z80. */
#define RDWR_INPUT CTRL2_INPUT(RD | WR)
/** @brief Enable AVR drivers for both /RD and /WR. */
#define RDWR_OUTPUT CTRL2_OUTPUT(RD | WR)
/** @brief Drive /RD and /WR high, deasserting both. */
#define RDWR_HI CTRL2_SET((RD | WR))

/** @brief Read the live CLK level. */
#define GET_CLK (CTRL2_READ & CLK)
/** @brief Read the CLK level from the flags field of status. */
#define CLK_STATUS (status.flags & CLK)
/** @brief Drive CLK high. */
#define CLK_HI CTRL2_SET(CLK)
/** @brief Drive CLK low. */
#define CLK_LO CTRL2_CLEAR(CLK)
/** @brief Invert the Z80 clock output latch by one edge. */
#define CLK_TOGGLE CTRL2_TOGGLE(CLK)

/** @brief Read the live /BUSACK level. */
#define GET_BUSACK (CTRL2_READ & BUSACK)
/** @brief Read the /BUSACK level from the flags field of status. */
#define BUSACK_STATUS (status.flags & BUSACK)

/** @brief Bits contributed by the second AVR port to bus_stat.flags. */
#define CTRL2_MASK 0xF0
/** @brief Configure the Z80 clock pin as an AVR output. */
#define CTRL2_OUTPUT_INIT CTRL2_OUTPUT(CLK)

/* Third group of control signals */

// Convenience macros
/** @brief Release the selected expander signals in mask V. */
#define CTRLX_INPUT(V) iox0_set(IOX_IODIR(CTRLX_PORT), (V))
/** @brief Drive the selected expander signals in mask V from the latch. */
#define CTRLX_OUTPUT(V) iox0_clear(IOX_IODIR(CTRLX_PORT), (V))
/** @brief Read the expander control port into one byte. */
#define CTRLX_READ iox0_read(IOX_GPIO(CTRLX_PORT))
/** @brief Set the selected expander port bits in mask V. */
#define CTRLX_SET(V) iox0_set(IOX_GPIO(CTRLX_PORT), (V))
/** @brief Clear the selected expander port bits in mask V. */
#define CTRLX_CLEAR(V) iox0_clear(IOX_GPIO(CTRLX_PORT), (V))
/** @brief Enable pull-ups on the expander pins in mask V. */
#define CTRLX_PULLUP_ON(V) iox0_set(IOX_GPPU(CTRLX_PORT), (V))

// Common signals
/** @brief Enable pull-ups on /HALT, /RESET, /INT and /NMI. */
#define CTRLX_PULLUP_INIT CTRLX_PULLUP_ON(HALT | RESET | INTERRUPT | NMI)

/** @brief Read the live /M1 level. */
#define GET_M1 (CTRLX_READ & M1)
/** @brief Read the /M1 level from the xflags field of status. */
#define M1_STATUS (status.xflags & M1)

/** @brief Read the live /HALT level. */
#define GET_HALT (CTRLX_READ & HALT)
/** @brief Read the /HALT level from the xflags field of status. */
#define HALT_STATUS (status.xflags & HALT)

// RESET, INT, and NMI behave like an open drain. It is only an output when it is low.
/** @brief Read the live /RESET level. */
#define GET_RESET (CTRLX_READ & RESET)
/** @brief Read the /RESET level from the xflags field of status. */
#define RESET_STATUS (status.xflags & RESET)
/** @brief Drive /RESET low. Keep its expander output latch low. */
#define RESET_OUTPUT CTRLX_OUTPUT(RESET)
/** @brief Release /RESET to its pull-up. */
#define RESET_INPUT CTRLX_INPUT(RESET)

/** @brief Read the live /INT level. */
#define GET_INT (CTRLX_READ & INTERRUPT)
/** @brief Read the /INT level from the xflags field of status. */
#define INT_STATUS (status.xflags & INTERRUPT)
/** @brief Drive /INT low. Keep its expander output latch low. */
#define INT_OUTPUT CTRLX_OUTPUT(INTERRUPT)
/** @brief Release /INT to its pull-up. */
#define INT_INPUT CTRLX_INPUT(INTERRUPT)

/** @brief Read the live /NMI level. */
#define GET_NMI (CTRLX_READ & NMI)
/** @brief Read the /NMI level from the xflags field of status. */
#define NMI_STATUS (status.xflags & NMI)
/** @brief Drive /NMI low. Keep its expander output latch low. */
#define NMI_OUTPUT CTRLX_OUTPUT(NMI)
/** @brief Release /NMI to its pull-up. */
#define NMI_INPUT CTRLX_INPUT(NMI)

/** @brief Address, data, and control levels captured for inspection or tracing. */
typedef struct {
    uint8_t flags;  /**< Control bits from the two AVR GPIO ports. */
    uint8_t xflags; /**< Expander control pins, or 0xff in a fast sample. */
    uint16_t addr;  /**< Bus address, limited to the low byte in a fast sample. */
    uint8_t data;   /**< Byte sampled from the data pins. */
} bus_stat;

/** @brief Base address added to banked transfers, normally aligned to 64 KiB. */
extern uint32_t base_addr;

/** @brief Set the divider used the next time the hardware clock starts.
 * @param div PWM period in AVR clock ticks, at least two.
 */
void set_clkdiv(uint8_t div);
/** @brief Read the configured clock divider.
 * @return PWM period in AVR clock ticks.
 */
uint8_t get_clkdiv(void);
/** @brief Clock the Z80 by driving high and low levels in software.
 * Stop the hardware PWM before using software pulses.
 * @param cycles Number of complete pulses, leaving the clock low after the last.
 */
void clk_cycle(uint8_t cycles);
/** @brief Start the hardware PWM using the configured divider and rounded-up high time. */
void clk_run(void);
/** @brief Stop the Z80 clock PWM and return the pin to GPIO control. */
void clk_stop(void);

/** @brief Request ownership and prepare the AVR bus drivers.
 * Assert /BUSREQ, then wait with clock transitions for /BUSACK low before
 * turning the address and strobe pins into outputs. Leave data as input.
 * @retval 1 The Z80 acknowledged the request and the AVR can use the bus.
 * @retval 0 The bounded poll expired. /BUSREQ was released.
 */
uint8_t bus_request(void);
/** @brief Release the AVR drivers and return the bus to the Z80.
 * Put the driven lines into input mode before releasing /BUSREQ, then wait
 * with clock transitions for /BUSACK high.
 * @retval 1 The Z80 released its acknowledge.
 * @retval 0 The bounded poll expired with the AVR drivers already released.
 */
uint8_t bus_release(void);
/** @brief Pulse /RESET for three clocks with the bus released.
 * Leave the clock low so the caller can observe the first fetch.
 */
void bus_reset_pulse(void);
/** @brief Assert /RESET for three clock pulses and request ownership.
 * Uses software clock pulses. Reports a bus request timeout to the console.
 */
void bus_reset(void);
/** @brief Initialize the I/O expander and bus pins, then reset and acquire the bus. */
void bus_init(void);

/** @brief Sample the control, address and data pins.
 * @return Full bus sample, including the expander signals and upper address byte.
 * Hold the cycle stable if the pin reads need to describe the same bus cycle.
 */
bus_stat bus_status(void);
/** @brief Sample the AVR pins without an SPI transaction.
 * @return Bus sample with the upper address byte zero and xflags set to 0xff.
 */
bus_stat bus_status_fast(void);
/** @brief Print the address, data and asserted control signals to the console.
 * @param status Bus sample to decode using the board's signal definitions.
 */
void bus_log(bus_stat status);
#endif
