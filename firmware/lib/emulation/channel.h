/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2026 J.B. Langston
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
 * @ingroup guest
 * @brief Programmable Control/Data byte-I/O channels.
 */

#ifndef EMULATION_CHANNEL_H
/** @brief Include guard for programmable byte channels. */
#define EMULATION_CHANNEL_H

#include <stdint.h>

/** @brief Number of independent control/data pairs. */
#define CHANNEL_COUNT          4u
/** @brief Unbound channel. Reads return FFh and writes are ignored. */
#define CHANNEL_NONE           0u
/** @brief Buffered serial endpoints with raw UART status and RX flush. */
#define CHANNEL_UART           1u
/** @brief The same serial endpoints with 6850 control and status. */
#define CHANNEL_ACIA           2u
/** @brief RTC, timer, external GPIO and SPI functions with a packed address and offset. */
#define CHANNEL_IOX            3u
/** @brief Byte stream through an open native FAT file handle. */
#define CHANNEL_FAT            4u

/** @brief Ignore control writes and map an explicitly supplied control port read-only. */
#define CHANNEL_F_RO_CTRL      (1u << 0)
/** @brief Flush UART RX or clear the FAT channel error latch during configuration. */
#define CHANNEL_F_AUTO_RESET   (1u << 1)

/** @brief Eight-byte wire mailbox for CHAN_CFG (18h) and CHAN_INFO (19h).
 *
 * CHAN_INFO takes only the channel index. CHAN_CFG takes the binding and
 * port fields too and returns the same view as CHAN_INFO on success.
 * Port results prefer the dynamic binding, then the lowest mapped port.
 * @see @ref mailbox_field_labels
 */
typedef struct __attribute__((packed)) {
    uint8_t status;    /**< Output (+0). DMA_ST_OK (00h), DMA_ST_RANGE (02h), or DMA_ST_RO (03h). */
    uint8_t chan;      /**< Input (+1). Channel index 0 through 3. */
    uint8_t type;      /**< Input/output (+2). Binding type CHANNEL_NONE through CHANNEL_FAT. */
    /** Input/output (+3). UART/ACIA 0–1, IOX bus 0, FAT 0–3. NONE returns zero.
     */
    uint8_t unit;
    /** Input/output (+4). Packed IOX selector or ACIA control byte. Other types store it.
     */
    uint8_t reg;
    uint8_t flags;     /**< Input/output (+5). CHANNEL_F_RO_CTRL and CHANNEL_F_AUTO_RESET. */
    /** Input/output (+6). FFh keeps the input mapping or reports an unassigned output.
     */
    uint8_t ctrl_port;
    /** Input/output (+7). FFh keeps the input mapping or reports an unassigned output.
     */
    uint8_t data_port;
} channel_mailbox_t;

_Static_assert(sizeof(channel_mailbox_t) == 8, "channel_mailbox_t size");

/** @brief Load the default bindings at startup or after removing dynamic ports. */
void channel_init(void);
/** @brief Discard SPI, RTC and timer snapshots and reset guest IOX settings. */
void channel_iox_reset(void);
/** @brief Remove dynamic port assignments and restore the default bindings.
 * Called on normal guest exit. Default port mappings are restored where
 * both directions are free.
 */
void channel_reset(void);
/** @brief Change a channel binding and optionally assign new guest ports.
 * Validation precedes changes. Out-of-range values and identical explicit
 * ports return DMA_ST_RANGE. Protected or occupied ports return DMA_ST_RO.
 * @param[in,out] mb Requested configuration, replaced by the resulting view
 * on success. On failure only the status is updated.
 */
void channel_cfg(channel_mailbox_t* mb);
/** @brief Report the selected channel's current binding and port assignments.
 * @param[in,out] mb Channel selector and output view. An invalid selector
 * returns DMA_ST_RANGE and leaves the other fields alone.
 */
void channel_info(channel_mailbox_t* mb);

/** @brief Service a channel 0 control read.
 * @return Backend status or packed IOX selector, or FFh when unbound.
 */
uint8_t channel_ctl0_read(void);
/** @brief Service a channel 0 control write.
 * The read-only control flag suppresses this operation.
 * @param data Backend control byte or packed IOX selector.
 */
void channel_ctl0_write(uint8_t data);
/** @brief Service a channel 0 data read.
 * @return Backend byte, or FFh when unbound.
 */
uint8_t channel_dat0_read(void);
/** @brief Service a channel 0 data write.
 * @param data Byte to send to the attached backend.
 */
void channel_dat0_write(uint8_t data);

/** @brief Service a channel 1 control read.
 * @return Backend status or packed IOX selector, or FFh when unbound.
 */
uint8_t channel_ctl1_read(void);
/** @brief Service a channel 1 control write.
 * The read-only control flag suppresses this operation.
 * @param data Backend control byte or packed IOX selector.
 */
void channel_ctl1_write(uint8_t data);
/** @brief Service a channel 1 data read.
 * @return Backend byte, or FFh when unbound.
 */
uint8_t channel_dat1_read(void);
/** @brief Service a channel 1 data write.
 * @param data Byte to send to the attached backend.
 */
void channel_dat1_write(uint8_t data);

/** @brief Service a channel 2 control read.
 * @return Backend status or packed IOX selector, or FFh when unbound.
 */
uint8_t channel_ctl2_read(void);
/** @brief Service a channel 2 control write.
 * The read-only control flag suppresses this operation.
 * @param data Backend control byte or packed IOX selector.
 */
void channel_ctl2_write(uint8_t data);
/** @brief Service a channel 2 data read.
 * @return Backend byte, or FFh when unbound.
 */
uint8_t channel_dat2_read(void);
/** @brief Service a channel 2 data write.
 * @param data Byte to send to the attached backend.
 */
void channel_dat2_write(uint8_t data);

/** @brief Service a channel 3 control read.
 * @return Backend status or packed IOX selector, or FFh when unbound.
 */
uint8_t channel_ctl3_read(void);
/** @brief Service a channel 3 control write.
 * The read-only control flag suppresses this operation.
 * @param data Backend control byte or packed IOX selector.
 */
void channel_ctl3_write(uint8_t data);
/** @brief Service a channel 3 data read.
 * @return Backend byte, or FFh when unbound.
 */
uint8_t channel_dat3_read(void);
/** @brief Service a channel 3 data write.
 * @param data Byte to send to the attached backend.
 */
void channel_dat3_write(uint8_t data);

#endif
