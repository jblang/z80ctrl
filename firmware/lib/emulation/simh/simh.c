/**
 * @file
 * @ingroup guest
 * @brief SIMH003 pseudo-device for AltairZ80 guests.
 */
#include "simh.h"

#if FEAT_SIMH_PSEUDO
#include <stdio.h>
#include "compiler.h"
#include <string.h>
#include <util/delay.h>
#include "acia.h"
#include "avr_timer.h"
#include "avr_uart.h"
#include "harvard.h"
#include "io.h"
#include "memory.h"
#include "internal.h"
#include "irq.h"

enum {
    CMD_PRINT_TIME, /**< Print the millisecond counter. */
    CMD_START_TIMER, /**< Push a timer start time. */
    CMD_STOP_TIMER, /**< Print and pop the top timer. */
    CMD_REWIND, /**< Rewind the ACIA1 reader. */
    CMD_ATTACH_READ, /**< Attach a reader file. */
    CMD_DETACH_READ, /**< Detach the reader file. */
    CMD_VERSION, /**< Return the SIMH003 signature. */
    CMD_GET_ZSDOS_CLOCK, /**< Latch six ZSDOS clock bytes. */
    CMD_SET_ZSDOS_CLOCK, /**< Adjust the ZSDOS session offset. */
    CMD_GET_CPM3_CLOCK, /**< Latch five CP/M 3 clock bytes. */
    CMD_SET_CPM3_CLOCK, /**< Adjust the CP/M 3 session offset. */
    CMD_IGNORE_BANK_SELECT = 0x0c, /**< Discard one legacy bank selector. */
    CMD_RESET = 0x0e, /**< Reset the parser, search, tail and timer stack. */
    CMD_SHOW_TIMER, /**< Print the top timer without popping it. */
    CMD_ATTACH_WRITE, /**< Attach a punch file. */
    CMD_DETACH_WRITE, /**< Detach the punch file. */
    CMD_START_INT = 0x15, /**< Start periodic interrupts. */
    CMD_STOP_INT, /**< Stop periodic interrupts. */
    CMD_SET_INT_INTERVAL, /**< Set the period in milliseconds. */
    CMD_SET_INT_HANDLER, /**< Consume the legacy handler address. */
    CMD_RESET_STOPWATCH, /**< Restart the stopwatch. */
    CMD_READ_STOPWATCH, /**< Latch elapsed milliseconds modulo 65536. */
    CMD_IDLE, /**< Wait briefly if no work is pending. */
    CMD_SEPARATOR = 0x1c, /**< Return the path separator. */
    CMD_FIND, /**< Start or continue a wildcard search. */
    CMD_URL, /**< Consume a URL and report no data. */
    CMD_GET_SPEED, /**< Latch CPU speed in kHz. */
    CMD_SET_SPEED, /**< Request a CPU speed in kHz. */
    CMD_REQUEST_INT, /**< Queue a software interrupt. */
    CMD_SET_TAIL /**< Select the guest command-tail address. */
};

static uint8_t command; /**< Current FEh command. */
static uint8_t position; /**< Index of the next reply byte. */
static uint8_t result; /**< Tape attachment status, zero on success. */
static uint8_t parameters; /**< Argument bytes still expected. */
static uint16_t argument; /**< Incoming word or latched speed or stopwatch reply. */
static bool hardware_clock; /**< True during hardware-clock execution. */
static uint8_t clock_reply[6]; /**< Snapshot for one ZSDOS or CP/M 3 read. */
static const char version[] PROGMEM = "SIMH003"; /**< NUL-terminated device signature. */

/** @brief Complete a deferred tape request after acquiring the guest bus. */
static void attach_tape(void)
{
    result = !files_attach(command == CMD_ATTACH_READ ? ACIA_INPUT : ACIA_OUTPUT);
}

/** @brief Apply the requested frequency during the deferred bus handoff. */
static void set_cpu_speed(void)
{
    timing_set_speed(argument, hardware_clock);
}

/** @brief Read the clock record at the guest address in the command argument.
 * @param cpm3 True for a five-byte CP/M 3 record, false for six-byte ZSDOS.
 */
static void load_guest_clock(bool cpm3)
{
    uint8_t record[6];
    uint8_t length = cpm3 ? 5 : 6;
    if (mem_type == MEM_NONE || argument > UINT16_MAX - (length - 1))
        return;
    mem_read16(argument, record, length);
    if (!clock_set(cpm3, record))
        puts_P(PSTR("SIMH: invalid or unavailable clock"));
}

/** @brief Apply a deferred ZSDOS clock request while the AVR owns the bus. */
static void set_zsdos_clock(void)
{
    load_guest_clock(false);
}

/** @brief Apply a deferred CP/M 3 clock request while the AVR owns the bus. */
static void set_cpm3_clock(void)
{
    load_guest_clock(true);
}

/** @brief Check whether the bus can service SIMH interrupt requests.
 * @return True during hardware-clock execution with all four port ranges enabled.
 */
static bool can_interrupt(void)
{
    return hardware_clock && iorq_port_enabled(0x00) && iorq_port_enabled(0x40) &&
        iorq_port_enabled(0x80) && iorq_port_enabled(0xc0);
}

void simh_run_start(void)
{
    hardware_clock = true;
}

/** @brief Clear the pending command, FIND cursor and timer stack and restore the default tail. */
static void reset_parser(void)
{
    files_reset();
    command = position = result = parameters = 0;
    timing_reset();
}

