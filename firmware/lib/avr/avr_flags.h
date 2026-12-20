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
 * @file avr_flags.h
 * @ingroup peripherals
 * @brief Single-bit hot-path flags backed by GPIOR0/GPR.GPR0 on AVR.
 *
 * On AVR targets, flags live in a bit-addressable I/O register so interrupt
 * handlers and polling loops compile to atomic single-instruction sbi, cbi,
 * sbic, and sbis operations. On non-AVR hosts, plain globals are used so the
 * host test suites and integration simulator can inspect them directly.
 */

#ifndef AVR_FLAGS_H
/** @brief Include guard for single-bit hot-path flags. */
#define AVR_FLAGS_H

#include <stdint.h>

#if defined(__AVR__)
#include <avr/io.h>

#if defined(__AVR_ATmega1284P__)
/** @brief Bit-addressable general-purpose I/O register holding hot flags. */
#define AVR_FAST_FLAGS GPIOR0
#elif defined(__AVR_AVR128DB64__)
/** @brief Bit-addressable general-purpose I/O register holding hot flags. */
#define AVR_FAST_FLAGS GPR.GPR0
#else
#error "avr_flags.h supports ATmega1284P and AVR128DB64 only"
#endif

/** @brief Bit position for the UART0 break-key watch flag. */
#define AVR_FLAG_WATCH 0
/** @brief Bit position for the pending DMA callback flag. */
#define AVR_FLAG_DMA 1
/** @brief Bit position indicating J4 restricts I/O waits to fewer than all ports. */
#define AVR_FLAG_IOWAIT_NARROW 2

/** @brief Return nonzero when the UART0 break-key watch flag is set. */
#define WATCH_FLAG_GET() (AVR_FAST_FLAGS & (1u << AVR_FLAG_WATCH))
/** @brief Set the UART0 break-key watch flag atomically. */
#define WATCH_FLAG_SET() (AVR_FAST_FLAGS |= (uint8_t)(1u << AVR_FLAG_WATCH))
/** @brief Clear the UART0 break-key watch flag atomically. */
#define WATCH_FLAG_CLEAR() (AVR_FAST_FLAGS &= (uint8_t)~(1u << AVR_FLAG_WATCH))

/** @brief Return nonzero when a DMA callback is pending. */
#define DMA_PENDING_GET() (AVR_FAST_FLAGS & (1u << AVR_FLAG_DMA))
/** @brief Set the pending DMA callback flag atomically. */
#define DMA_PENDING_SET() (AVR_FAST_FLAGS |= (uint8_t)(1u << AVR_FLAG_DMA))
/** @brief Clear the pending DMA callback flag atomically. */
#define DMA_PENDING_CLEAR() (AVR_FAST_FLAGS &= (uint8_t)~(1u << AVR_FLAG_DMA))

/** @brief Return nonzero when J4 restricts I/O waits to fewer than all ports. */
#define IOWAIT_NARROW_GET() (AVR_FAST_FLAGS & (1u << AVR_FLAG_IOWAIT_NARROW))
/** @brief Mark J4 as narrowed to a subset of ports atomically. */
#define IOWAIT_NARROW_SET() (AVR_FAST_FLAGS |= (uint8_t)(1u << AVR_FLAG_IOWAIT_NARROW))
/** @brief Clear the narrow-J4 flag atomically. */
#define IOWAIT_NARROW_CLEAR() (AVR_FAST_FLAGS &= (uint8_t)~(1u << AVR_FLAG_IOWAIT_NARROW))

#else

/** @brief Host-side backing flag for the UART0 break-key watch latch. */
extern volatile uint8_t watch_flag;
/** @brief Host-side backing flag indicating a scheduled DMA callback. */
extern uint8_t dma_pending;
/** @brief Host-side backing flag indicating J4 restricts I/O waits to fewer than all ports. */
extern uint8_t iowait_narrow;

/** @brief Return nonzero when the UART0 break-key watch flag is set. */
#define WATCH_FLAG_GET() (watch_flag)
/** @brief Set the UART0 break-key watch flag. */
#define WATCH_FLAG_SET() (watch_flag = 1)
/** @brief Clear the UART0 break-key watch flag. */
#define WATCH_FLAG_CLEAR() (watch_flag = 0)

/** @brief Return nonzero when a DMA callback is pending. */
#define DMA_PENDING_GET() (dma_pending)
/** @brief Set the pending DMA callback flag. */
#define DMA_PENDING_SET() (dma_pending = 1)
/** @brief Clear the pending DMA callback flag. */
#define DMA_PENDING_CLEAR() (dma_pending = 0)

/** @brief Return nonzero when J4 restricts I/O waits to fewer than all ports. */
#define IOWAIT_NARROW_GET() (iowait_narrow)
/** @brief Mark J4 as narrowed to a subset of ports. */
#define IOWAIT_NARROW_SET() (iowait_narrow = 1)
/** @brief Clear the narrow-J4 flag. */
#define IOWAIT_NARROW_CLEAR() (iowait_narrow = 0)

#endif

#endif
