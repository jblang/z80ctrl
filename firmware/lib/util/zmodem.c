/**
 * @file
 * @ingroup utilities
 * @brief ZMODEM CRC-16 batch transfers with Minicom.
 *
 * On receive with sz -w 1024, each ACK releases one more KiB. During a blocking
 * FatFs write, the UART 0 ISR unquotes incoming data into the other
 * buffer. Keep the two buffers on the stack only for the transfer.
 *
 * Protocol reference: Chuck Forsberg, The ZMODEM Inter Application File
 * Transfer Protocol, October 1988, sections 8, 9 and 11.
 * https://techheap.packetizer.com/communications/modems/zmodem8.html
 *
 * Sender behavior checked against lrzsz (sz 0.12.20) and its lsz.c,
 * especially getzrxinit() and zsendfdata() for window handling.
 * https://github.com/jnavila/lrzsz/blob/master/src/lsz.c
 *
 * The UART timeout and file metadata helpers come from z80ctrl's
 * xmodem.c (Georges Menie and J.B. Langston).
 */

#include <string.h>
#include <util/crc16.h>

#include "avr_uart.h"
#include "compiler.h"
#include "fat/fat.h"
#include "ffwrap.h"
#include "strutil.h"
#include "xmodem.h"
#include "zmodem.h"

/** @brief Fixed header types and wire encodings. */
enum {
    ZRQINIT = 0,  /**< Sender requests receiver capabilities. */
    ZRINIT = 1,   /**< Receiver capabilities. */
    ZSINIT = 2,   /**< Sender initialization. */
    ZACK = 3,     /**< Acknowledge through a position. */
    ZFILE = 4,    /**< File metadata follows. */
    ZSKIP = 5,    /**< Skip this file. */
    ZABORT = 7,   /**< Cancel the batch. */
    ZFIN = 8,     /**< Finish the session. */
    ZRPOS = 9,    /**< Request data starting at a file offset. */
    ZDATA = 10,   /**< File data follows. */
    ZEOF = 11,    /**< Sender's final file offset. */
    ZDLE = 0x18,  /**< Quote or frame marker. */
    ZBIN = 'A',   /**< Binary CRC-16 header. */
    ZHEX = 'B',   /**< Hexadecimal CRC-16 header. */
    XON = 0x11,   /**< Resume output. */
    XOFF = 0x13,  /**< Pause output. */
    ZCRCE = 'h',  /**< End frame. */
    ZCRCG = 'i',  /**< Continue streaming. */
    ZCRCQ = 'j',  /**< Continue with an acknowledgment request. */
    ZCRCW = 'k',  /**< End frame and wait for an acknowledgment. */
    WINDOW = 1024, /**< Decoded bytes per receive buffer. */
    RETRIES = 5,  /**< Consecutive failures before giving up. */
    BAD = -1,     /**< Invalid frame or timeout. */
    CANCEL = -3,  /**< Abort the transfer. */
    OVERFLOW = -4, /**< Sender exceeded the window. */
    MARK = 256    /**< Tag for decoded subpacket endings. */
};

/** @brief Write one byte as lowercase hex.
 * @param byte Value to encode.
 */
static void send_hex(uint8_t byte)
{
    char digits[2];
    append_hex_byte(digits, byte, HEX_LOWER);
    modem_put_byte(digits[0]);
    modem_put_byte(digits[1]);
}

/** @brief Quote control bytes including ZDLE and either parity of XON/XOFF.
 * @param byte Data or CRC byte.
 */
static void send_quoted(uint8_t byte)
{
    if (!(byte & 0x60)) {
        modem_put_byte(ZDLE);
        byte ^= 0x40;
    }
    modem_put_byte(byte);
}

/** @brief Use binary headers for outgoing data and hex for session control.
 * @param type Frame type.
 * @param position Little-endian file offset or flag bytes.
 */
