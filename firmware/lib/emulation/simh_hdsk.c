/** @file
 * @ingroup guest
 * @brief SIMH FDh hard disk protocol for RomWBW and AltairZ80 images.
 */
#include "simh_hdsk.h"

#if FEAT_SIMH_HDSK
#include <stddef.h>
#include <string.h>
#include "compiler.h"
#include "diskimg.h"
#include "harvard.h"
#include "io.h"
#include "memory.h"

enum {
    HDSK_IDLE, HDSK_RESET, HDSK_READ, HDSK_WRITE, HDSK_PARAM
};

/* Standard AltairZ80 geometry: 2048 tracks, 32 128-byte sectors/track,
 * six reserved tracks, 4096-byte allocation blocks, PSH/PHM zero. */
#if FEAT_SIMH_HDSK_ALTAIR
static const uint8_t dpb[] PROGMEM = {
    32, 0, 5, 31, 1, 0xf9, 7, 0xff, 3, 0xff,
    0, 0, 0, 6, 0, 0, 0, 128, 0
};
#endif

static uint8_t command, position, status;
static uint8_t unit, sector;
#if FEAT_SIMH_HDSK_ALTAIR
static bool altair;
#endif
static uint16_t track, address;
static uint8_t payload[DISKIMG_BLOCK_SIZE];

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

static uint32_t block_number(void)
{
#if FEAT_SIMH_HDSK_ALTAIR
    if (altair)
        return track * 8u + (sector >> 2);
#endif
    return ((uint32_t)track << 8) | sector;
}

#if FEAT_SIMH_HDSK_ALTAIR
static uint16_t record_offset(void)
{
    return (sector & 3u) * DISKIMG_HDSK_SIZE;
}

/* Keep the staged record separate while reading the current block on IN.
 * This preserves any intervening writes to adjacent records. */
static NOINLINE uint8_t write_record(void)
{
    uint8_t record[DISKIMG_HDSK_SIZE];
    memcpy(record, payload, sizeof record);
    uint32_t lba = block_number();
    if (diskimg_read_block(unit, lba, payload) != DISKIMG_OK)
        return 1;
    memcpy(payload + record_offset(), record, sizeof record);
    return diskimg_write_block(unit, lba, payload) != DISKIMG_OK;
}
#endif

static void prepare_transfer(void)
{
    const diskimg_slot_t* slot = diskimg_get(unit);
    if (mem_type == MEM_NONE || !diskimg_is_hdsk(slot))
        return;
    uint16_t size = DISKIMG_BLOCK_SIZE;
    uint16_t offset = 0;
#if FEAT_SIMH_HDSK_ALTAIR
    altair = slot->hdsk_simh;
    if (altair) {
        if (track >= 2048 || sector >= 32u)
            return;
        size = DISKIMG_HDSK_SIZE;
        offset = record_offset();
    } else
#endif
    if (track >= DISKIMG_HDSK_ROMWBW_TRACKS)
        return;
    if (address > UINT16_MAX - (size - 1u))
        return;

    if (command == HDSK_WRITE) {
        if (slot->readonly)
            return;
        /* Closing this slot invalidates the staged data before status IN. */
        mem_read16(address, payload, size);
    } else {
        if (diskimg_read_block(unit, block_number(), payload) != DISKIMG_OK)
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
                result = write_record();
            else
#endif
                result = diskimg_write_block(unit, block_number(), payload) != DISKIMG_OK;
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
            unit = data < DISKIMG_NUM_DRIVES - 1 ? data + 1 : UINT8_MAX;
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
        const diskimg_slot_t* slot = data < DISKIMG_NUM_DRIVES - 1 ? diskimg_get(data + 1) : NULL;
        if (diskimg_is_hdsk(slot) && !slot->hdsk_simh) {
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
