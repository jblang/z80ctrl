/**
 * @file
 * @ingroup guest
 * @brief SIMH003 pseudo-device for AltairZ80 guests.
 */
#include "simh.h"

#if FEAT_SIMH_PSEUDO
#include "compiler.h"
#include <string.h>
#include "acia.h"
#include "harvard.h"
#include "io.h"
#include "internal.h"

enum {
    CMD_REWIND = 0x03, /**< Rewind the ACIA1 reader. */
    CMD_ATTACH_READ, /**< Attach a reader file. */
    CMD_DETACH_READ, /**< Detach the reader file. */
    CMD_VERSION, /**< Return the SIMH003 signature. */
    CMD_GET_ZSDOS_CLOCK, /**< Latch six ZSDOS clock bytes. */
    CMD_SET_ZSDOS_CLOCK, /**< Set the RTC from a ZSDOS record. */
    CMD_GET_CPM3_CLOCK, /**< Latch five CP/M 3 clock bytes. */
    CMD_SET_CPM3_CLOCK, /**< Set the RTC from a CP/M 3 record. */
    CMD_IGNORE_BANK_SELECT = 0x0c, /**< Discard one legacy bank selector. */
    CMD_RESET = 0x0e, /**< Reset the parser, search and tail address. */
    CMD_ATTACH_WRITE = 0x10, /**< Attach a punch file. */
    CMD_DETACH_WRITE, /**< Detach the punch file. */
    CMD_IGNORE_INT_INTERVAL = 0x17, /**< Discard legacy interrupt interval word. */
    CMD_IGNORE_INT_HANDLER, /**< Discard legacy handler address word. */
    CMD_RESET_STOPWATCH, /**< Restart the stopwatch. */
    CMD_READ_STOPWATCH, /**< Latch elapsed milliseconds modulo 65536. */
    CMD_SEPARATOR = 0x1c, /**< Return the path separator. */
    CMD_FIND, /**< Start or continue a wildcard search. */
    CMD_GET_SPEED = 0x1f, /**< Latch CPU speed in kHz. */
    CMD_SET_SPEED, /**< Request a CPU speed in kHz. */
    CMD_IGNORE_REQUEST_INT, /**< Discard legacy software interrupt word. */
    CMD_SET_TAIL /**< Select the guest command-tail address. */
};

static uint8_t command; /**< Current FEh command. */
static uint8_t position; /**< Index of the next reply byte. */
static uint8_t result; /**< Tape attachment status, zero on success. */
static uint8_t parameters; /**< Argument bytes still expected. */
static uint16_t argument; /**< Incoming word or latched speed or stopwatch reply. */
static uint8_t clock_reply[6]; /**< Snapshot for one ZSDOS or CP/M 3 read. */
static bool clock_cpm3; /**< Format selector for the pending deferred clock write. */
static const char version[] PROGMEM = "SIMH003"; /**< NUL-terminated device signature. */

/** @brief Complete a deferred tape request after acquiring the guest bus. */
static void attach_tape(void)
{
    result = !files_attach(command == CMD_ATTACH_READ ? ACIA_INPUT : ACIA_OUTPUT);
}

/** @brief Apply the requested frequency during the deferred bus handoff. */
static void set_cpu_speed(void)
{
    timing_set_speed_current(argument);
}

/** @brief Apply a deferred ZSDOS or CP/M 3 clock request while the AVR owns the bus. */
static void set_clock(void)
{
    clock_set(clock_cpm3, argument);
}

/** @brief Clear the pending command and FIND cursor and restore the default tail. */
static void reset_parser(void)
{
    files_reset();
    command = position = result = parameters = 0;
}

void simh_end(void)
{
    reset_parser();
    tape_end();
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
    else if (command == CMD_SET_ZSDOS_CLOCK || command == CMD_SET_CPM3_CLOCK) {
        clock_cpm3 = command == CMD_SET_CPM3_CLOCK;
        iorq_schedule_dma(set_clock);
    }
    command = 0;
}

NOINLINE void simh_write(uint8_t data)
{
    if (parameters) {
        receive_parameter(data);
        return;
    }
    command = data;
    position = 0;
    switch (data) {
    case CMD_RESET_STOPWATCH:
        timing_restart();
        break;
    case CMD_READ_STOPWATCH:
        argument = timing_stopwatch();
        break;
    case CMD_GET_ZSDOS_CLOCK:
    case CMD_GET_CPM3_CLOCK:
        if (!clock_get(data == CMD_GET_CPM3_CLOCK, clock_reply))
            memset(clock_reply, 0, sizeof clock_reply);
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
    case CMD_IGNORE_INT_INTERVAL:
    case CMD_IGNORE_INT_HANDLER:
    case CMD_IGNORE_REQUEST_INT:
    case CMD_SET_SPEED:
        parameters = 2;
        break;
    default:
        /* Reply-only and unsupported commands need no write-side work. */
        break;
    }
}
#endif