static void send_header(uint8_t type, uint32_t position)
{
    uint16_t crc = _crc_xmodem_update(0, type);
    bool binary = type == ZFILE || type == ZDATA;
    void (*encode)(uint8_t) = binary ? send_quoted : send_hex;
    if (!binary)
        modem_put_byte('*');
    modem_put_byte('*');
    modem_put_byte(ZDLE);
    modem_put_byte(binary ? ZBIN : ZHEX);
    encode(type);
    for (uint8_t i = 0; i < 4; i++) {
        encode(position);
        crc = _crc_xmodem_update(crc, position);
        position >>= 8;
    }
    encode(crc >> 8);
    encode(crc);
    if (binary)
        return;
    modem_put_byte('\r');
    modem_put_byte('\n');
    if (type != ZFIN && type != ZACK)
        modem_put_byte(XON);
}

/** @brief Identify an unquoted flow control byte.
 * @param c Raw byte.
 * @return True for XON or XOFF with either parity.
 */
static bool flow(uint8_t c)
{
    return (c & 0x7f) == XON || (c & 0x7f) == XOFF;
}

/** @brief Read the next byte outside a data subpacket.
 * @return Wire byte or a negative timeout.
 */
static int wire(void)
{
    int c;
    do {
        c = modem_read_byte(2000);
    } while (flow(c));
    return c;
}

/** @brief Decode a byte following ZDLE.
 * @param c Quoted wire byte.
 * @return Data, a tagged end marker or a negative error.
 */
static int unquote(int c)
{
    if (c == ZDLE)
        return CANCEL;
    if (c >= ZCRCE && c <= ZCRCW)
        return MARK | c;
    if (c == 'l' || c == 'm')
        return c == 'l' ? 0x7f : 0xff;
    return (c & 0x60) == 0x40 ? c ^ 0x40 : BAD;
}

/** @brief Decode two ASCII hex digits.
 * @return Byte or BAD for invalid input.
 */
static int hex_byte(void)
{
    uint8_t value = 0;
    for (uint8_t i = 0; i < 2; i++) {
        /* The timeout value (-2) also fails the digit checks as a byte. */
        uint8_t c = wire();
        if (c >= '0' && c <= '9')
            c -= '0';
        else if ((c | 32) >= 'a' && (c | 32) <= 'f')
            c = (c | 32) - 'a' + 10;
        else
            return BAD;
        value = value * 16 + c;
    }
    return value;
}

/** @brief Find the next fixed header and check the CRC including its trailer.
 * @param position Receives the position or flag bytes on success.
 * @return Header type or a negative error.
 */
static int header(uint32_t* position)
{
    int c;
    /* Allow the startup command, line endings and sz's empty window probe. */
    for (uint8_t i = 0; ; i++) {
        c = wire();
        if (c < 0 || i == 32)
            return BAD;
        if (c == '*')
            break;
        if (c == ZDLE && wire() == ZDLE)
            return CANCEL;
    }
    do {
        c = wire();
    } while (c == '*');
    if (c != ZDLE)
        return BAD;
    int format = wire();
    if (format != ZBIN && format != ZHEX)
        return format == ZDLE ? CANCEL : BAD;

    uint16_t crc = 0;
    uint8_t bytes[7];
    for (uint8_t i = 0; i < sizeof bytes; i++) {
        c = format == ZBIN ? wire() : hex_byte();
        if (format == ZBIN && c == ZDLE)
            c = unquote(wire());
        if (c < 0 || c >= MARK)
            return c == CANCEL ? CANCEL : BAD;
        bytes[i] = c;
        crc = _crc_xmodem_update(crc, c);
    }
    if (crc || (format == ZHEX && (wire() != '\r' || (wire() & 0x7f) != '\n')))
        return BAD;
    *position = (uint32_t)bytes[1] | (uint32_t)bytes[2] << 8 |
                (uint32_t)bytes[3] << 16 | (uint32_t)bytes[4] << 24;
    return bytes[0];
}

/** @brief Partial window owned by either the UART ISR or foreground reader. */
typedef struct {
    uint8_t* buf;   /**< Current half of the receive buffer. */
    UINT used;      /**< Decoded payload bytes in this window. */
    uint16_t crc;   /**< Running subpacket CRC including the trailer. */
    bool quoted;    /**< Previous byte was ZDLE. */
    uint8_t end;    /**< End marker while reading the trailer. */
    uint8_t left;   /**< CRC bytes still expected. */
    int8_t status;  /**< Zero while filling, end marker or error when done. */
} window_t;

/** @brief Decode one raw byte into the current window without blocking.
 * @param context Window owned by the caller until the hook is removed.
 * @param byte Raw UART byte.
 * @return Zero to leave bytes after a completed window in the UART FIFO.
 */
