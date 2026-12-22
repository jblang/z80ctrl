/**
 * @file
 * @ingroup guest
 * @brief SIMH periodic and vectored interrupt requests for the physical Z80.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "emulation_config.h"

#if FEAT_SIMH_PSEUDO
/** @brief Number of independently queued software interrupt sources. */
#define SIMH_IRQ_COUNT 32
/** @brief Z80 data-bus value for periodic interrupt acknowledgement. */
#define SIMH_IRQ_TIMER_VECTOR 0xff
/** @brief True while a periodic timer, pending request or line update needs service. */
extern bool simh_irq_busy;
/** @brief Check the periodic timer.
 * @return True between start and stop.
 */
bool simh_irq_timer_active(void);
/** @brief Update timer state from a monotonic millisecond snapshot in foreground context.
 * @param now_ms Current monotonic millisecond tick.
 */
void simh_irq_poll(uint32_t now_ms);
/** @brief Check the periodic and software request queues.
 * @return True if the physical interrupt line should be asserted.
 */
bool simh_irq_pending(void);
/** @brief Consume the highest-priority pending request on actual Z80 interrupt acknowledge.
 * @param[out] vector Byte to drive onto the Z80 data bus during acknowledge.
 * @return True if a request was consumed, otherwise vector is unchanged.
 */
bool simh_irq_ack(uint8_t* vector);
#endif
