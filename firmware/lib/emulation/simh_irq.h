/**
 * @file
 * @ingroup guest
 * @brief SIMH periodic and vectored interrupt requests for the physical Z80.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "emulation_config.h"

#if FEAT_SIMH
/** Number of independently queued software interrupt sources. */
#define SIMH_IRQ_COUNT 32
/** Z80 data-bus value for periodic interrupt acknowledgement. */
#define SIMH_IRQ_TIMER_VECTOR 0xff
/** True while a periodic timer, pending request or line update needs service. */
extern bool simh_irq_busy;
/** Clear all SIMH requests and restore session defaults. */
void simh_irq_reset(void);
/** Start the periodic timer, replacing any outstanding periodic request. */
void simh_irq_start(uint32_t now_ms);
/** Stop and clear the periodic request, preserving software requests. */
void simh_irq_stop(void);
/** Set the timer interval in milliseconds (zero selects 100 ms). */
void simh_irq_set_interval(uint16_t interval_ms);
/** Record the requested timer handler, which the guest must map to its interrupt entry. */
void simh_irq_set_handler(uint16_t handler);
/** Return the configured timer handler address (default FC00h). */
uint16_t simh_irq_handler(void);
/** Queue a software request, replacing the vector for the same source. */
void simh_irq_request(uint8_t source, uint8_t vector);
/** Return whether the periodic timer is active. */
bool simh_irq_timer_active(void);
/** Update timer state from a monotonic millisecond snapshot in foreground context. */
void simh_irq_poll(uint32_t now_ms);
/** Return whether a SIMH request needs the physical interrupt line asserted. */
bool simh_irq_pending(void);
/** Consume the highest-priority pending request on actual Z80 interrupt acknowledge.
 * @param[out] vector Byte to drive onto the Z80 data bus during acknowledge.
 * @return True if a request was consumed, otherwise vector is unchanged.
 */
bool simh_irq_ack(uint8_t* vector);
#endif