static uint8_t capture(void* context, uint8_t byte)
{
    window_t* w = context;
    if (w->status)
        return w->status < 0; /* Discard a rejected burst until recovery. */
    if (flow(byte))
        return 1;
    int c = byte;
    if (w->quoted) {
        w->quoted = false;
        c = unquote(byte);
    } else if (byte == ZDLE) {
        w->quoted = true;
        return 1;
    }
    if (c < 0) {
        w->status = c;
        return 1;
    }

    w->crc = _crc_xmodem_update(w->crc, (uint8_t)c);
    if (w->left) {
        if (c >= MARK)
            w->status = BAD;
        else if (--w->left == 0) {
            if (w->crc)
                w->status = BAD;
            else if (w->end == ZCRCG && w->used == WINDOW)
                w->status = OVERFLOW; /* sz without -w keeps streaming. */
            else if (w->end == ZCRCW || w->end == ZCRCE || w->used == WINDOW)
                w->status = w->end;
            /* Otherwise collect more subpackets before granting more credit. */
        }
    } else if (c >= MARK) {
        w->end = c - MARK;
        w->left = 2;
    } else if (w->used == WINDOW) {
        w->status = OVERFLOW;
    } else {
        w->buf[w->used++] = c;
    }
    return 1;
}

/** @brief Finish a window in the foreground, including any partial escape.
 * @param w Decoder with no active interrupt hook.
 * @return Verified end marker or negative error.
 */
static int8_t receive_window(window_t* w)
{
    while (!w->status) {
        int byte = modem_read_byte(2000);
        if (byte < 0)
            return BAD;
        capture(w, byte);
    }
    return w->status;
}

/** @brief Check a single filename and optionally shorten it for reception.
 * @param name NUL-terminated basename.
 * @param dest Receive destination (13 bytes), or NULL to validate a send name.
 * @return Zero for an exact name, ZM_TRUNCATED for a shortened name or
 * CANCEL for a path, a malformed name or a send name outside 8.3.
 */
static int8_t local_name(const char* name, char* dest)
{
    if (!*name || *name == '.')
        return CANCEL;
    int8_t status = 0;
    bool extension = false;
    uint8_t left = 8;
    for (; *name; name++) {
        /* Check even the bytes we discard so a path cannot become a local file. */
        if (*name <= ' ' || *name == '/' || *name == '\\' || *name == ':')
            return CANCEL;
        if (*name == '.') {
            if (extension || !name[1])
                return CANCEL;
            extension = true;
            left = 3;
        } else if (left) {
            left--;
        } else {
            if (!dest)
                return CANCEL;
            status = ZM_TRUNCATED;
            continue;
        }
        if (dest)
            *dest++ = *name;
    }
    if (dest)
        *dest = 0;
    return status; /* FatFs checks the remaining character restrictions. */
}

/** @brief Alternate receive buffers during a data frame.
 * @param file Destination positioned at the requested offset.
 * @param buf Two windows of scratch storage.
 * @param limit Advertised length or the maximum file size.
 * @return Zero on frame completion or a negative error.
 */
static int8_t data_frame(FIL* file, uint8_t buf[2][WINDOW], FSIZE_t limit)
{
    uint8_t index = 0;
    window_t w = { .buf = buf[index] };
    for (;;) {
        int8_t end = receive_window(&w);
        if (end < 0)
            return end;
        UINT count = w.used;
        if (count > limit - f_tell(file))
            return CANCEL;
        uint8_t* ready = w.buf;
        if (end == ZCRCQ) {
            /* The sender is blocked on the window. Arm the spare before
             * releasing it. Only this path continues without a new header. */
            index ^= 1;
            w = (window_t){ .buf = buf[index] };
            uart_set_rx_hook(capture, &w);
            send_header(ZACK, f_tell(file) + count);
        }

        UINT written;
        FRESULT fr = count ? ffw_write_exact(file, ready, count, &written) : FR_OK;
        if (end == ZCRCQ)
            uart_set_rx_hook(NULL, NULL);
        if (fr != FR_OK)
            return CANCEL;
        if (end != ZCRCQ) {
            /* With an exact window at EOF, sz waits even after ZCRCE. */
            if (end == ZCRCW || count == WINDOW)
                send_header(ZACK, f_tell(file));
            return 0;
        }
    }
}

