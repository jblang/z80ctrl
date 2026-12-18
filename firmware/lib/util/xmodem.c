/*
 * Copyright 2001-2010 Georges Menie (www.menie.org)
 * All rights reserved.
 *
 * Ymodem support Copyright 2018-2023 J.B. Langston
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 *     * Redistributions of source code must retain the above copyright
 *       notice, this list of conditions and the following disclaimer.
 *     * Redistributions in binary form must reproduce the above copyright
 *       notice, this list of conditions and the following disclaimer in the
 *       documentation and/or other materials provided with the distribution.
 *     * Neither the name of the University of California, Berkeley nor the
 *       names of its contributors may be used to endorse or promote products
 *       derived from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE REGENTS AND CONTRIBUTORS BE LIABLE FOR ANY
 * DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
 * ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/**
 * @file
 * @ingroup utilities
 * @brief X and Y modem transmit and receive functions.
 */

#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <util/crc16.h>
#include <util/delay.h>

#include "compiler.h"
#include "xmodem.h"
#include "ffwrap.h"
#include "fat.h"

#include "avr_uart.h"

/** @brief Start byte for a 128-byte payload. */
#define SOH 0x01
/** @brief Start byte for a 1024-byte payload. */
#define STX 0x02
/** @brief End-of-transfer marker. */
#define EOT 0x04
/** @brief Positive acknowledgment of a packet or transfer. */
#define ACK 0x06
/** @brief Negative acknowledgment or request to use checksums. */
#define NAK 0x15
/** @brief Cancellation byte. */
#define CAN 0x18
/** @brief First padding byte in a final short transmit block. */
#define CTRLZ 0x1A

/** @brief Packet retry limit. */
#define MAXRETRANS 25
/** @brief Timeout limit for one synchronization phase. */
#define MAX_SYNC_RETRIES 16
/** @brief Select 1024-byte transmit packets in the standard build. */
#define TRANSMIT_XMODEM_1K

int modem_read_byte(uint16_t timeout)
{
    while (uart_testrx(0) == 0) {
        _delay_ms(1);
        if (timeout) {
            if (--timeout == 0)
                return -2;
        }
    }

    return uart_getc(0);
}

void modem_put_byte(uint8_t c)
{
    uart_putc(0, c);
}

/** @brief Compute the protocol CRC-16 starting at zero.
 * @param buf Readable payload bytes.
 * @param len Nonnegative number of bytes to check.
 * @return XMODEM CRC-16.
 */
uint16_t crc16(const uint8_t* buf, int len)
{
    /* Running XMODEM CRC. */
    uint16_t crc = 0;
    while (len--)
        crc = _crc_xmodem_update(crc, *buf++);
    return crc;
}

/** @brief Sum packet payload bytes modulo 256.
 * @param buf Payload start.
 * @param sz Payload size in bytes.
 * @return Eight-bit checksum.
 */
static uint8_t checksum(const uint8_t* buf, int sz)
{
    /* Running modulo-256 checksum. */
    uint8_t cks = 0;
    /* Payload index. */
    for (int i = 0; i < sz; ++i)
        cks += buf[i];
    return cks;
}

/** @brief Verify the trailer following a packet payload.
 * @param crc Nonzero to use a two-byte big-endian CRC, zero for a single-byte checksum.
 * @param buf Payload followed by its trailer.
 * @param sz Payload size in bytes.
 * @return Nonzero for a match.
 */
static int check(int crc, const uint8_t* buf, int sz)
{
    if (crc) {
        /* CRC computed over the payload. */
        uint16_t calc = crc16(buf, sz);
        /* CRC decoded from the packet trailer. */
        uint16_t tcrc = ((uint16_t)buf[sz] << 8) | buf[sz + 1];
        return calc == tcrc;
    }
    return checksum(buf, sz) == buf[sz];
}

/** @brief Discard incoming bytes until UART 0 has been quiet for one second.
 */
static void flushinput(void)
{
    while (modem_read_byte(1000) >= 0)
        ;
}

/** @brief Drain pending UART input and send three cancellation bytes.
 */
