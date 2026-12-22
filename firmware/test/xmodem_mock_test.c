#include <assert.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "avr_uart.h"
#include "fat/fat.h"
#include "xmodem.h"

enum {
    SOH = 0x01,
    STX = 0x02,
    EOT = 0x04,
    ACK = 0x06,
    NAK = 0x15,
    CAN = 0x18,
    MAX_BLOCK = 1024,
    MAX_FILE = 257 * MAX_BLOCK,
};

// The sender releases each frame only after the receiver sends the expected byte.
typedef struct {
    uint8_t reply;
    size_t length;
    uint8_t bytes[3 + MAX_BLOCK + 2];
} sender_event;

static sender_event events[320];
static size_t event_count, next_event, input_left;
static const uint8_t* input;
static bool capture_tx;
static uint8_t transmitted[3 + MAX_BLOCK + 2 + 1];
static size_t tx_length;

typedef struct {
    char name[32];
    uint8_t data[MAX_FILE];
    size_t length;
    unsigned writes, closes;
} received_file;

static received_file files[2];
static unsigned open_count, open_attempts;
static bool file_open;
static UINT write_limit;
static FRESULT open_result, seek_result, truncate_result, close_result;
static unsigned seeks, truncates;

uint16_t uart_testrx(uint8_t uart)
{
    assert(uart == 0);
    return input_left;
}

uint8_t uart_getc(uint8_t uart)
{
    assert(uart == 0 && input_left > 0);
    input_left--;
    return *input++;
}

void uart_putc(uint8_t uart, uint8_t data)
{
    if (capture_tx) {
        assert(uart == 0 && tx_length < sizeof transmitted);
        transmitted[tx_length++] = data;
        return;
    }
    assert(uart == 0 && next_event < event_count && input_left == 0);
    const sender_event* event = &events[next_event++];
    if (event->reply != data)
        fprintf(stderr, "serial reply %zu: expected %02x, got %02x\n", next_event, event->reply, data);
    assert(event->reply == data);
    input = event->bytes;
    input_left = event->length;
}

FRESULT fat_guard_mutation(const char* path, bool close_bdos)
{
    assert(close_bdos);
    return !strcmp(path, "locked.bin") ? FR_LOCKED : FR_OK;
}

FRESULT f_open(FIL* file, const TCHAR* name, BYTE mode)
{
    open_attempts++;
    if (open_result != FR_OK)
        return open_result;
    assert(!file_open && open_count < sizeof files / sizeof files[0]);
    assert(mode == (FA_WRITE | FA_CREATE_ALWAYS));
    assert(strlen(name) < sizeof files[0].name);
    strcpy(files[open_count].name, name);
    file->fptr = 0;
    file->obj.sclust = ++open_count;
    file_open = true;
    return FR_OK;
}

FRESULT f_write(FIL* file, const void* buf, UINT len, UINT* written)
{
    assert(file_open && file->obj.sclust == open_count);
    received_file* output = &files[open_count - 1];
    *written = len < write_limit ? len : write_limit;
    assert(file->fptr + *written <= sizeof output->data);
    memcpy(output->data + file->fptr, buf, *written);
    file->fptr += *written;
    output->length = file->fptr;
    output->writes++;
    return FR_OK;
}

FRESULT f_lseek(FIL* file, FSIZE_t offset)
{
    assert(file_open && file->obj.sclust == open_count);
    seeks++;
    if (seek_result == FR_OK)
        file->fptr = offset;
    return seek_result;
}

FRESULT f_truncate(FIL* file)
{
    assert(file_open && file->obj.sclust == open_count);
    truncates++;
    if (truncate_result == FR_OK)
        files[open_count - 1].length = file->fptr;
    return truncate_result;
}

FRESULT f_close(FIL* file)
{
    assert(file_open && file->obj.sclust == open_count);
    files[open_count - 1].closes++;
    file_open = false;
    return close_result;
}

FRESULT f_read(FIL* file, void* buf, UINT size, UINT* count)
{
    assert(size == XMODEM_TX_SIZE);
    *count = 0;
    if (!capture_tx)
        return FR_DISK_ERR;
    if (!file->fptr) {
        memset(buf, 0x5a, size);
        file->fptr = *count = size;
    }
    return FR_OK;
}