/** @brief Discard a failed frame through a short quiet interval. */
static void drain(void)
{
    while (modem_read_byte(100) >= 0)
        ;
}

/** @brief Stop the peer and discard in-flight bytes before resuming the CLI. */
static void cancel_session(void)
{
    for (uint8_t i = 0; i < 8; i++)
        modem_put_byte(ZDLE);
    drain();
}

/** @brief Batch state and current ZMODEM destination. */
typedef struct {
    bool active;    /**< A file is open and needs closing on cancellation. */
    uint8_t warnings; /**< Skipped files and shortened names in this batch. */
    uint8_t retries; /**< Attempts left at the current offset. */
    FIL file;       /**< Open FAT file while active. */
    FSIZE_t limit;  /**< Advertised size or the largest possible offset. */
    bool known;     /**< Whether an exact size was supplied. */
    char name[13];  /**< Name retained for cleanup after a failed transfer. */
} batch_t;

/** @brief Receive a file offer or sender initialization.
 * @param batch Session awaiting a file.
 * @param type ZFILE or ZSINIT.
 * @param buf Scratch window for metadata.
 * @return Zero after replying, BAD for a retry, or CANCEL on failure.
 */
static int8_t receive_offer(batch_t* batch, int type, uint8_t* buf)
{
    window_t info = { .buf = buf };
    int8_t end = receive_window(&info);
    if (end != ZCRCW)
        return end == CANCEL ? CANCEL : BAD;
    if (type == ZSINIT) {
        send_header(ZACK, 1);
        return 0;
    }

    /* Parse the original metadata before reusing its window for data. */
    if (!modem_file_info(buf, info.used, &batch->known, &batch->limit))
        return CANCEL;
    int8_t status = local_name((char*)buf, batch->name);
    if (status < 0)
        return CANCEL;
    batch->warnings |= status;
    if (!batch->known)
        batch->limit = (FSIZE_t)-1;

    if (fat_guard_mutation(batch->name, true) != FR_OK)
        return CANCEL;
    FRESULT fr = f_open(&batch->file, batch->name, FA_WRITE | FA_CREATE_NEW);
    if (fr == FR_EXIST) {
        batch->warnings |= ZM_SKIPPED;
        send_header(ZSKIP, 0);
        return 0;
    }
    if (fr != FR_OK)
        return CANCEL;

    batch->active = true;
    batch->retries = RETRIES;
    send_header(ZRPOS, 0);
    return 0;
}

/** @brief Request the next file, advertising full duplex and one receive window. */
static void request_file(void)
{
    send_header(ZRINIT, (1UL << 24) | WINDOW);
}

/** @brief Handle a data frame or the end of the current file.
 * @param batch Session with an open destination.
 * @param type ZDATA or ZEOF.
 * @param pos Sender's file offset.
 * @param buf Alternating receive windows.
 * @return Zero on success or a negative error.
 */
static int8_t receive_data(batch_t* batch, int type, uint32_t pos, uint8_t buf[2][WINDOW])
{
    FIL* file = &batch->file;
    if (pos != f_tell(file))
        return BAD;
    if (type == ZEOF) {
        if (batch->known && pos != batch->limit)
            return CANCEL;
        batch->active = false;
        if (f_close(file) != FR_OK)
            return CANCEL;
        request_file();
        return 0;
    }

    int8_t status = data_frame(file, buf, batch->limit);
    if (pos != f_tell(file))
        batch->retries = RETRIES;
    return status;
}

/** @brief Dispatch one header according to whether a file is open.
 * @param batch Current session.
 * @param buf Receive windows shared by metadata and data frames.
 * @return Zero to continue, ZFIN on completion, or a negative error.
 */
