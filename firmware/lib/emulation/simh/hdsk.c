/** @file
 * @ingroup guest
 * @brief SIMH FDh hard disk protocol and native 512-byte block disk service.
 */
#include "hdsk.h"

#if FEAT_HARD_DISK
#include <stddef.h>
#include <string.h>
#include "compiler.h"
#include "control.h"
#include "internal.h"
#include "harvard.h"
#include "io.h"
#include "memory.h"

/** @brief Read buffer or staged write data shared by FDh and CTRL/DATA block transfers. */
static uint8_t payload[SIMH_BLOCK_SIZE];

/** @brief Compute the usable 512-byte block count clamped to SIMH_HDSK_MAX_BLOCKS.
 * @param slot Mounted 512-byte hard disk slot.
 * @return Clamped block count.
 */
static uint32_t hdsk_blocks(const simh_image_t *slot)
{
    uint32_t blocks = f_size(&slot->fp) / SIMH_BLOCK_SIZE;
    return blocks > SIMH_HDSK_MAX_BLOCKS ? SIMH_HDSK_MAX_BLOCKS : blocks;
}

/** @brief Read one 512-byte block and copy the requested slice into guest memory.
 * @param slot_num Monitor image slot.
 * @param lba Zero-based 512-byte block number.
 * @param addr Destination address in the current guest mapping.
 * @param offset Byte offset within the 512-byte block.
 * @param size Number of bytes to copy into guest memory.
 * @return True on success.
 */
static bool read_to_guest(uint8_t slot_num, uint32_t lba, uint16_t addr,
                          uint16_t offset, uint16_t size)
{
    if (!sector_read_block(slot_num, lba, payload))
        return false;
    mem_write16(addr, payload + offset, size);
    return true;
}

#if FEAT_SIMH_HDSK
/** @brief Maximum track count for the RomWBW HDSK geometry. */
#define HDSK_ROMWBW_TRACKS (SIMH_HDSK_MAX_BLOCKS / 256)
/** @brief Bytes per record for AltairZ80 HDSK requests. */
#define HDSK_RECORD_SIZE 128u

enum {
    HDSK_IDLE, /**< Wait for a command. */
    HDSK_RESET, /**< Discard the current request. */
    HDSK_READ, /**< Read a sector into guest RAM. */
    HDSK_WRITE, /**< Stage a sector and commit it on status IN. */
    HDSK_PARAM /**< Return AltairZ80 disk parameters. */
};

/** @brief AltairZ80 disk parameter block followed by the sector size.
 * The disk has 2048 tracks of 32 128-byte sectors, six reserved tracks
 * and 4096-byte allocation blocks. PSH and PHM are zero. */
static const uint8_t dpb[] PROGMEM = {
    32, 0, 5, 31, 1, 0xf9, 7, 0xff, 3, 0xff,
    0, 0, 0, 6, 0, 0, 0, 128, 0
};

static uint8_t command; /**< Active FDh command. */
static uint8_t position; /**< Parameter count or one-based reply index. */
static uint8_t status; /**< Transfer result, zero on success. */
static uint8_t unit; /**< Monitor image slot, one above the guest unit. */
static uint8_t params[6]; /**< Raw FDh operands: unit, sector, track LE, address LE. */
static bool altair; /**< Transfer a 128-byte record within a 512-byte block. */

void simh_hdsk_reset(void)
{
    command = HDSK_IDLE;
    position = 0;
    status = 1;
}

void simh_hdsk_closed(uint8_t slot)
{
    /* Keep consuming any remaining parameters, but never let a replacement
     * image inherit the request, even if it has the same geometry. */
    if (unit == slot) {
        unit = UINT8_MAX;
        status = 1;
    }
}

/** @brief Map the current track and sector to a disk image block.
 * @return Zero-based 512-byte block number for the selected geometry.
 */
static uint32_t block_number(void)
{
    uint16_t track = control_get_u16(params + 2);
    uint8_t sector = params[1];
    if (altair)
        return track * 8u + (sector >> 2);
    return ((uint32_t)track << 8) | sector;
}

/** @brief Locate an AltairZ80 record inside its containing block.
 * @return Byte offset of the selected 128-byte record.
 */
static uint16_t record_offset(void)
{
    return (params[1] & 3u) * HDSK_RECORD_SIZE;
}

/** @brief Commit the staged AltairZ80 record when the guest reads status.
 * Reread the block on IN to preserve intervening writes to adjacent records.
 * @return HDSK status, zero on success or one on a read or write failure.
 */
static NOINLINE uint8_t commit_record(void)
{
    uint8_t record[HDSK_RECORD_SIZE];
    memcpy(record, payload, sizeof record);
    uint32_t lba = block_number();
    if (!sector_read_block(unit, lba, payload))
        return 1;
    memcpy(payload + record_offset(), record, sizeof record);
    return !sector_write_block(unit, lba, payload);
}

/** @brief Validate a complete request and transfer data while the AVR owns the bus.
 * Reads fill guest memory immediately. Writes stay in the payload buffer
 * until the guest reads status. Only a successful transfer clears the error.
 */
