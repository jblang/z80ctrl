/** @file
 * @ingroup guest
 * @brief SIMH FDh hard disk protocol for RomWBW and AltairZ80 images.
 */
#include "hdsk.h"

#if FEAT_SIMH_HDSK
#include <stddef.h>
#include <string.h>
#include "compiler.h"
#include "internal.h"
#include "harvard.h"
#include "io.h"
#include "memory.h"

/** @brief Maximum track count for the RomWBW HDSK geometry. */
#define HDSK_ROMWBW_TRACKS 8192u
/** @brief Bytes per record for AltairZ80 HDSK requests. */
#define HDSK_RECORD_SIZE 128u

enum {
    HDSK_IDLE, /**< Wait for a command. */
    HDSK_RESET, /**< Discard the current request. */
    HDSK_READ, /**< Read a sector into guest RAM. */
    HDSK_WRITE, /**< Stage a sector and commit it on status IN. */
    HDSK_PARAM /**< Return AltairZ80 disk parameters. */
};

#if FEAT_SIMH_HDSK_ALTAIR
/** @brief AltairZ80 disk parameter block followed by the sector size.
 * The disk has 2048 tracks of 32 128-byte sectors, six reserved tracks
 * and 4096-byte allocation blocks. PSH and PHM are zero. */
static const uint8_t dpb[] PROGMEM = {
    32, 0, 5, 31, 1, 0xf9, 7, 0xff, 3, 0xff,
    0, 0, 0, 6, 0, 0, 0, 128, 0
};
#endif

static uint8_t command; /**< Active FDh command. */
static uint8_t position; /**< Parameter count or one-based reply index. */
static uint8_t status; /**< Transfer result, zero on success. */
static uint8_t unit; /**< Monitor image slot, one above the guest unit. */
static uint8_t sector; /**< Zero-based sector on the track. */
#if FEAT_SIMH_HDSK_ALTAIR
static bool altair; /**< Transfer a 128-byte record within a 512-byte block. */
#endif
static uint16_t track; /**< Zero-based disk track. */
static uint16_t address; /**< Guest buffer address in the current mapping. */
static uint8_t payload[SIMH_BLOCK_SIZE]; /**< Read buffer or staged data awaiting status IN. */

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
#if FEAT_SIMH_HDSK_ALTAIR
    if (altair)
        return track * 8u + (sector >> 2);
#endif
    return ((uint32_t)track << 8) | sector;
}

#if FEAT_SIMH_HDSK_ALTAIR
/** @brief Locate an AltairZ80 record inside its containing block.
 * @return Byte offset of the selected 128-byte record.
 */
static uint16_t record_offset(void)
{
    return (sector & 3u) * HDSK_RECORD_SIZE;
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
#endif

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
#if FEAT_SIMH_HDSK_ALTAIR
    altair = slot->hdsk_simh;
    if (altair) {
        if (track >= 2048 || sector >= 32u)
            return;
        size = HDSK_RECORD_SIZE;
        offset = record_offset();
    } else
#endif
    if (track >= HDSK_ROMWBW_TRACKS)
        return;
    if (address > UINT16_MAX - (size - 1u))
        return;

    if (command == HDSK_WRITE) {
        if (slot->readonly)
            return;
        /* Closing this slot invalidates the staged data before status IN. */
        mem_read16(address, payload, size);
    } else {
        if (!sector_read_block(unit, block_number(), payload))
            return;
        mem_write16(address, payload + offset, size);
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
#if FEAT_SIMH_HDSK_ALTAIR
            if (altair)
                result = commit_record();
            else
#endif
                result = !sector_write_block(unit, block_number(), payload);
        }
        simh_hdsk_reset();
        return result;
    }

#if FEAT_SIMH_HDSK_ALTAIR
    if (command == HDSK_PARAM && position) {
        uint8_t value = pgm_read_byte(dpb + position - 1);
        if (position++ == sizeof dpb)
            simh_hdsk_reset();
        return value;
    }
#endif

    simh_hdsk_reset();
    return 1;
}

NOINLINE void simh_hdsk_write(uint8_t data)
{
    if ((command == HDSK_READ || command == HDSK_WRITE) && position < 6) {
        switch (position++) {
        case 0:
            /* Slot zero is reserved for the Altair boot floppy. */
            unit = data < SIMH_IMAGE_COUNT - 1 ? data + 1 : UINT8_MAX;
            break;
        case 1: sector = data; break;
        case 2: track = data; break;
        case 3: track |= (uint16_t)data << 8; break;
        case 4: address = data; break;
        case 5:
            address |= (uint16_t)data << 8;
            status = 1;
            iorq_schedule_dma(prepare_transfer);
            break;
        }
        return;
    }
#if FEAT_SIMH_HDSK_ALTAIR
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
#endif
    simh_hdsk_reset();
    if (data >= HDSK_READ && data <=
#if FEAT_SIMH_HDSK_ALTAIR
             HDSK_PARAM)
#else
             HDSK_WRITE)
#endif
        command = data;
}
#endif