static int8_t receive_frame(batch_t* batch, uint8_t buf[2][WINDOW])
{
    uint32_t pos;
    int type = header(&pos);
    if (type == CANCEL || type == ZABORT || type > ZEOF)
        return CANCEL;
    if (type == ZFIN) {
        if (batch->active)
            return CANCEL;
        send_header(ZFIN, 0);
        /* Section 8.3 allows the final OO to time out after both ZFINs. */
        for (uint8_t i = 0; i < 2; i++) {
            int c = wire();
            if (c < 0)
                break;
            if (c != 'O')
                return CANCEL;
        }
        return ZFIN;
    }
    if (batch->active) {
        if (type == ZDATA || type == ZEOF)
            return receive_data(batch, type, pos, buf);
    } else {
        if (type == ZFILE || type == ZSINIT)
            return receive_offer(batch, type, buf[0]);
        if (type == ZRQINIT) {
            request_file();
            return 0;
        }
    }
    return BAD;
}

/** @brief Receive a batch using the caller's two windows.
 * @param buf Alternating windows shared by the foreground and UART ISR.
 * @return Status as for zm_receive().
 */
static NOINLINE int receive_batch(uint8_t buf[2][WINDOW])
{
    batch_t batch = { .retries = RETRIES };
    int8_t status;
    for (;;) {
        status = receive_frame(&batch, buf);
        if (status == 0)
            continue;
        if (status == ZFIN)
            return batch.warnings;
        if (status != BAD || !--batch.retries)
            break;

        drain();
        if (batch.active)
            send_header(ZRPOS, f_tell(&batch.file));
        else
            request_file();
    }

    cancel_session();
    if (batch.active && f_close(&batch.file) == FR_OK)
        f_unlink(batch.name);
    return status == OVERFLOW ? -2 : -1;
}

int zm_receive(void)
{
    /* Keep large buffers in the caller so AVR can address the worker's
     * small locals with short frame-relative instructions. */
    uint8_t buf[2][WINDOW];
    return receive_batch(buf);
}

/** @brief Send one subpacket and require a reply before the next frame.
 * @param data Metadata or file bytes.
 * @param size Number of bytes to send.
 * @param escape_all Quote every control byte when requested by the receiver.
 */
static void send_block(const uint8_t* data, UINT size, bool escape_all)
{
    uint16_t crc = 0;
    while (size--) {
        uint8_t byte = *data++;
        uint8_t low = byte & 0x7f;
        crc = _crc_xmodem_update(crc, byte);
        if (escape_all || flow(byte) || low == ZDLE || low == 0x10 || low == '\r')
            send_quoted(byte);
        else
            modem_put_byte(byte);
    }
    modem_put_byte(ZDLE);
    modem_put_byte(ZCRCW);
    crc = _crc_xmodem_update(crc, ZCRCW);
    send_quoted(crc >> 8);
    send_quoted(crc);
    modem_put_byte(XON);
}

/** @brief Build a NUL-separated basename and decimal length at the end of the buffer.
 * @param end One past the last scratch byte.
 * @param path FAT source path.
 * @param size File length in bytes.
 * @return Start of the metadata or NULL for an invalid basename.
 */
static uint8_t* file_info(uint8_t* end, const char* path, FSIZE_t size)
{
    const char* name = path;
    for (; *path; path++)
        if (*path == '/' || *path == '\\' || *path == ':')
            name = path + 1;
    if (local_name(name, NULL) != 0)
        return NULL;

    *--end = 0;
    do {
        *--end = '0' + size % 10;
        size /= 10;
    } while (size);
    end -= strlen(name) + 1;
    strcpy((char*)end, name);
    return end;
}

/** @brief Offer a binary file and negotiate the initial offset.
 * @param info Metadata subpacket.
 * @param len Metadata length.
 * @param offset Receives the requested starting position.
 * @return ZRPOS, ZSKIP or CANCEL.
 */
static int8_t send_offer(const uint8_t* info, UINT len, uint32_t* offset)
{
    for (uint8_t tries = 0; tries < RETRIES; tries++) {
        send_header(ZFILE, 1UL << 24); /* ZCBIN */
        send_block(info, len, true);
        /* A manually started rz sends ZRINIT both on startup and in
         * response to ZRQINIT. Wait for its reply to this offer. */
        int type = header(offset);
        if (type == ZRINIT)
            type = header(offset);
        if (type == ZRPOS || type == ZSKIP)
            return type;
        if (type == CANCEL || type == ZABORT)
            break;
    }
    return CANCEL;
}

/** @brief Read one bounded block, seeking only for a restart or retransmission.
 * @param file Open FAT source.
 * @param buf Scratch block shared with the file offer.
 * @param offset Requested byte before EOF.
 * @param capabilities Receiver flags and buffer limit.
 * @return True after sending the entire frame.
 */
