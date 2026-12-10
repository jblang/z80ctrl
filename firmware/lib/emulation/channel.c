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

#include <stdint.h>

#include "io.h"
#include "mcp23s17.h"
#include "acia.h"
#include "channel.h"
#include "dma.h"
#include "fat.h"

_Static_assert(Z80CTRL_CTL0 + 1 == Z80CTRL_DAT0, "channel 0 device enum order");
_Static_assert(Z80CTRL_CTL0 + 2 == Z80CTRL_CTL1 && Z80CTRL_CTL0 + 3 == Z80CTRL_DAT1,
    "channel 1 device enum order");
_Static_assert(Z80CTRL_CTL0 + 4 == Z80CTRL_CTL2 && Z80CTRL_CTL0 + 5 == Z80CTRL_DAT2,
    "channel 2 device enum order");
_Static_assert(Z80CTRL_CTL0 + 6 == Z80CTRL_CTL3 && Z80CTRL_CTL0 + 7 == Z80CTRL_DAT3,
    "channel 3 device enum order");

/** @brief AVR-side state for one control/data channel. */
typedef struct {
    uint8_t type;     /**< Backend protocol ID. */
    uint8_t unit;     /**< Serial unit, expander address, or FAT handle. */
    uint8_t reg;      /**< IOX register selector or backing control byte. */
    uint8_t flags;    /**< Accepted channel behavior flags. */
    uint8_t dyn_ctrl; /**< Control port installed by DMA, or FFh. */
    uint8_t dyn_data; /**< Data port installed by DMA, or FFh. */
} chan_state_t;

/** @brief Bindings restored at guest exit. Port aliases are maintained by the I/O dispatcher. */
static const chan_state_t default_channels[CHANNEL_COUNT] = {
    { CHANNEL_UART, 0, 0, 0, 0xff, 0xff },
    { CHANNEL_UART, 1, 0, 0, 0xff, 0xff },
    { CHANNEL_IOX,  1, 0, 0, 0xff, 0xff },
    { CHANNEL_NONE, 0, 0, 0, 0xff, 0xff },
};

/** @brief Current bindings indexed by channel number, initialized to the session defaults. */
static chan_state_t channels[CHANNEL_COUNT] = {
    { CHANNEL_UART, 0, 0, 0, 0xff, 0xff },
    { CHANNEL_UART, 1, 0, 0, 0xff, 0xff },
    { CHANNEL_IOX,  1, 0, 0, 0xff, 0xff },
    { CHANNEL_NONE, 0, 0, 0, 0xff, 0xff },
};

/** @brief Map a channel to its control endpoint ID.
 * @param ch Channel index.
 * @return Control device ID in io_devices.h.
 */
static inline device_type ctl_dev(uint8_t ch)
{
    return (device_type)(Z80CTRL_CTL0 + ch * 2u);
}

/** @brief Map a channel to its data endpoint ID.
 * @param ch Channel index.
 * @return Data device ID in io_devices.h.
 */
static inline device_type dat_dev(uint8_t ch)
{
    return (device_type)(Z80CTRL_CTL0 + ch * 2u + 1u);
}

/** @brief Read the active backend's control/status view.
 * @param idx Channel index.
 * @return Backend status or register selector, or FFh when unbound.
 */
static uint8_t ctl_read(uint8_t idx)
{
    const chan_state_t* ch = &channels[idx]; /* The selected channel's live binding. */
    switch (ch->type) {
    case CHANNEL_UART:
        return acia_uart_status(ch->unit);
    case CHANNEL_ACIA:
        return acia_status(ch->unit);
    case CHANNEL_IOX:
        return ch->reg;
    case CHANNEL_FAT:
        return fat_chan_status(ch->unit);
    case CHANNEL_NONE:
    default:
        return 0xff;
    }
}

/** @brief Apply a control write unless the channel is read-only.
 * @param idx Channel index.
 * @param data Control byte or register selector.
 */
