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
 * @file xmodem.c X and Y modem transmit and receive functions
 */

#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <util/crc16.h>
#include <util/delay.h>

#include "ffwrap.h"

#include "avr_uart.h"

#define SOH 0x01
#define STX 0x02
#define EOT 0x04
#define ACK 0x06
#define NAK 0x15
#define CAN 0x18
#define CTRLZ 0x1A

#define MAXRETRANS 25
#define MAX_SYNC_RETRIES 16
#define TRANSMIT_XMODEM_1K

int inbyte(uint16_t timeout) // msec timeout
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

void outbyte(char c)
{
    uart_putc(0, c);
}

uint16_t crc16(const uint8_t* buf, int len)
{
    uint16_t crc = 0;
    while (len--)
        crc = _crc_xmodem_update(crc, *buf++);
    return crc;
}

static int check(int crc, const uint8_t* buf, int sz)
{
    if (crc) {
        uint16_t crc = crc16(buf, sz);
        uint16_t tcrc = ((uint16_t)buf[sz] << 8) | buf[sz + 1];
        if (crc == tcrc)
            return 1;
    } else {
        int i;
        uint8_t cks = 0;
        for (i = 0; i < sz; ++i) {
            cks += buf[i];
        }
        if (cks == buf[sz])
            return 1;
    }

    return 0;
}

static void flushinput(void)
{
    while (inbyte(1000) >= 0)
        ;
}