static void reset(void)
{
    event_count = next_event = input_left = tx_length = 0;
    capture_tx = false;
    memset(files, 0, sizeof files);
    open_count = open_attempts = seeks = truncates = 0;
    file_open = false;
    write_limit = UINT_MAX;
    open_result = seek_result = truncate_result = close_result = FR_OK;
}

static sender_event* expect(uint8_t reply)
{
    assert(event_count < sizeof events / sizeof events[0]);
    sender_event* event = &events[event_count++];
    event->reply = reply;
    event->length = 0;
    return event;
}

static void send_byte(uint8_t reply, uint8_t byte)
{
    sender_event* event = expect(reply);
    event->bytes[event->length++] = byte;
}

static void send_cancel(uint8_t reply)
{
    sender_event* event = expect(reply);
    event->bytes[event->length++] = CAN;
    event->bytes[event->length++] = CAN;
    expect(ACK);
}

static void expect_cancel(void)
{
    expect(CAN);
    expect(CAN);
    expect(CAN);
}

// Sender-side CRC-16/XMODEM. Feed individual bits to the polynomial.
static uint16_t sender_crc(const uint8_t* data, size_t size)
{
    uint16_t crc = 0;
    for (size_t i = 0; i < size; i++) {
        for (unsigned mask = 0x80; mask != 0; mask >>= 1) {
            bool feedback = ((crc & 0x8000) != 0) != ((data[i] & mask) != 0);
            crc = (uint16_t)(crc << 1);
            if (feedback)
                crc ^= 0x1021;
        }
    }
    return crc;
}

static void send_packet(uint8_t reply, uint8_t number, const uint8_t* data,
                        size_t size, bool crc, bool corrupt)
{
    assert(size == 128 || size == MAX_BLOCK);
    sender_event* event = expect(reply);
    event->bytes[0] = size == 128 ? SOH : STX;
    event->bytes[1] = number;
    event->bytes[2] = number ^ 0xff;
    memcpy(event->bytes + 3, data, size);
    event->length = size + 3;
    if (crc) {
        uint16_t check = sender_crc(data, size);
        event->bytes[event->length++] = check >> 8;
        event->bytes[event->length++] = check & 0xff;
    } else {
        uint8_t check = 0;
        for (size_t i = 0; i < size; i++)
            check += data[i];
        event->bytes[event->length++] = check;
    }
    if (corrupt)
        event->bytes[3 + size / 2] ^= 0x80;
}

static void header(uint8_t data[128], const char* name, const char* fields)
{
    size_t name_size = strlen(name) + 1;
    assert(name_size + strlen(fields) < 128);
    memset(data, 0, 128);
    memcpy(data, name, name_size);
    memcpy(data + name_size, fields, strlen(fields));
}

static void receive(int argc, char* argv[], int expected)
{
    assert(xm_receive(argc, argv) == expected);
    assert(next_event == event_count && input_left == 0 && !file_open);
}

static void check_contents(const received_file* file, unsigned packets, size_t length, size_t size)
{
    assert(file->writes == packets && file->closes == 1 && file->length == length);
    for (size_t i = 0; i < length; i++) {
        unsigned block = i / size + 1;
        uint8_t value = block == 256 ? 0 : (uint8_t)(block + i % size);
        assert(file->data[i] == value);
    }
}

static void send_data(uint8_t reply, unsigned packets, size_t size, bool crc)
{
    uint8_t data[MAX_BLOCK];
    for (unsigned block = 1; block <= packets; block++) {
        for (size_t i = 0; i < size; i++)
            data[i] = block == 256 ? 0 : (uint8_t)(block + i);
        send_packet(reply, block, data, size, crc, false);
        reply = ACK;
        if (block >= 255) {
            if (block == 256) { // A corrupt duplicate must be rejected before acknowledgment.
                send_packet(ACK, block, data, size, crc, true);
                reply = NAK;
            }
            send_packet(reply, block, data, size, crc, false);
            reply = ACK;
        }
    }
}