static void cancel(void)
{
    flushinput();
    modem_put_byte(CAN);
    modem_put_byte(CAN);
    modem_put_byte(CAN);
}

/*
Reference: http://pauillac.inria.fr/~doligez/zmodem/ymodem.txt

           Figure 4.  YMODEM Batch Transmission Session (2 files)

           SENDER                                  RECEIVER
                                                   "sb foo.c baz.c<CR>"
           "sending in batch mode etc."
                                                   C (command:rb)
           SOH 00 FF foo.c NUL[123] CRC CRC
                                                   ACK
                                                   C
           SOH 01 FE Data[128] CRC CRC
                                                   ACK
           SOH 02 FC Data[128] CRC CRC
                                                   ACK
           SOH 03 FB Data[100] CPMEOF[28] CRC CRC
                                                   ACK
           EOT
                                                   NAK
           EOT
                                                   ACK
                                                   C
           SOH 00 FF baz.c NUL[123] CRC CRC
                                                   ACK
                                                   C
           SOH 01 FB Data[100] CPMEOF[28] CRC CRC
                                                   ACK
           EOT
                                                   NAK
           EOT
                                                   ACK
                                                   C
           SOH 00 FF NUL[128] CRC CRC
                                                   ACK
 */

/** @brief Phase of the X/Ymodem receive state machine. */
enum {
    RX_INITIAL, /**< Waiting for the first packet or an empty XMODEM transfer. */
    RX_XMODEM_DATA, /**< Receiving XMODEM data. */
    RX_YMODEM_FIRST_DATA, /**< YMODEM header acknowledged while waiting for the first data packet. */
    RX_YMODEM_DATA, /**< Receiving YMODEM data. */
    RX_YMODEM_EOT, /**< Waiting for the second YMODEM EOT. */
    RX_YMODEM_NEXT, /**< Waiting for the next YMODEM header or empty batch terminator. */
};

/** @brief Read and validate a numbered packet after consuming its start byte.
 * @param packet Buffer for two sequence bytes, size payload bytes, and the trailer.
 * @param size Payload size in bytes.
 * @param crc Select CRC in place of a checksum.
 * @return True if all bytes arrive and both sequence complement and integrity check are
 * valid.
 */
static bool receive_packet(uint8_t* packet, int size, bool crc)
{
    /* Number of remaining bytes in the packet after the start marker. */
    int length = 2 + size + (crc ? 2 : 1);
    /* Packet byte position. */
    for (int i = 0; i < length; i++) {
        /* Received raw byte or timeout result. */
        int c = modem_read_byte(1000);
        if (c < 0)
            return false;
        packet[i] = c;
    }
    return (packet[0] ^ packet[1]) == UINT8_MAX && check(crc, packet + 2, size);
}

bool modem_file_info(const uint8_t* payload, size_t length,
                     bool* size_known, FSIZE_t* size)
{
    /* One-past-end pointer for the header payload. */
    const uint8_t* end = payload + length;
    /* Terminating NUL of the pathname. */
    const uint8_t* name_end = memchr(payload, 0, length);
    if (!name_end)
        return false;

    *size_known = false;
    *size = 0;
    /* Cursor in the optional size and metadata field. */
    const uint8_t* field = name_end + 1;
    if (field == end || *field == 0)
        return true;
    /* Terminating NUL of that field. */
    const uint8_t* field_end = memchr(field, 0, end - field);
    if (!field_end)
        return false;

    while (*field == ' ')
        field++;
    if (field == field_end)
        return true;
    if (*field < '0' || *field > '9')
        return false;

    /* strtoul stops within the NUL-terminated field checked above. */
    char* tail;
    errno = 0;
    unsigned long value = strtoul((const char*)field, &tail, 10);
    if (errno == ERANGE || value > (FSIZE_t)-1 || (*tail != 0 && *tail != ' '))
        return false;
    *size = value;
    *size_known = true;
    return true;
}

/** @brief Create or truncate the destination for the next incoming file.
 * @param file FatFs handle to open.
 * @param name Default name from the header or XMODEM fallback.
 * @param argc Number of overrides.
 * @param argv Paths supplied by the caller.
 * @param next_arg Index of the next override, advanced when used.
 * @return True if the file opened.
 */