static void cancel(void)
{
    flushinput();
    outbyte(CAN);
    outbyte(CAN);
    outbyte(CAN);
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

typedef enum {
    RX_INITIAL,
    RX_XMODEM_DATA,
    RX_YMODEM_FIRST_DATA,
    RX_YMODEM_DATA,
    RX_YMODEM_EOT,
    RX_YMODEM_NEXT,
} receive_state;

static bool receive_packet(uint8_t* packet, int size, bool crc)
{
    int length = 2 + size + (crc ? 2 : 1);
    for (int i = 0; i < length; i++) {
        int c = inbyte(1000);
        if (c < 0)
            return false;
        packet[i] = c;
    }
    return (packet[0] ^ packet[1]) == UINT8_MAX && check(crc, packet + 2, size);
}

static bool parse_ymodem_header(const uint8_t* payload, size_t length,
                                bool* size_known, FSIZE_t* size)
{
    const uint8_t* end = payload + length;
    const uint8_t* name_end = memchr(payload, 0, length);
    if (!name_end)
        return false;

    *size_known = false;
    *size = 0;
    const uint8_t* field = name_end + 1;
    if (field == end || *field == 0)
        return true;
    const uint8_t* field_end = memchr(field, 0, end - field);
    if (!field_end)
        return false;

    while (*field == ' ')
        field++;
    if (field == field_end)
        return true;
    if (*field < '0' || *field > '9')
        return false;

    FSIZE_t value = 0;
    do {
        uint8_t digit = *field++ - '0';
        if (value > ((FSIZE_t)-1 - digit) / 10)
            return false;
        value = 10 * value + digit;
    } while (*field >= '0' && *field <= '9');

    if (*field != 0 && *field != ' ')
        return false;
    *size = value;
    *size_known = true;
    return true;
}

static bool open_receive_file(FIL* file, const char* name, int argc, char* argv[], int* next_arg)
{
    if (*next_arg < argc)
        name = argv[(*next_arg)++];
    return f_open(file, name, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK;
}

static FRESULT finish_receive_file(FIL* file, bool size_known, FSIZE_t size)
{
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
    FRESULT close_result = f_close(file);
    return fr == FR_OK ? close_result : fr;
}

static int add_transfer_bytes(int total, UINT bytes)
{
    if (bytes > (UINT)(INT_MAX - total))
        return INT_MAX;
    return total + bytes;
}

int xm_receive(int argc, char* argv[])
{
    uint8_t packet[2 + 1024 + 2];
    const uint8_t* payload = packet + 2;
    receive_state state = RX_INITIAL;
    uint8_t request = 'C';
    uint8_t expected = 1;
    bool crc = true;
    int timeouts = 0, retries = MAXRETRANS;
    int total = 0, next_arg = 0;
    int result;

    FIL file;
    bool file_open = false;
    bool size_known = false;
    FSIZE_t size = 0;

    flushinput();
    for (;;) {
        if (request)
            outbyte(request);
        int c = inbyte(10000);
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
            c = inbyte(1000);
            if (c == CAN) {
                result = -1; // Remote cancellation.
                break;
            }
        }

        if (c == EOT) {
            request = 0;
            if (state == RX_YMODEM_FIRST_DATA || state == RX_YMODEM_DATA) {
                state = RX_YMODEM_EOT;
                outbyte(NAK);
                continue;
            }
            if (state == RX_YMODEM_NEXT) {
                // The sender missed the previous EOT acknowledgment.
                outbyte(ACK);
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
            FRESULT fr = finish_receive_file(&file, size_known, size);
            file_open = false;
            if (fr != FR_OK) {
                result = -4;
                break;
            }
            if (state == RX_YMODEM_EOT) {
                outbyte(ACK);
                state = RX_YMODEM_NEXT;
                retries = MAXRETRANS;
                request = crc ? 'C' : NAK;
                continue;
            }
            flushinput();
            outbyte(ACK);
            return total;
        }

        int block_size = c == SOH ? 128 : c == STX ? 1024 : 0;
        if (block_size == 0)
            goto reject;
        request = 0;
        if (!receive_packet(packet, block_size, crc))
            goto reject;

        uint8_t number = packet[0];
        if ((state == RX_INITIAL || state == RX_YMODEM_NEXT) && number == 0) {
            if (payload[0] == 0) {
                flushinput();
                outbyte(ACK);
                return total;
            }
            if (!parse_ymodem_header(payload, block_size, &size_known, &size))
                goto reject;
            if (!open_receive_file(&file, (const char*)payload, argc, argv, &next_arg)) {
                result = -4;
                break;
            }
            file_open = true;
            state = RX_YMODEM_FIRST_DATA;
            expected = 1;
            retries = MAXRETRANS;
            outbyte(ACK);
            request = crc ? 'C' : NAK;
            continue;
        }

        uint8_t previous = (uint8_t)(expected - 1);
        if ((state == RX_YMODEM_FIRST_DATA || state == RX_YMODEM_DATA ||
             state == RX_XMODEM_DATA) && number == previous) {
            if (--retries == 0) {
                result = -3;
                break;
            }
            outbyte(ACK);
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

        UINT written;
        if (ffw_write_exact(&file, payload, block_size, &written) != FR_OK) {
            result = -4;
            break;
        }
        total = add_transfer_bytes(total, written);
        expected++;
        retries = MAXRETRANS;
        outbyte(ACK);
        continue;

    reject:
        if (--retries == 0) {
            result = -3;
            break;
        }
        flushinput();
        if (!request)
            outbyte(NAK);
    }

    if (file_open)
        f_close(&file);
    if (result == -1) {
        flushinput();
        outbyte(ACK);
    } else {
        cancel();
    }
    return result;
}

int xm_transmit(FIL* file)
{
    uint8_t
        xbuff[1030]; /* 1024 for XModem 1k + 3 head chars + 2 crc + nul */
    int bufsz, crc = -1;
    uint8_t packetno = 1;
    int i, c, len = 0;
    int retry;

    for (;;) {
        for (retry = 0; retry < 16; ++retry) {
            if ((c = inbyte(10000)) >= 0) {
                switch (c) {
                case 'C':
                    crc = 1;
                    goto start_trans;
                case NAK:
                    crc = 0;
                    goto start_trans;
                case CAN:
                    if ((c = inbyte(1000)) == CAN) {
                        outbyte(ACK);
                        flushinput();
                        return -1; /* canceled by remote */
                    }
                    break;
                default:
                    break;
                }
            }
        }
        outbyte(CAN);
        outbyte(CAN);
        outbyte(CAN);
        flushinput();
        return -2; /* no sync */

        for (;;) {
        start_trans:
#ifdef TRANSMIT_XMODEM_1K
            xbuff[0] = STX;
            bufsz = 1024;
#else
            xbuff[0] = SOH;
            bufsz = 128;
#endif
            xbuff[1] = packetno;
            xbuff[2] = ~packetno;
            memset(&xbuff[3], 0, bufsz);
            UINT read;
            if (f_read(file, &xbuff[3], bufsz, &read) != FR_OK) {
                cancel();
                return -4;
            }
            if (read > 0) {
                if (read < (UINT)bufsz)
                    xbuff[3 + read] = CTRLZ;
                if (crc) {
                    uint16_t ccrc = crc16(&xbuff[3], bufsz);
                    xbuff[bufsz + 3] = (ccrc >> 8) & 0xFF;
                    xbuff[bufsz + 4] = ccrc & 0xFF;
                } else {
                    uint8_t ccks = 0;
                    for (i = 3; i < bufsz + 3; ++i) {
                        ccks += xbuff[i];
                    }
                    xbuff[bufsz + 3] = ccks;
                }
                for (retry = 0; retry < MAXRETRANS; ++retry) {
                    for (i = 0; i < bufsz + 4 + (crc ? 1 : 0); ++i) {
                        outbyte(xbuff[i]);
                    }
                    if ((c = inbyte(1000)) >= 0) {
                        switch (c) {
                        case ACK:
                            ++packetno;
                            len = add_transfer_bytes(len, bufsz);
                            goto start_trans;
                        case CAN:
                            if ((c = inbyte(1000)) == CAN) {
                                outbyte(ACK);
                                flushinput();
                                return -1; /* canceled by remote */
                            }
                            break;
                        case NAK:
                        default:
                            break;
                        }
                    }
                }
                outbyte(CAN);
                outbyte(CAN);
                outbyte(CAN);
                flushinput();
                return -4; /* xmit error */
            } else {
                for (retry = 0; retry < 10; ++retry) {
                    outbyte(EOT);
                    if ((c = inbyte((1000) << 1)) == ACK)
                        break;
                }
                flushinput();
                return (c == ACK) ? len : -5;
            }
        }
    }
}