static void ctl_write(uint8_t idx, uint8_t data)
{
    chan_state_t* ch = &channels[idx]; /* The selected channel's live binding. */
    if (ch->flags & CHANNEL_F_RO_CTRL)
        return;

    switch (ch->type) {
    case CHANNEL_UART:
        acia_uart_control(ch->unit, data);
        break;
    case CHANNEL_ACIA:
        ch->reg = data;
        acia_control(ch->unit, data);
        break;
    case CHANNEL_IOX:
        ch->reg = data;
        break;
    case CHANNEL_FAT:
        fat_chan_control(ch->unit, data);
        break;
    case CHANNEL_NONE:
    default:
        break;
    }
}

/** @brief Read one byte from the active backend.
 * @param idx Channel index.
 * @return Backend byte, or FFh when unbound.
 */
static uint8_t dat_read(uint8_t idx)
{
    const chan_state_t* ch = &channels[idx]; /* The selected channel's live binding. */
    switch (ch->type) {
    case CHANNEL_UART:
    case CHANNEL_ACIA:
        return acia_read(ch->unit);
    case CHANNEL_IOX:
        return iox_read(ch->unit, ch->reg);
    case CHANNEL_FAT:
        return fat_chan_read(ch->unit);
    case CHANNEL_NONE:
    default:
        return 0xff;
    }
}

/** @brief Send a byte to the backend selected by the channel.
 * @param idx Channel index.
 * @param data Data byte from the Z80 bus.
 */
static void dat_write(uint8_t idx, uint8_t data)
{
    const chan_state_t* ch = &channels[idx]; /* The selected channel's live binding. */
    switch (ch->type) {
    case CHANNEL_UART:
    case CHANNEL_ACIA:
        acia_write(ch->unit, data);
        break;
    case CHANNEL_IOX:
        iox_write(ch->unit, ch->reg, data);
        break;
    case CHANNEL_FAT:
        fat_chan_write(ch->unit, data);
        break;
    case CHANNEL_NONE:
    default:
        break;
    }
}

/** @brief Generate the four dispatch callbacks for channel n. d is the byte sampled on a write. */
#define DEFINE_CHAN_HANDLERS(n)                                          \
    uint8_t channel_ctl##n##_read(void) { return ctl_read(n); }          \
    void channel_ctl##n##_write(uint8_t d) { ctl_write(n, d); }          \
    uint8_t channel_dat##n##_read(void) { return dat_read(n); }          \
    void channel_dat##n##_write(uint8_t d) { dat_write(n, d); }

DEFINE_CHAN_HANDLERS(0)
DEFINE_CHAN_HANDLERS(1)
DEFINE_CHAN_HANDLERS(2)
DEFINE_CHAN_HANDLERS(3)

/** @brief Validate the requested unit against its backend type.
 * @param type Channel binding type.
 * @param unit Requested backend index or address.
 * @return One for a valid pairing, including any unit for NONE, or zero.
 */
static uint8_t unit_valid(uint8_t type, uint8_t unit)
{
    switch (type) {
    case CHANNEL_NONE:
        return 1;
    case CHANNEL_UART:
    case CHANNEL_ACIA:
        return unit <= 1u;
    case CHANNEL_IOX:
        return unit >= 1u && unit <= 7u;
    case CHANNEL_FAT:
        return unit < FAT_MAX_FILES;
    default:
        return 0;
    }
}

void channel_info(channel_mailbox_t* mb)
{
    if (mb->chan >= CHANNEL_COUNT) {
        mb->status = DMA_ST_RANGE;
        return;
    }

    const chan_state_t* ch = &channels[mb->chan]; /* The selected channel's live binding. */
    device_type cdev = ctl_dev(mb->chan); /* Control endpoint ID for port lookups. */
    device_type ddev = dat_dev(mb->chan); /* Data endpoint ID for port lookups. */

    mb->type = ch->type;
    mb->unit = ch->unit;
    mb->reg = ch->type == CHANNEL_ACIA ? acia_get_control(ch->unit) : ch->reg;
    mb->flags = ch->flags;

    if (ch->dyn_ctrl != 0xff) {
        mb->ctrl_port = ch->dyn_ctrl;
    } else {
        int16_t found = iorq_find_device(cdev); /* Lowest alias, or -1 if absent. */
        mb->ctrl_port = found >= 0 ? (uint8_t)found : 0xff;
    }

    if (ch->dyn_data != 0xff) {
        mb->data_port = ch->dyn_data;
    } else {
        int16_t found = iorq_find_device(ddev); /* Lowest alias, or -1 if absent. */
        mb->data_port = found >= 0 ? (uint8_t)found : 0xff;
    }

    mb->status = DMA_ST_OK;
}