static bool open_receive_file(FIL* file, const char* name, int argc, char* argv[], int* next_arg)
{
    if (*next_arg < argc)
        name = argv[(*next_arg)++];
    return fat_guard_mutation(name, true) == FR_OK &&
        f_open(file, name, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK;
}

/** @brief Trim padding when a YMODEM length is available and close the file.
 * @param file Open receive file.
 * @param size_known Whether an exact length was advertised.
 * @param size Advertised length.
 * @return Length, truncate, or close result. A file shorter than advertised yields
 * FR_INT_ERR.
 */
static FRESULT finish_receive_file(FIL* file, bool size_known, FSIZE_t size)
{
    /* Result of validating or truncating the final file length. */
    FRESULT fr = FR_OK;
    if (size_known && f_tell(file) != size) {
        if (f_tell(file) < size) {
            fr = FR_INT_ERR;
        } else {
            fr = f_lseek(file, size);
            if (fr == FR_OK)
                fr = f_truncate(file);
        }
    }
    /* Result of closing the receive file even when length processing failed. */
    FRESULT close_result = f_close(file);
    return fr == FR_OK ? close_result : fr;
}

/** @brief Accumulate packet payload counts without signed overflow.
 * @param total Nonnegative running total.
 * @param bytes Bytes to add.
 * @return New total saturated at INT_MAX.
 */
static int add_transfer_bytes(int total, UINT bytes)
{
    if (bytes > (UINT)(INT_MAX - total))
        return INT_MAX;
    return total + bytes;
}

/** @brief Run the X/YMODEM receiver with the packet outside its stack frame.
 * @param argc Number of local filename overrides.
 * @param argv Local filename overrides in transfer order.
 * @param packet Storage for the sequence bytes, payload and trailer.
 * @return Byte count or an error as for xm_receive().
 */
static NOINLINE int receive_files(int argc, char* argv[], uint8_t* packet)
{
    /* Data window inside the receive packet. */
    const uint8_t* payload = packet + 2;
    /* Current protocol phase. */
    uint8_t state = RX_INITIAL;
    /* Pending synchronization byte, or zero to wait without sending one. */
    uint8_t request = 'C';
    /* Next data block number, modulo 256. */
    uint8_t expected = 1;
    /* Current receive integrity check. */
    bool crc = true;
    /* Consecutive synchronization timeouts and remaining packet retries. */
    uint8_t timeouts = 0, retries = MAXRETRANS;
    /* Accepted payload bytes and index of the next local filename override. */
    int total = 0, next_arg = 0;
    /* Failure code returned after protocol and file cleanup. */
    int result;

    /* Handle of the current receive destination. */
    FIL file;
    /* Whether receive cleanup must close the destination. */
    bool file_open = false;
    /* Whether the current YMODEM header specifies a length. */
    bool size_known = false;
    /* Advertised size of the current YMODEM file. */
    FSIZE_t size = 0;

    flushinput();
    for (;;) {
        if (request)
            modem_put_byte(request);
        /* Incoming start marker or synchronization byte, or timeout. */
        int c = modem_read_byte(10000);
        if (c < 0) {
            if (++timeouts < MAX_SYNC_RETRIES)
                continue;
            if (request == 'C' && state == RX_INITIAL) {
                request = NAK;
                crc = false;
                timeouts = 0;
                continue;
            }
            result = -2; // Synchronization failure.
            break;
        }

        timeouts = 0;
        if (c == CAN) {
            c = modem_read_byte(1000);
            if (c == CAN) {
                result = -1; // Remote cancellation.
                break;
            }
        }

        if (c == EOT) {
            request = 0;
            if (state == RX_YMODEM_FIRST_DATA || state == RX_YMODEM_DATA) {
                state = RX_YMODEM_EOT;
                modem_put_byte(NAK);
                continue;
            }
            if (state == RX_YMODEM_NEXT) {
                // The sender missed the previous EOT acknowledgment.
                modem_put_byte(ACK);
                request = crc ? 'C' : NAK;
                continue;
            }
            if (state == RX_INITIAL) {
                if (!open_receive_file(&file, "NONAME", argc, argv, &next_arg)) {
                    result = -4;
                    break;
                }
                file_open = true;
            }
            /* File length and close result at EOT. */
            FRESULT fr = finish_receive_file(&file, size_known, size);
            file_open = false;
            if (fr != FR_OK) {
                result = -4;
                break;
            }
            if (state == RX_YMODEM_EOT) {
                modem_put_byte(ACK);
                state = RX_YMODEM_NEXT;
                retries = MAXRETRANS;
                request = crc ? 'C' : NAK;
                continue;
            }
            flushinput();
            modem_put_byte(ACK);
            return total;
        }

        /* Payload length implied by the start marker, or zero for an invalid marker. */
        int block_size = c == SOH ? 128 : c == STX ? 1024 : 0;
        if (block_size == 0)
            goto reject;
        request = 0;
        if (!receive_packet(packet, block_size, crc))
            goto reject;

        /* Packet number from the verified header. */
        uint8_t number = packet[0];
        if ((state == RX_INITIAL || state == RX_YMODEM_NEXT) && number == 0) {
            if (payload[0] == 0) {
                flushinput();
                modem_put_byte(ACK);
                return total;
            }
            if (!modem_file_info(payload, block_size, &size_known, &size))
                goto reject;
            if (!open_receive_file(&file, (const char*)payload, argc, argv, &next_arg)) {
                result = -4;
                break;
            }
            file_open = true;
            state = RX_YMODEM_FIRST_DATA;
            expected = 1;
            retries = MAXRETRANS;
            modem_put_byte(ACK);
            request = crc ? 'C' : NAK;
            continue;
        }

        /* Previous block number, which can be acknowledged again after a lost ACK. */
        uint8_t previous = (uint8_t)(expected - 1);
        if ((state == RX_YMODEM_FIRST_DATA || state == RX_YMODEM_DATA ||
             state == RX_XMODEM_DATA) && number == previous) {
            if (--retries == 0) {
                result = -3;
                break;
            }
            modem_put_byte(ACK);
            if (state == RX_YMODEM_FIRST_DATA)
                request = crc ? 'C' : NAK;
            continue;
        }

        if (number != expected || state == RX_YMODEM_EOT || state == RX_YMODEM_NEXT)
            goto reject;

        if (state == RX_INITIAL) {
            if (!open_receive_file(&file, "NONAME", argc, argv, &next_arg)) {
                result = -4;
                break;
            }
            file_open = true;
            state = RX_XMODEM_DATA;
        } else if (state == RX_YMODEM_FIRST_DATA) {
            state = RX_YMODEM_DATA;
        }

        /* Bytes stored in the destination for this payload. */
        UINT written;
        if (ffw_write_exact(&file, payload, block_size, &written) != FR_OK) {
            result = -4;
            break;
        }
        total = add_transfer_bytes(total, written);
        expected++;
        retries = MAXRETRANS;
        modem_put_byte(ACK);
        continue;

    reject:
        if (--retries == 0) {
            result = -3;
            break;
        }
        flushinput();
        if (!request)
            modem_put_byte(NAK);
    }

    if (file_open)
        f_close(&file);
    if (result == -1) {
        flushinput();
        modem_put_byte(ACK);
    } else {
        cancel();
    }
    return result;
}

int xm_receive(int argc, char* argv[])
{
    /* Keep large buffers in the caller so AVR can address the worker's
     * small locals with short frame-relative instructions. */
    uint8_t packet[2 + 1024 + 2];
    return receive_files(argc, argv, packet);
}

/** @brief Wait for the remote receiver to select an integrity check.
 * @param crc Receives true for CRC or false for checksum.
 * @return Zero when ready, -1 for remote cancellation, or -2 on timeout.
 */
static int wait_for_sync(bool* crc)
{
    /* Attempt index for the current phase. */
    for (uint8_t retry = 0; retry < MAX_SYNC_RETRIES; ++retry) {
        /* Incoming start marker or synchronization byte, or timeout. */
        int c = modem_read_byte(10000);
        if (c == 'C') {
            *crc = true;
            return 0;
        }
        if (c == NAK) {
            *crc = false;
            return 0;
        }
        if (c == CAN && modem_read_byte(1000) == CAN) {
            modem_put_byte(ACK);
            flushinput();
            return -1; /* canceled by remote */
        }
    }
    cancel();
    return -2; /* no sync */
}

/** @brief Retry a complete packet until the receiver acknowledges it.
 * @param xbuff Packet including header and trailer.
 * @param pkt_len Number of bytes on the wire.
 * @return One on ACK, -1 on remote cancellation, or -4 after retries are exhausted.
 */
static int send_packet(const uint8_t* xbuff, int pkt_len)
{
    /* Attempt index for the current phase. */
    for (uint8_t retry = 0; retry < MAXRETRANS; ++retry) {
        /* Byte index in the encoded packet. */
        for (int i = 0; i < pkt_len; ++i)
            modem_put_byte(xbuff[i]);
        /* Received raw byte or timeout result. */
        int c = modem_read_byte(1000);
        if (c == ACK)
            return 1;
        if (c == CAN && modem_read_byte(1000) == CAN) {
            modem_put_byte(ACK);
            flushinput();
            return -1; /* canceled by remote */
        }
    }
    cancel();
    return -4; /* xmit error */
}

/** @brief Send an open file using the caller's packet buffer.
 * @param file Source file at the first byte to send.
 * @param xbuff Storage for the header, payload and trailer.
 * @return Byte count or an error as for xm_transmit().
 */
static NOINLINE int send_file(FIL* file, uint8_t* xbuff)
{
    /* Integrity mode negotiated with the receiver. */
    bool crc = false;
    /* Synchronization result returned immediately if negative. */
    int sync = wait_for_sync(&crc);
    if (sync < 0)
        return sync;

#ifdef TRANSMIT_XMODEM_1K
    /* Start marker for the selected transmit packet size. */
    const uint8_t header = STX;
    /* Selected transmit payload size. */
    const int bufsz = 1024;
#else
    /* Start marker for the selected transmit packet size. */
    const uint8_t header = SOH;
    /* Selected transmit payload size. */
    const int bufsz = 128;
#endif
    /* Wire bytes per packet including the selected trailer. */
    const int pkt_len = bufsz + 4 + (crc ? 1 : 0);
    /* Current transmit block number, modulo 256. */
    uint8_t packetno = 1;
    /* Acknowledged payload bytes including final padding. */
    int len = 0;

    for (;;) {
        xbuff[0] = header;
        xbuff[1] = packetno;
        xbuff[2] = ~packetno;
        memset(&xbuff[3], 0, bufsz);
        /* Source bytes read for this block before padding. */
        UINT read;
        if (f_read(file, &xbuff[3], bufsz, &read) != FR_OK) {
            cancel();
            return -4;
        }
        if (read == 0) {
            /* Last EOT reply or a negative timeout. */
            int c = -1;
            /* Attempt index for the current phase. */
            for (uint8_t retry = 0; retry < 10; ++retry) {
                modem_put_byte(EOT);
                if ((c = modem_read_byte(2000)) == ACK)
                    break;
            }
            flushinput();
            return (c == ACK) ? len : -5;
        }
        if (read < (UINT)bufsz)
            xbuff[3 + read] = CTRLZ;
        if (crc) {
            /* CRC over the full padded payload. */
            uint16_t ccrc = crc16(&xbuff[3], bufsz);
            xbuff[bufsz + 3] = (ccrc >> 8) & 0xFF;
            xbuff[bufsz + 4] = ccrc & 0xFF;
        } else {
            xbuff[bufsz + 3] = checksum(&xbuff[3], bufsz);
        }

        /* Packet acknowledgment or cancellation result. */
        int sent = send_packet(xbuff, pkt_len);
        if (sent < 0)
            return sent;
        ++packetno;
        len = add_transfer_bytes(len, bufsz);
    }
}

int xm_transmit(FIL* file)
{
    /* Keep the packet out of send_file's stack frame as in xm_receive. */
    uint8_t packet[1030];
    return send_file(file, packet);
}