static void check_rollover(unsigned packets, size_t size)
{
    reset();
    send_data('C', packets, size, true);
    send_byte(ACK, EOT);
    expect(ACK);

    char* args[] = { "xmodem.bin" };
    receive(1, args, packets * size);
    assert(open_count == 1 && strcmp(files[0].name, args[0]) == 0);
    check_contents(&files[0], packets, packets * size, size);
}

static uint8_t request_mode(bool crc)
{
    if (crc)
        return 'C';
    for (unsigned i = 0; i < 16; i++)
        expect('C');
    return NAK;
}

static void check_checksum(void)
{
    reset();
    uint8_t data[128];
    memset(data, 0x5a, sizeof data);
    send_packet(request_mode(false), 1, data, sizeof data, false, true);
    send_packet(NAK, 1, data, sizeof data, false, false);
    send_byte(ACK, EOT);
    expect(ACK);
    receive(0, NULL, sizeof data);
    assert(open_count == 1 && strcmp(files[0].name, "NONAME") == 0);
    assert(files[0].writes == 1 && files[0].closes == 1 && files[0].length == sizeof data);
    assert(memcmp(files[0].data, data, sizeof data) == 0);
}

static void check_batch(bool crc)
{
    reset();
    uint8_t request = request_mode(crc);
    uint8_t data[128];
    header(data, "empty.bin", "0");
    send_packet(request, 0, data, sizeof data, crc, false);
    expect(ACK);
    send_packet(request, 0, data, sizeof data, crc, false); // Duplicate metadata.
    expect(ACK);
    send_byte(request, EOT);
    send_byte(NAK, EOT);
    expect(ACK);
    send_byte(request, EOT); // The sender did not see the previous ACK.
    expect(ACK);

    header(data, "second.bin", "32891 123456 100644");
    send_packet(request, 0, data, sizeof data, crc, false);
    expect(ACK);
    send_data(request, 257, 128, crc);
    send_byte(ACK, EOT);
    send_byte(NAK, EOT);
    expect(ACK);

    memset(data, 0, sizeof data);
    send_packet(request, 0, data, sizeof data, crc, false);
    expect(ACK);

    char* args[] = { "local.bin" };
    receive(1, args, 257 * 128);
    assert(open_count == 2 && strcmp(files[0].name, "local.bin") == 0);
    assert(files[0].writes == 0 && files[0].length == 0 && files[0].closes == 1);
    assert(strcmp(files[1].name, "second.bin") == 0);
    check_contents(&files[1], 257, 32891, 128);
    assert(seeks == 1 && truncates == 1);
}

static void check_metadata(void)
{
    reset();
    uint8_t data[128];
    memset(data, 'X', sizeof data);
    send_packet('C', 0, data, sizeof data, true, false); // Unterminated name.
    data[1] = 0;
    memset(data + 2, '1', sizeof data - 2);
    send_packet(NAK, 0, data, sizeof data, true, false); // Unterminated fields.
    header(data, "bad.bin", "4294967296");
    send_packet(NAK, 0, data, sizeof data, true, false);
    header(data, "bad.bin", "18446744073709551616");
    send_packet(NAK, 0, data, sizeof data, true, false);
    header(data, "bad.bin", "+123");
    send_packet(NAK, 0, data, sizeof data, true, false);
    header(data, "bad.bin", "123x");
    send_packet(NAK, 0, data, sizeof data, true, false);

    header(data, "bare.bin", "");
    send_packet(NAK, 0, data, sizeof data, true, false);
    expect(ACK);
    send_data('C', 1, MAX_BLOCK, true);
    send_byte(ACK, EOT);
    send_byte(NAK, EOT);
    expect(ACK);
    memset(data, 0, sizeof data);
    send_packet('C', 0, data, sizeof data, true, false);
    expect(ACK);

    receive(0, NULL, MAX_BLOCK);
    assert(open_attempts == 1 && open_count == 1);
    assert(strcmp(files[0].name, "bare.bin") == 0 && seeks == 0 && truncates == 0);
    check_contents(&files[0], 1, MAX_BLOCK, MAX_BLOCK);
}