static bool send_frame(FIL* file, uint8_t* buf, FSIZE_t offset, uint32_t capabilities)
{
    UINT limit = (uint16_t)capabilities;
    if (!limit || limit > WINDOW)
        limit = WINDOW;
    if (offset != f_tell(file) && f_lseek(file, offset) != FR_OK)
        return false;
    FSIZE_t left = f_size(file) - offset;
    UINT count = left > limit ? limit : left;
    UINT actual;
    if (f_read(file, buf, count, &actual) != FR_OK || actual != count)
        return false;
    send_header(ZDATA, offset);
    send_block(buf, count, capabilities & (1UL << 30)); /* ESCCTL */
    return true;
}

/** @brief Send one acknowledged frame at a time, honoring receiver restarts.
 * @param file Open FAT source.
 * @param buf Scratch block shared with the file offer.
 * @param offset First requested byte.
 * @param capabilities Receiver flags and buffer limit, refreshed at EOF.
 * @return True once the receiver accepts the file.
 */
static bool send_data(FIL* file, uint8_t* buf, FSIZE_t offset, uint32_t* capabilities)
{
    FSIZE_t high = offset;
    uint8_t retries = RETRIES;
    while (retries && offset <= f_size(file)) {
        bool eof = offset == f_size(file);
        if (eof)
            send_header(ZEOF, offset);
        else if (!send_frame(file, buf, offset, *capabilities))
            return false;

        uint32_t pos;
        int type = header(&pos);
        if (type == ZRINIT && eof) {
            *capabilities = pos;
            return true;
        }
        if (type == CANCEL || type == ZABORT)
            return false;
        /* A rewind may span many good blocks. Only count failures,
         * and replenish the budget when passing the previous high mark. */
        if (!eof && type == ZACK && pos == f_tell(file)) {
            offset = pos;
            if (offset > high) {
                high = offset;
                retries = RETRIES;
            }
        } else {
            if (type == ZRPOS)
                offset = pos;
            retries--;
        }
    }
    return false;
}

/** @brief Start or finish a batch, retrying unanswered control headers.
 * @param request ZRQINIT or ZFIN.
 * @param expected Required response.
 * @param flags Receives the peer's header bytes.
 * @return True on a valid response.
 */
static bool exchange(uint8_t request, uint8_t expected, uint32_t* flags)
{
    for (uint8_t tries = 0; tries < RETRIES; tries++) {
        send_header(request, 0);
        int type = header(flags);
        if (type == expected)
            return true;
        if (type == CANCEL || type == ZABORT)
            break;
    }
    return false;
}

/** @brief Send a batch using the caller's scratch window.
 * @param count Number of source files.
 * @param paths Source paths in transfer order.
 * @param buf Storage shared by metadata and data frames.
 * @return Status as for zm_send().
 */
static NOINLINE int send_batch(int count, char* paths[], uint8_t* buf)
{
    uint32_t capabilities;
    bool skipped = false;
    for (int i = 0; i < count; i++) {
        FIL file;
        if (f_open(&file, paths[i], FA_READ) != FR_OK) {
            if (i)
                cancel_session();
            return -1;
        }
        uint8_t* info = file_info(buf + WINDOW, paths[i], f_size(&file));
        int8_t status = CANCEL;
        uint32_t offset;
        if (info && (i || exchange(ZRQINIT, ZRINIT, &capabilities)))
            status = send_offer(info, buf + WINDOW - info, &offset);
        if (status == ZSKIP)
            skipped = true;
        if (status == ZRPOS && !send_data(&file, buf, offset, &capabilities))
            status = CANCEL;
        if (f_close(&file) != FR_OK || status == CANCEL) {
            cancel_session();
            return -1;
        }
    }

    if (!exchange(ZFIN, ZFIN, &capabilities)) {
        cancel_session();
        return -1;
    }
    modem_put_byte('O');
    modem_put_byte('O');
    return skipped ? ZM_SKIPPED : 0;
}

int zm_send(int count, char* paths[])
{
    /* Keep the window out of send_batch's stack frame as in zm_receive. */
    uint8_t buf[WINDOW];
    return send_batch(count, paths, buf);
}
