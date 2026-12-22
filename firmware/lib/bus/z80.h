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
 * @brief Z80 execution control and debugger event ranges.
 */

#ifndef HARDWARE_Z80_H
/** @brief Include guard for the execution and debugger interface. */
#define HARDWARE_Z80_H

#include <stdbool.h>
#include <stdint.h>

/** Debugger event IDs and their monitor names, in breakpoint and watch table order. */
#define DEBUG_TYPES(X) \
    X(MEMRD, "memrd")     /**< Memory read cycle, including opcode fetches. */ \
    X(MEMWR, "memwr")     /**< Memory write cycle. */ \
    X(IORD, "iord")       /**< I/O read cycle. */ \
    X(IOWR, "iowr")       /**< I/O write cycle. */ \
    X(OPFETCH, "opfetch") /**< First opcode fetch of an instruction. */ \
    X(BUS, "bus")        /**< Reserved bus event slot accepted by break and watch. */

/** Events selectable for breakpoints and watches. */
enum {
/** Emit the enum ID for one debugger event. */
#define DEBUG_ENUM(id, name) id,
    DEBUG_TYPES(DEBUG_ENUM)
#undef DEBUG_ENUM
    DEBUGCNT /**< Number of event types and size of each debugger table. */
};

/** @brief Inclusive address interval for a breakpoint or watch. */
typedef struct {
    uint16_t start; /**< First address matched by the event. */
    uint16_t end;   /**< Last address matched. An end below start disables the range. */
} range;

/** @brief Disabled range, encoded with the bounds reversed. */
#define RANGE_DISABLED { 0xffff, 0 }
/** @brief Range matching every 16-bit address. */
#define RANGE_ALL { 0, 0xffff }

/** @brief Stop ranges indexed by debugger event ID. */
extern range breaks[];
/** @brief Trace ranges indexed by debugger event ID. */
extern range watches[];
/** @brief Signal names in program memory, in the same order as stop_bits. */
extern const char stop_names[];
/** @brief Board-specific masks for HALT, RESET, INT and NMI in program memory. */
extern const uint8_t stop_bits[4];
/** @brief Signals whose stop reasons are printed. Independent of the stop mask. */
extern uint8_t watch_mask;
/** @brief NUL-separated event names in program memory, in debugger enum order. */
extern const char debug_names[];

/** @brief Test whether an address matches an inclusive debugger range.
 * @param r Address interval. Reversed bounds disable it.
 * @param addr Address to match.
 * @return True when addr is within the enabled range.
 */
static inline bool range_contains(const range* r, uint16_t addr)
{
    return r->start <= addr && addr <= r->end;
}

/** @brief Test whether the range has an ordered pair of endpoints.
 * @param r Address interval to inspect.
 * @return True when start is less than or equal to end.
 */
static inline bool range_enabled(const range* r)
{
    return r->start <= r->end;
}

/** @brief Test an address against one event's interval in the supplied table. */
#define INRANGE(ranges, type, addr) range_contains(&(ranges)[(type)], (addr))
/** @brief Test whether one event's interval is enabled in the supplied table. */
#define ENABLED(ranges, type) range_enabled(&(ranges)[(type)])

/** @brief Select the asserted signals that will stop Z80 execution.
 * @param mask Any combination of HALT, RESET, INTERRUPT and NMI, or zero for none.
 */
void set_haltmask(uint8_t mask);
/** @brief Read the mask of Z80 signals that stop execution.
 * @return Enabled active-low signal bits. Zero disables signal-based stops.
 */
uint8_t get_haltmask(void);
/** @brief Reserved legacy declaration for page selection.
 * @param p Page number. Use mem_bank_addr() for bank selection in current code.
 */
void z80_page(uint32_t p);
/** @brief Reset the CPU and prepare the configured starting bank.
 * Call with the AVR holding the bus and the hardware clock stopped.
 * @param addr Requested start address. Values above two cause a jump
 * to the low 16 bits of addr to be written at reset address zero.
 */
void z80_reset(uint32_t addr);
/** @brief Reset a newly loaded guest after z80_end_session().
 * @param addr Requested start address as for z80_reset().
 */
void z80_reset_loaded(uint32_t addr);
/** @brief Reset into a loaded native PRG after z80_end_session().
 * Call with the AVR holding the bus and the hardware clock stopped.
 * @param addr Load and entry address; zero starts at the reset vector.
 * @param banks Native two-window bank byte from the PRG header.
 */
void z80_reset_prg(uint16_t addr, uint8_t banks);
/** Release per-guest resources before replacing or resetting a program. */
void z80_end_session(void);
/** @brief Run a guest with the hardware clock until a selected halt signal or key.
 * Call from the monitor with the AVR holding the bus. The loop services
 * waited I/O cycles and synchronizes the guest timer interrupt. On exit it
 * stops the clock and retakes the bus. HALT or RESET ends the session.
 */
void z80_run(void);
/** @brief Clock the Z80 in software and check the configured debug ranges.
 * Start with the AVR holding the bus and the hardware clock stopped.
 * Watch matches log the cycle or disassemble an opcode. A matching breakpoint,
 * signal, or halt key can stop execution. Returns with the AVR holding the bus.
 * @param cycles Stop on this many matching breakpoint events, with zero
 * and one both stopping on the first match.
 */
void z80_debug(uint32_t cycles);
/** @brief Reset and start debugging at the first fetch.
 * The four-window mapper still needs a bus handoff after reset.
 * @param addr Start address, with the same vector rules as z80_reset().
 */
void z80_debug_from(uint32_t addr);

#endif
