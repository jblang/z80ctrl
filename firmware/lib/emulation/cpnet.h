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
 * @brief CP/NET 1.2 & 3.0 server protocol engine on FatFs.
 */

#ifndef EMULATION_CPNET_H
/** @brief Include guard for the CP/NET server and DMA transport. */
#define EMULATION_CPNET_H

#include <stdbool.h>
#include <stdint.h>

#include "cpmfs.h"

/** @brief Directory exports addressable as drive A: through H:. */
#define CPNET_MAX_DRIVES 8
/** @brief Capacity of a resolved export path, including its NUL. */
#define CPNET_ROOT_MAX   CPMFS_ROOT_MAX

/** @brief Request packet format byte. */
#define CPNET_FMT_REQ 0x00
/** @brief Response packet format byte. */
#define CPNET_FMT_RSP 0x01
/** @brief Server node ID carried in reply headers. */
#define CPNET_SERVER_ID 0x00
/** @brief Client ID used for a request from node zero or FFh at network initialization. */
#define CPNET_DEFAULT_CLIENT_ID 0xFE

/** @brief DMA opcode for submitting a request packet. */
#define CPNET_DMA_SEND 0xC0
/** @brief DMA opcode for retrieving the pending response. */
#define CPNET_DMA_RECV 0xC1

/** @brief NET_INFO output flag indicating that the drive is mounted. */
#define CPNET_MOUNTED (1u << 0)
/** @brief Request read-only on NET_MOUNT and report it on NET_INFO. */
#define CPNET_RO      (1u << 1)
/** @brief Unmount the specified export instead of mounting a path. FFh selects all drives. */
#define CPNET_UNMOUNT (1u << 7)

/** @brief FAT directory exported as a CP/NET drive. */
typedef struct {
    char root[CPNET_ROOT_MAX]; /**< Resolved directory used as the drive root. */
    bool mounted;             /**< Whether this slot has an export. */
    bool readonly;            /**< Whether the server rejects mutations on this drive. */
} cpnet_drive_t;

/** @brief CP/NET packet storage with a five-byte header and a variable-length payload.
 * SEND copies the request from guest RAM and RECV copies back only the header
 * and the actual response payload.
 * @see @ref mailbox_field_labels
 */
typedef struct __attribute__((packed)) {
    uint8_t fmt;        /**< Input/output (+0). Packet format, 00h request or 01h response. */
    uint8_t did;        /**< Input/output (+1). Destination node ID. */
    uint8_t sid;        /**< Input/output (+2). Source node ID. */
    uint8_t fnc;        /**< Input/output (+3). BDOS or CP/NET function number, echoed in the reply. */
    uint8_t siz;        /**< Input/output (+4). Payload length minus one, 00h–FFh. */
    uint8_t msg[256];   /**< Input/output (+5-260). Space for 1–256 payload bytes. */
} cpnet_msg_t;

/** @brief Six-byte mailbox for CP/NET directory mounts and queries.
 * @see @ref mailbox_field_labels
 */
typedef struct __attribute__((packed)) {
    uint8_t status;     /**< Output (+0). FatFs result, zero on success. */
    uint8_t drive;      /**< Input (+1). Server drive 0–7 for A:–H:, or FFh to unmount all. */
    uint8_t flags;      /**< Input/output (+2). Mount options or the flags reported by NET_INFO. */
    uint8_t maxlen;     /**< Input (+3). NET_INFO path capacity, including the NUL. */
    /** Input (+4-5). Guest address. NET_MOUNT reads the path there.
     * NET_INFO writes its result to the supplied address.
     */
    uint16_t pathaddr;
} cpnet_mount_mailbox_t;

_Static_assert(sizeof(cpnet_msg_t) == 261, "CP/NET message layout");
_Static_assert(sizeof(cpnet_mount_mailbox_t) == 6, "cpnet_mount_mailbox_t size");

#if DEBUG_CPNET
/** @brief Enable request and response header diagnostics. */
extern uint8_t cpnet_debug;
#endif

/** @brief Process a CP/NET request and prepare its response in place.
 * @param[in,out] pkt Request packet with the encoded payload length and space for a full
 * reply.
 * @return True when a reply is available. Network shutdown returns false.
 */
bool cpnet_dispatch(cpnet_msg_t* pkt);

/** @brief Discard any pending DMA reply.
 * The mount table and login metadata are held separately.
 */
void cpnet_dma_reset(void);
/** @brief Read a request packet and replace the pending DMA reply.
 * @param addr Guest address of the packet. The AVR owns the bus and uses the current guest
 * mapping.
 * An out-of-range header or payload leaves no pending reply.
 */
void cpnet_dma_send(uint16_t addr);
/** @brief Copy the pending DMA reply to guest RAM and consume it.
 * @param addr Destination in the current guest mapping. Call with the AVR holding the bus.
 * A reply that cannot fit is discarded. An absent reply leaves the buffer untouched.
 */
void cpnet_dma_recv(uint16_t addr);

/** @brief Borrow metadata for an exported drive.
 * @param drive Zero-based drive number.
 * @return Mounted drive entry, or NULL for an empty or invalid slot.
 */
const cpnet_drive_t* cpnet_get_drive(uint8_t drive);
/** @brief Export a FAT directory from the monitor.
 * @param drive Zero-based drive number, 0 through 7.
 * @param path Directory path. Relative paths start at the current FAT directory.
 * @param readonly Protect the export from writes until remounted.
 * @return True on success. Errors are printed at the monitor.
 */
bool cpnet_mount(uint8_t drive, const char* path, bool readonly);
/** @brief Remove one directory export and close shared file and search state.
 * @param drive Drive number, 0 through 7.
 */
void cpnet_unmount(uint8_t drive);
/** @brief Close shared file and search state and clear all directory exports.
 */
void cpnet_unmount_all(void);
/** @brief Print each exported drive's root path and write-protection state.
 */
void cpnet_list_mounts(void);

/** @brief Mount or remove an export from a guest mailbox.
 * Call with the AVR owning the bus. A relative path uses the current export as its base,
 * or the FAT working directory for a new export.
 * @param[in,out] mb Drive, mount flags and optional guest path address, with FatFs status
 * returned.
 */
void cpnet_dma_mount(cpnet_mount_mailbox_t* mb);
/** @brief Report a drive's export flags and optionally copy its path to guest RAM.
 * Call with the AVR owning the bus when a path buffer is supplied.
 * @param[in,out] mb Drive and optional guest buffer, with flags and FatFs status returned.
 */
void cpnet_dma_info(cpnet_mount_mailbox_t* mb);

#endif