static void prepare_transfer(void)
{
    const simh_image_t* slot = simh_image_get(unit);
    if (mem_type == MEM_NONE || !image_is_hdsk(slot))
        return;
    uint16_t size = SIMH_BLOCK_SIZE;
    uint16_t offset = 0;
    uint16_t track = control_get_u16(params + 2);
    uint16_t address = control_get_u16(params + 4);
    altair = slot->hdsk_simh;
    if (altair) {
        if (track >= 2048 || params[1] >= 32u)
            return;
        size = HDSK_RECORD_SIZE;
        offset = record_offset();
    } else if (track >= HDSK_ROMWBW_TRACKS)
        return;
    if (address > UINT16_MAX - (size - 1u))
        return;

    if (command == HDSK_WRITE) {
        if (slot->readonly)
            return;
        /* Closing this slot invalidates the staged data before status IN. */
        mem_read16(address, payload, size);
    } else if (!read_to_guest(unit, block_number(), address, offset, size)) {
        return;
    }
    status = 0;
}

/* Keep the cold controller commands out of the per-byte I/O dispatcher. */
NOINLINE uint8_t simh_hdsk_read(void)
{
    if (position == 6 && (command == HDSK_READ || command == HDSK_WRITE)) {
        uint8_t result = status;
        /* The preceding OUT acquired the bus and staged the write data.
         * Accept only on IN, while the Z80 is held in WAIT, so a reset
         * discards unacknowledged writes. A full sector is flushed on IN. */
        if (!result && command == HDSK_WRITE) {
            if (altair)
                result = commit_record();
            else
                result = !sector_write_block(unit, block_number(), payload);
        }
        simh_hdsk_reset();
        return result;
    }

    if (command == HDSK_PARAM && position) {
        uint8_t value = pgm_read_byte(dpb + position - 1);
        if (position++ == sizeof dpb)
            simh_hdsk_reset();
        return value;
    }

    simh_hdsk_reset();
    return 1;
}

NOINLINE void simh_hdsk_write(uint8_t data)
{
    if ((command == HDSK_READ || command == HDSK_WRITE) && position < 6) {
        params[position] = data;
        if (position == 0)
            /* Slot zero is reserved for the Altair boot floppy. */
            unit = data < SIMH_IMAGE_COUNT - 1 ? data + 1 : UINT8_MAX;
        else if (position == 5) {
            status = 1;
            iorq_schedule_dma(prepare_transfer);
        }
        position++;
        return;
    }
    if (command == HDSK_PARAM && !position) {
        /* The default DPB is also returned for an unattached drive. */
        const simh_image_t* slot = data < SIMH_IMAGE_COUNT - 1 ? simh_image_get(data + 1) : NULL;
        if (image_is_hdsk(slot) && !slot->hdsk_simh) {
            simh_hdsk_reset();
            return;
        }
        position = 1;
        return;
    }
    simh_hdsk_reset();
    if (data >= HDSK_READ && data <= HDSK_PARAM)
        command = data;
}
#endif /* FEAT_SIMH_HDSK */

#if FEAT_BLOCK_DISK
void block_control_info(uint8_t unit, uint8_t record[5])
{
    memset(record, 0, 5);
    if (unit >= 7)
        return;
    const simh_image_t *slot = simh_image_get(unit + 1);
    if (!image_is_hdsk(slot))
        return;
#if FEAT_SIMH_HDSK
    if (slot->hdsk_simh) {
        record[4] = 4;
        return;
    }
#endif
    uint32_t raw_blocks = f_size(&slot->fp) / SIMH_BLOCK_SIZE;
    if (!raw_blocks)
        return;
    record[4] = 1 | (slot->readonly ? 2 : 0) | (raw_blocks > SIMH_HDSK_MAX_BLOCKS ? 8 : 0);
    control_put_u32(record, raw_blocks > SIMH_HDSK_MAX_BLOCKS ? SIMH_HDSK_MAX_BLOCKS : raw_blocks);
}

uint8_t block_control_execute(uint8_t cmd, const uint8_t *operands)
{
#if FEAT_SIMH_HDSK
    simh_hdsk_reset();
#endif
    uint8_t slot_num = (cmd & 7u) + 1u;
    bool write = cmd >= CTRL_CMD_BLK_WRITE;
    const simh_image_t *slot = simh_image_get(slot_num);
    if (mem_type == MEM_NONE || !image_is_hdsk(slot))
        return CTRL_ERR_IO;
#if FEAT_SIMH_HDSK
    if (slot->hdsk_simh)
        return CTRL_ERR_IO;
#endif
    if (write && slot->readonly)
        return CTRL_ERR_READONLY;
    uint32_t lba = control_get_u32(operands) & 0x7fffffffUL;
    uint16_t addr = control_get_u16(operands + 4);
    if (lba >= hdsk_blocks(slot))
        return CTRL_ERR_RANGE;
    if (addr > UINT16_MAX - (SIMH_BLOCK_SIZE - 1u))
        return CTRL_ERR_IO;
    if (write) {
        mem_read16(addr, payload, SIMH_BLOCK_SIZE);
        return sector_write_block(slot_num, lba, payload) ? CTRL_ERR_NONE : CTRL_ERR_IO;
    }
    return read_to_guest(slot_num, lba, addr, 0, SIMH_BLOCK_SIZE) ? CTRL_ERR_NONE : CTRL_ERR_IO;
}
#endif /* FEAT_BLOCK_DISK */
#endif /* FEAT_HARD_DISK */