void channel_cfg(channel_mailbox_t* mb)
{
    if (mb->chan >= CHANNEL_COUNT || mb->type > CHANNEL_FAT || !unit_valid(mb->type, mb->unit)) {
        mb->status = DMA_ST_RANGE;
        return;
    }
    if (mb->ctrl_port != 0xff && mb->data_port != 0xff && mb->ctrl_port == mb->data_port) {
        mb->status = DMA_ST_RANGE;
        return;
    }

    device_type cdev = ctl_dev(mb->chan); /* Control endpoint ID for port lookups. */
    device_type ddev = dat_dev(mb->chan); /* Data endpoint ID for port lookups. */

    if (mb->ctrl_port != 0xff && !iorq_port_available(mb->ctrl_port, cdev)) {
        mb->status = DMA_ST_RO;
        return;
    }
    if (mb->data_port != 0xff && !iorq_port_available(mb->data_port, ddev)) {
        mb->status = DMA_ST_RO;
        return;
    }

    chan_state_t* ch = &channels[mb->chan]; /* The selected channel's live binding. */

    if (mb->ctrl_port != 0xff) {
        if (ch->dyn_ctrl != 0xff && ch->dyn_ctrl != mb->ctrl_port)
            iorq_unassign_device_port(ch->dyn_ctrl, cdev);
        if (mb->flags & CHANNEL_F_RO_CTRL) {
            iorq_unassign_device_port(mb->ctrl_port, cdev);
            iorq_assign(mb->ctrl_port, IORQ_READ, cdev);
        } else {
            iorq_assign(mb->ctrl_port, IORQ_RW, cdev);
        }
        ch->dyn_ctrl = mb->ctrl_port;
    }

    if (mb->data_port != 0xff) {
        if (ch->dyn_data != 0xff && ch->dyn_data != mb->data_port)
            iorq_unassign_device_port(ch->dyn_data, ddev);
        iorq_assign(mb->data_port, IORQ_RW, ddev);
        ch->dyn_data = mb->data_port;
    }

    ch->type = mb->type;
    ch->unit = mb->type == CHANNEL_NONE ? 0 : mb->unit;
    ch->flags = mb->flags & (CHANNEL_F_RO_CTRL | CHANNEL_F_AUTO_RESET);
    ch->reg = mb->reg;

    if (ch->type == CHANNEL_ACIA)
        acia_control(ch->unit, ch->reg);

    if (ch->flags & CHANNEL_F_AUTO_RESET) {
        if (ch->type == CHANNEL_UART)
            acia_uart_control(ch->unit, 0x01);
        else if (ch->type == CHANNEL_FAT)
            fat_chan_control(ch->unit, 0x01);
    }

    channel_info(mb);
}

void channel_reset(void)
{
    /* i selects each channel whose dynamic ports must be removed. */
    for (uint8_t i = 0; i < CHANNEL_COUNT; i++) {
        chan_state_t* ch = &channels[i]; /* The selected channel's live binding. */
        device_type cdev = ctl_dev(i); /* Control endpoint ID for port lookups. */
        device_type ddev = dat_dev(i); /* Data endpoint ID for port lookups. */

        if (ch->dyn_ctrl != 0xff)
            iorq_unassign_device_port(ch->dyn_ctrl, cdev);
        if (ch->dyn_data != 0xff)
            iorq_unassign_device_port(ch->dyn_data, ddev);
        channels[i] = default_channels[i];
    }
    iorq_restore_defaults();
}