void simh_end(void)
{
    reset_parser();
    tape_end();
    clock_reset();
    irq_reset();
    timing_end();
    hardware_clock = false;
}

/* Keep the cold controller commands out of the per-byte I/O dispatcher. */
NOINLINE uint8_t simh_read(void)
{
    uint8_t data = 0;
    switch (command) {
    case CMD_VERSION:
        data = pgm_read_byte(version + position++);
        if (data)
            return data;
        break;
    case CMD_ATTACH_READ:
    case CMD_ATTACH_WRITE:
        data = result;
        break;
    case CMD_SEPARATOR:
        data = '/';
        break;
    case CMD_GET_ZSDOS_CLOCK:
    case CMD_GET_CPM3_CLOCK:
        data = clock_reply[position++];
        if (position < (command == CMD_GET_CPM3_CLOCK ? 5 : 6))
            return data;
        break;
    case CMD_FIND:
        if (files_read(&data))
            return data;
        break;
    case CMD_GET_SPEED:
    case CMD_READ_STOPWATCH:
        if (position++ == 0)
            return (uint8_t)argument;
        data = argument >> 8;
        break;
    }
    command = parameters = 0;
    return data;
}

/** @brief Collect one argument byte and dispatch the command after its last byte.
 * @param data Next byte written to the SIMH port, least significant first.
 */
static void receive_parameter(uint8_t data)
{
    // Two little-endian bytes shift out the previous word. The upper
    // two bytes of a relocated command-tail address must be zero.
    if (command == CMD_SET_TAIL && parameters <= 2) {
        if (data)
            argument = UINT16_MAX;
    } else {
        argument = (argument >> 8) | ((uint16_t)data << 8);
    }
    if (--parameters)
        return;
    if (command == CMD_SET_TAIL && argument != UINT16_MAX)
        files_set_tail(argument);
    else if (command == CMD_SET_SPEED)
        iorq_schedule_dma(set_cpu_speed);
    else if (command == CMD_SET_ZSDOS_CLOCK)
        iorq_schedule_dma(set_zsdos_clock);
    else if (command == CMD_SET_CPM3_CLOCK)
        iorq_schedule_dma(set_cpm3_clock);
    else if (command == CMD_SET_INT_INTERVAL)
        irq_set_interval(argument);
    else if (command == CMD_REQUEST_INT && can_interrupt())
        irq_request((uint8_t)argument, argument >> 8);
    command = 0;
}

NOINLINE void simh_write(uint8_t data)
{
    if (parameters) {
        receive_parameter(data);
        return;
    }
    if (command == CMD_URL && data != CMD_RESET) {
        if (!data)
            command = 0;
        return; // URL fetching is unavailable. Consume the string.
    }
    command = data;
    position = 0;
    switch (data) {
    case CMD_PRINT_TIME:
        printf_P(PSTR("SIMH: Current time in milliseconds = %lu.\n"), (unsigned long)timer_millis());
        break;
    case CMD_START_TIMER:
        timing_start();
        break;
    case CMD_STOP_TIMER:
    case CMD_SHOW_TIMER:
        timing_elapsed(data == CMD_STOP_TIMER);
        break;
    case CMD_RESET_STOPWATCH:
        timing_restart();
        break;
    case CMD_READ_STOPWATCH:
        argument = timing_stopwatch();
        break;
    case CMD_IDLE:
        if (!uart_testrx(0) && !WATCH_FLAG_GET() && !simh_irq_timer_active() &&
            !simh_irq_pending())
            _delay_ms(1);
        break;
    case CMD_GET_ZSDOS_CLOCK:
    case CMD_GET_CPM3_CLOCK:
        if (!clock_get(data == CMD_GET_CPM3_CLOCK, clock_reply))
            memset(clock_reply, 0, sizeof clock_reply);
        break;
    case CMD_START_INT:
        if (can_interrupt())
            irq_start(timer_millis());
        break;
    case CMD_STOP_INT:
        irq_stop();
        break;
    case CMD_RESET:
        reset_parser();
        break;
    case CMD_REWIND:
        tape_rewind();
        break;
    case CMD_ATTACH_READ:
        tape_prepare_read();
        /* fall through */
    case CMD_ATTACH_WRITE:
        result = 1;
        iorq_schedule_dma(attach_tape);
        break;
    case CMD_DETACH_READ:
    case CMD_DETACH_WRITE:
        tape_detach(data == CMD_DETACH_READ ? ACIA_INPUT : ACIA_OUTPUT);
        break;
    case CMD_FIND:
        files_find();
        break;
    case CMD_GET_SPEED:
        argument = timing_speed();
        break;
    case CMD_SET_TAIL:
        parameters = 4;
        break;
    case CMD_IGNORE_BANK_SELECT:
        /* Discard the legacy parameter without treating it as a command. */
        parameters = 1;
        break;
    case CMD_SET_ZSDOS_CLOCK:
    case CMD_SET_CPM3_CLOCK:
    case CMD_SET_INT_INTERVAL:
    case CMD_SET_INT_HANDLER: // Consume the address. The guest installs its own vector.
    case CMD_REQUEST_INT:
    case CMD_SET_SPEED:
        parameters = 2;
        break;
    default:
        /* Reply-only and unsupported commands need no write-side work. */
        break;
    }
}
#endif