static void check_cancel_and_errors(void)
{
    reset();
    send_byte('C', EOT);
    expect(ACK);
    receive(0, NULL, 0);
    assert(open_count == 1 && files[0].closes == 1 && files[0].writes == 0);

    reset();
    send_cancel('C');
    receive(0, NULL, -1);
    assert(open_attempts == 0);

    reset();
    send_data('C', 1, 128, true);
    send_cancel(ACK);
    receive(0, NULL, -1);
    assert(open_count == 1 && files[0].closes == 1);

    reset();
    send_data('C', 1, 128, true);
    expect(ACK);
    expect_cancel();
    receive(0, NULL, -2); // The sender stopped after the first acknowledged block.
    assert(open_count == 1 && files[0].closes == 1);

    reset();
    write_limit = 32;
    send_data('C', 1, 128, true);
    expect_cancel();
    receive(0, NULL, -4);
    assert(open_count == 1 && files[0].closes == 1 && files[0].length == 32);

    reset();
    char* locked[] = { "locked.bin" };
    send_data('C', 1, 128, true);
    expect_cancel();
    receive(1, locked, -4);
    assert(open_attempts == 0);

    reset();
    open_result = FR_DENIED;
    uint8_t data[128];
    header(data, "unopened.bin", "0");
    send_packet('C', 0, data, sizeof data, true, false);
    expect_cancel();
    receive(0, NULL, -4);
    assert(open_attempts == 1 && open_count == 0);
}

static void check_finalization(const char* length)
{
    uint8_t data[128];
    header(data, "failed.bin", length);
    send_packet('C', 0, data, sizeof data, true, false);
    expect(ACK);
    send_data('C', 1, 128, true);
    send_byte(ACK, EOT);
    send_byte(NAK, EOT);
    expect_cancel();
    receive(0, NULL, -4);
    assert(open_count == 1 && files[0].closes == 1);
}

static void check_finalize_errors(void)
{
    reset();
    seek_result = FR_DISK_ERR;
    check_finalization("123");
    assert(seeks == 1 && truncates == 0);

    reset();
    truncate_result = FR_DISK_ERR;
    check_finalization("123");
    assert(seeks == 1 && truncates == 1);

    reset();
    close_result = FR_DISK_ERR;
    check_finalization("128");

    reset();
    check_finalization("129"); // Premature EOT for the advertised size.
    assert(seeks == 0 && truncates == 0);
}

/** Verify one CRC packet followed by EOT at the selected transmit size. */
static void check_transmit(void)
{
    reset();
    static const uint8_t replies[] = { 'C', ACK, ACK };
    input = replies;
    input_left = sizeof replies;
    capture_tx = true;
    FIL file = {0};
    assert(xm_transmit(&file) == XMODEM_TX_SIZE);
    assert(tx_length == XMODEM_TX_SIZE + 6);
    assert(transmitted[0] == (XMODEM_TX_SIZE == 128 ? SOH : STX));
    assert(transmitted[1] == 1 && transmitted[2] == 0xfe);
    for (size_t i = 0; i < XMODEM_TX_SIZE; ++i)
        assert(transmitted[i + 3] == 0x5a);
    uint16_t crc = sender_crc(transmitted + 3, XMODEM_TX_SIZE);
    assert(transmitted[tx_length - 3] == crc >> 8);
    assert(transmitted[tx_length - 2] == (crc & 0xff));
    assert(transmitted[tx_length - 1] == EOT);
}

static void check_transmit_io_error(void)
{
    reset();
    static const uint8_t handshake = 'C';
    input = &handshake;
    input_left = 1;
    expect_cancel();
    FIL file;
    assert(xm_transmit(&file) == -4 && next_event == event_count);
}

int main(void)
{
    assert(sender_crc((const uint8_t*)"123456789", 9) == 0x31c3);
    for (unsigned packets = 255; packets <= 257; packets++) {
        check_rollover(packets, 128);
        check_rollover(packets, MAX_BLOCK);
    }
    check_checksum();
    check_batch(true);
    check_batch(false);
    check_metadata();
    check_cancel_and_errors();
    check_finalize_errors();
    check_transmit();
    check_transmit_io_error();
    return 0;
}
