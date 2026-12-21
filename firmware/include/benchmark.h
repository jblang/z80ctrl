/**
 * @file
 * @ingroup monitor
 * @brief Per-operation timing for diagnostic builds.
 */

#ifndef Z80CTRL_BENCHMARK_H
/** @brief Include guard for the timing interface. */
#define Z80CTRL_BENCHMARK_H

#include "../lib/emulation/emulation_config.h"

#if FEAT_BENCHMARK
#include <stdbool.h>
#include <stdint.h>
#include "harvard.h"

#ifdef Z80CTRL_HOST
#include "board.h"
/** @brief Host elapsed times use nanoseconds. */
#define BENCH_UNIT "ns"

/** @brief Absolute host timestamp in nanoseconds. */
typedef uint64_t bench_tick_t;

/** @return Start of an interval on the host's monotonic clock. */
static inline bench_tick_t bench_start(void)
{
    return (uint64_t)(board_seconds() * 1e9);
}

/** @param start Timestamp from bench_start().
 * @return Elapsed nanoseconds or UINT32_MAX on overflow.
 */
static inline uint32_t bench_elapsed(bench_tick_t start)
{
    uint64_t elapsed = bench_start() - start;
    return elapsed < UINT32_MAX ? elapsed : UINT32_MAX;
}
#else
#include <avr/io.h>
/** @brief Report CPU cycles, scaling the prescaled record timings in bench_dispatch(). */
#define BENCH_UNIT "cycles"

/** @brief Raw Timer1 count. */
typedef uint16_t bench_tick_t;

/** @brief Clear Timer1 and its overflow flag for a single operation.
 * @return Initial counter value, always zero.
 */
static inline bench_tick_t bench_start(void)
{
    TCNT1 = 0;
    TIFR1 = _BV(TOV1);
    return 0;
}

/** @param start Counter value from bench_start().
 * @return Elapsed timer ticks or UINT32_MAX if Timer1 wrapped.
 */
static inline uint32_t bench_elapsed(bench_tick_t start)
{
    uint16_t end = TCNT1;
    return TIFR1 & _BV(TOV1) ? UINT32_MAX : (uint16_t)(end - start);
}
#endif

#ifndef Z80CTRL_HOST
/** @brief Timer1 overflows in the current dispatch, saturated at UINT8_MAX. */
extern volatile uint8_t bench_wraps;
#endif

/** @return Start of a dispatch, discarding any wraps between requests. */
static inline bench_tick_t bench_dispatch_start(void)
{
    bench_tick_t start = bench_start();
#ifndef Z80CTRL_HOST
    /* Reset after clearing TOV1 so an old interrupt cannot add a wrap. */
    bench_wraps = 0;
#endif
    return start;
}

/** @param start Timestamp from bench_dispatch_start().
 * @return Dispatch ticks including serviced wraps, or UINT32_MAX on overflow.
 */
static inline uint32_t bench_dispatch_elapsed(bench_tick_t start)
{
#ifdef Z80CTRL_HOST
    return bench_elapsed(start);
#else
    uint8_t wraps;
    uint32_t low;
    /* Retry if the overflow interrupt ran while reading the counter. */
    do {
        wraps = bench_wraps;
        low = bench_elapsed(start);
    } while (wraps != bench_wraps);
    if (wraps == UINT8_MAX || low == UINT32_MAX)
        return UINT32_MAX;
    return ((uint32_t)wraps << 16) | low;
#endif
}

/** @brief Accumulated timing for one operation. */
typedef struct {
    uint32_t total; /**< Sum of elapsed ticks. */
    uint32_t count; /**< Floppy traffic can exceed 65,535 port cycles per boot. */
} timing_t;

/** @param timing Accumulator to update.
 * @param elapsed Interval in the accumulator's units.
 * @return False on timer or accumulator overflow.
 */
bool bench_add(timing_t* timing, uint32_t elapsed);

/** @brief Print one batch and drain the UART before the next one.
 * @param name Operation name in program memory.
 * @param timing Completed batch in CPU cycles or host nanoseconds.
 */
void bench_report(PGM_P name, timing_t timing);

/** @return True after calibrating the long interval timer. */
bool bench_start_long(void);
/** @brief Cancel the active batch and stop the timer. */
void bench_disarm(void);
/** @return True after the isolated bus and scratch file checks pass. */
bool bench_micro(void);

/** @brief Identify a BDOS request for the enclosing DMA dispatch.
 * @param function CP/M function number.
 */
void bench_bdos(uint8_t function);

/** @brief Nested intervals timed inside a block request. */
typedef enum {
    BENCH_BACK,    /**< Seek to a lower offset. */
    BENCH_FORWARD, /**< Seek to a higher offset. */
    BENCH_SYNC     /**< Sync after writing a block. */
} bench_disk_op_t;

#ifdef Z80CTRL_HOST
/** @brief Nanoseconds on the host clock. */
typedef bench_tick_t bench_position_t;
#else
/** @brief Extended Timer1 count since the start of dispatch. */
typedef uint32_t bench_position_t;
#endif

/** @return Current time without resetting the enclosing dispatch timer. */
bench_position_t bench_position(void);
/** @brief Accumulate a completed seek or sync during a copy.
 * @param op Operation performed.
 * @param start Value returned by bench_position().
 */
void bench_disk(bench_disk_op_t op, bench_position_t start);

/** @brief Record a completed selector, FGETFREE or sequential record request while armed.
 * @param port Low address byte of the Z80 I/O cycle.
 * @param read True when the Z80 asserted /RD.
 * @param data Byte read or written during the port cycle.
 * @param elapsed Elapsed ticks from bench_dispatch_elapsed().
 */
void bench_dispatch(uint8_t port, bool read, uint8_t data, uint32_t elapsed);

/** @brief Identify a successful sequential record for the enclosing DMA dispatch.
 * @param write True for a sequential write.
 * @param name Eleven bytes of CP/M filename and extension.
 */
void bench_record(bool write, const uint8_t* name);

/** @brief Record a watched instruction before waiting for the UART to drain.
 * @param elapsed Ticks spent acquiring the bus and listing the instruction.
 */
void bench_watch(uint32_t elapsed);

/** @brief Address of the most recent opcode breakpoint hit. */
extern uint16_t bench_stop_addr;

#endif
#endif
