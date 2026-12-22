#include <assert.h>
#include <string.h>
#include <util/crc16.h>

#include "avr_uart.h"
#include "fat/fat.h"
#include "zmodem.h"

/* Recorded hex headers for sz -b -w 1024. Release the next burst only
 * when the receiver has finished sending the expected response. */
#define HEX "**\030B"
#define INIT HEX "010004000166b0\r\n\021"
#define START HEX "0900000000a87c\r\n\021"
#define ACK1 HEX "03000400003212\r\n"
#define ACK2 HEX "03000800004773\r\n"
#define RETRY HEX "090008000001dd\r\n\021"
#define SKIP HEX "05000000002357\r\n\021"
#define CANCEL "\030\030\030\030\030\030\030\030"

static struct burst {
    const char* reply;
    size_t size;
    uint8_t data[2200];
} bursts[16];
static unsigned last, current;
static size_t cursor;
static uart_rx_hook_t hook;
static void* context;
static uint8_t payload[2051], output[2051];
static unsigned opens, closes, writes, removes, captured;
static bool short_write, short_read;
static const char* peer; /* Non-NULL to play the receiver in sender tests. */
static const char* destination;

uint16_t uart_testrx(uint8_t uart)
{
    assert(!uart && !hook);
    if (peer)
        return *peer != 0;
    return bursts[current].size - cursor;
}

uint8_t uart_getc(uint8_t uart)
{
    assert(uart_testrx(uart));
    if (peer)
        return (uint8_t)*peer++;
    return bursts[current].data[cursor++];
}

void uart_putc(uint8_t uart, uint8_t byte)
{
    assert(!uart);
    if (peer) {
        /* In reverse, verify each sender burst before releasing the reply. */
        struct burst* b = &bursts[current];
        assert(cursor < b->size && byte == b->data[cursor++]);
        if (cursor == b->size && current < last) {
            assert(!*peer || !strcmp(peer, "\021"));
            peer = bursts[++current].reply;
            cursor = 0;
        }
        return;
    }
    assert(current < last);
    struct burst* next = &bursts[current + 1];
    assert(byte == (uint8_t)*next->reply++);
    if (!*next->reply) {
        assert(cursor == bursts[current].size);
        current++;
        cursor = 0;
    }
}

void uart_set_rx_hook(uart_rx_hook_t fn, void* arg)
{
    assert(!!fn != !!hook && !!fn == !!arg);
    hook = fn;
    context = arg;
}

FRESULT fat_guard_mutation(const char* name, bool close_bdos)
{
    assert(close_bdos);
    return !strcmp(name, "LOCK.BIN") ? FR_LOCKED : FR_OK;
}

FRESULT f_open(FIL* file, const TCHAR* name, BYTE mode)
{
    if (peer) {
        assert(mode == FA_READ);
        if (!strcmp(name, "MISSING"))
            return FR_NO_FILE;
        assert(!strcmp(name, "0:/DIR/NEW.BIN") || !strcmp(name, "EMPTY"));
        file->obj.objsize = !strcmp(name, "EMPTY") ? 0 : sizeof payload;
        file->fptr = 0;
        opens++;
        return FR_OK;
    }
    assert(mode == (FA_WRITE | FA_CREATE_NEW));
    if (!strcmp(name, "OLD.BIN"))
        return FR_EXIST;
    assert(!strcmp(name, destination) || !strcmp(name, "EMPTY"));
    opens++;
    file->fptr = 0;
    return FR_OK;
}

FRESULT f_lseek(FIL* file, FSIZE_t offset)
{
    assert(peer && offset <= f_size(file));
    file->fptr = offset;
    return FR_OK;
}

FRESULT f_read(FIL* file, void* data, UINT len, UINT* actual)
{
    assert(peer && len && f_tell(file) + len <= f_size(file));
    *actual = short_read ? len - 1 : len;
    memcpy(data, payload + f_tell(file), *actual);
    file->fptr += *actual;
    return FR_OK;
}

FRESULT f_write(FIL* file, const void* data, UINT len, UINT* written)
{
    /* Simulate a slow SD write. First take an entire quoted window in
     * interrupt context, then hand off midway through an escape pair. */
    struct burst* b = &bursts[current];
    if (hook) {
        size_t limit = writes ? 1 : b->size;
        while (cursor < limit && hook(context, b->data[cursor])) {
            captured++;
            cursor++;
        }
    }
    assert(file->fptr + len <= sizeof output);
    *written = short_write ? len - 1 : len;
    memcpy(output + file->fptr, data, *written);
    file->fptr += *written;
    writes++;
    return FR_OK;
}

FRESULT f_close(FIL* file)
{
    assert(!hook);
    closes++;
    return FR_OK;
}

FRESULT f_unlink(const TCHAR* name)
{
    assert(closes && !strcmp(name, destination));
    removes++;
    return FR_OK;
}

static void expect(const char* reply)
{
    assert(++last < sizeof bursts / sizeof bursts[0]);
    bursts[last].reply = reply;
}

static void raw(uint8_t c)
{
    struct burst* b = &bursts[last];
    assert(b->size < sizeof b->data);
    b->data[b->size++] = c;
}

static void literal(const char* s)
{
    while (*s)
        raw(*s++);
}

static void quoted(uint8_t c)
{
    if ((c & 0x60) == 0) {
        raw(0x18);
        c ^= 0x40;
    }
    raw(c);
}

static void frame(uint8_t type, uint32_t offset)
{
    raw('*');
    raw(0x18);
    raw('A');
    quoted(type);
    uint16_t crc = _crc_xmodem_update(0, type);
    for (unsigned i = 0; i < 4; i++) {
        quoted(offset);
        crc = _crc_xmodem_update(crc, offset);
        offset >>= 8;
    }
    quoted(crc >> 8);
    quoted(crc);
}

static void block(const void* data, size_t size, uint8_t end)
{
    const uint8_t* bytes = data;
    uint16_t crc = 0;
    for (size_t i = 0; i < size; i++) {
        quoted(bytes[i]);
        crc = _crc_xmodem_update(crc, bytes[i]);
    }
    raw(0x18);
    raw(end);
    crc = _crc_xmodem_update(crc, end);
    quoted(crc >> 8);
    quoted(crc);
}

#define OFFER(info) do { frame(4, 0x01000000); block(info, sizeof(info), 'k'); } while (0)

static void reset(void)
{
    memset(bursts, 0, sizeof bursts);
    memset(output, 0, sizeof output);
    last = current = cursor = 0;
    opens = closes = writes = removes = captured = 0;
    short_write = short_read = false;
    peer = NULL;
    destination = "NEW.BIN";
}

static void begin(void)
{
    reset();
    literal(HEX "00000000000000\r\212");
    expect(INIT);
}

static void finish(const char* trailer)
{
    literal(HEX "0800000000022d\r\212");
    expect(HEX "0800000000022d\r\n");
    literal(trailer);
}

static void run(int result)
{
    assert(zm_receive() == result);
    assert(!hook && current == last && cursor == bursts[current].size);
    assert(opens == closes);
}

static void batch(bool corrupt)
{
    begin();
    OFFER("NEW.BIN\0002051 0 0");
    expect(START);
    frame(10, 0);
    block(payload, 1024, 'j');
    expect(ACK1);
    block(payload + 1024, 1024, 'j');
    expect(ACK2);
    block(payload + 2048, 3, 'h');
    frame(11, 2051);
    if (corrupt) {
        bursts[last].data[1] ^= 1;
        expect(RETRY);
        frame(10, 2048);
        block(payload + 2048, 3, 'h');
        frame(11, 2051);
    }
    expect(INIT);
    OFFER("OLD.BIN\00012");
    expect(SKIP);
    OFFER("EMPTY\0000");
    expect(START);
    frame(10, 0);
    block(NULL, 0, 'h');
    frame(11, 0);
    expect(INIT);
    finish("OO");
    run(ZM_SKIPPED);
    assert(opens == 2 && !removes && captured >= 2053);
    assert(!memcmp(output, payload, sizeof output));
}

static void failure(int error)
{
    expect(CANCEL);
    run(error);
    assert(removes == opens);
}

static void receive_names(void)
{
    begin();
    destination = "develope.md";
    OFFER("developer.md\0003 0 0");
    expect(START);
    frame(10, 0);
    block(payload, 3, 'h');
    frame(11, 3);
    expect(INIT);
    finish("O"); /* A lost final O must not hide the truncation warning. */
    run(ZM_TRUNCATED);
    assert(writes == 1 && !memcmp(output, payload, 3));

    /* A shortened extension collides with OLD.BIN. Keep both warnings. */
    begin();
    OFFER("OLD.BINARY\0000");
    expect(SKIP);
    finish(""); /* The sender may disconnect immediately after ZFIN. */
    run(ZM_TRUNCATED | ZM_SKIPPED);
    assert(!opens && !removes);

    /* The shortened name must also be used to remove a partial file. */
    begin();
    destination = "ABCDEFGH.TXT";
    OFFER("ABCDEFGHIJKLM.TXTEXT\0001");
    expect(START);
    literal("\030\030");
    failure(-1);
    assert(removes == 1);

    begin();
    OFFER("ABCDEFGHIDDEN/PATH.BIN\0000");
    failure(-1);
    assert(!opens);
    begin();
    OFFER("BAD.BIN.EXTRA\0000");
    failure(-1);
    assert(!opens);
}

static void start_send(void)
{
    reset();
    peer = "";
    literal(HEX "00000000000000\r\n\021");
}

static void send_test(int result, int count, char** paths)
{
    assert(zm_send(count, paths) == result);
    assert(current == last && cursor == bursts[current].size && !*peer);
    assert(!hook && opens == closes && !writes && !removes);
}

static void data(unsigned offset, unsigned length)
{
    frame(10, offset);
    block(payload + offset, length, 'k');
    raw(0x11);
}

static void end_send(void)
{
    literal(HEX "0800000000022d\r\n");
    expect(HEX "0800000000022d\r\212");
    literal("OO");
}

static void sender(void)
{
    char* paths[] = { "0:/DIR/NEW.BIN", "EMPTY", "EMPTY" };
    char* missing[] = { "MISSING" };
    /* A receiver started manually can send two ZRINITs. Request control
     * quoting for the first file and verify every escaped byte and CRC. */
    start_send();
    expect(HEX "0100000040e295\r\212\021");
    OFFER("NEW.BIN\0002051");
    raw(0x11);
    expect(INIT START);
    data(0, 1024);
    expect(ACK1);
    data(1024, 1024);
    expect(ACK2);
    data(2048, 3);
    expect(HEX "0303080000dcaf\r\212");
    literal(HEX "0b03080000de82\r\n\021");
    expect(INIT);
    OFFER("EMPTY\0000");
    raw(0x11);
    expect(START);
    literal(HEX "0b00000000ecff\r\n\021");
    expect(INIT);
    OFFER("EMPTY\0000");
    raw(0x11);
    expect(SKIP);
    end_send();
    send_test(1, 3, paths);

    /* Resume with a smaller window. Ignore a stale ACK, honor a rewind,
     * and retry ZEOF alone after a lost reply. */
    start_send();
    expect(HEX "0100020000c431\r\n");
    OFFER("NEW.BIN\0002051");
    raw(0x11);
    expect(HEX "090004000074bc\r\n");
    data(1024, 512);
    expect(ACK1);
    data(1024, 512);
    expect(HEX "03000600005c72\r\n");
    data(1536, 512);
    expect(HEX "090004000074bc\r\n");
    data(1024, 512);
    expect(HEX "03000600005c72\r\n");
    data(1536, 512);
    expect(ACK2);
    data(2048, 3);
    expect(HEX "0303080000dcaf\r\212");
    literal(HEX "0b03080000de82\r\n\021");
    expect("");
    literal(HEX "0b03080000de82\r\n\021");
    expect(INIT);
    end_send();
    send_test(0, 1, paths);

    reset();
    peer = "";
    send_test(-1, 1, missing);
    assert(!opens);

    start_send();
    expect("\030\030");
    literal(CANCEL);
    send_test(-1, 1, paths);

    start_send();
    expect(INIT);
    OFFER("NEW.BIN\0002051");
    raw(0x11);
    expect(HEX "0904080000cb2c\r\n"); /* Past EOF. */
    literal(CANCEL);
    send_test(-1, 1, paths);

    start_send();
    expect(INIT);
    OFFER("NEW.BIN\0002051");
    raw(0x11);
    expect(START);
    short_read = true;
    literal(CANCEL);
    send_test(-1, 1, paths);

    start_send();
    for (unsigned i = 0; i < 4; i++) {
        expect("");
        literal(HEX "00000000000000\r\n\021");
    }
    expect("");
    literal(CANCEL);
    send_test(-1, 1, paths);
}

int main(void)
{
    for (unsigned i = 0; i < 1024; i++)
        payload[i] = i;
    memset(payload + 1024, 0x18, 1024);
    memcpy(payload + 2048, "\021\023\377", 3);
    batch(false);
    batch(true);
    receive_names();

    begin();
    OFFER("NEW.BIN\0001024");
    expect(START);
    frame(10, 0);
    block(payload, 1024, 'h');
    expect(ACK1);
    block(NULL, 0, 'j'); /* sz sends an empty probe at an exact window. */
    frame(11, 1024);
    expect(INIT);
    finish("OO");
    run(0);
    assert(writes == 1 && !memcmp(output, payload, 1024));

    /* An invalid header, a bad subpacket CRC and a stale offset must
     * neither create a second file nor duplicate the first window. */
    begin();
    OFFER("NEW.BIN\0001024");
    bursts[last].data[4] ^= 1;
    expect(INIT);
    OFFER("NEW.BIN\0001024");
    expect(START);
    frame(10, 1);
    expect(START);
    frame(10, 0);
    block(payload, 1024, 'j');
    bursts[last].data[bursts[last].size - 1] ^= 1;
    expect(START);
    frame(10, 0);
    block(payload, 512, 'i');
    block(payload + 512, 512, 'k');
    expect(ACK1);
    frame(11, 1024);
    expect(INIT);
    finish("OO");
    run(0);
    assert(opens == 1 && writes == 1 && !memcmp(output, payload, 1024));

    begin();
    OFFER("../BAD\0000");
    failure(-1);
    assert(!opens);
    begin();
    OFFER("LOCK.BIN\0000");
    failure(-1);
    assert(!opens);
    begin();
    OFFER("NEW.BIN\0001");
    expect(START);
    literal(HEX "0800000000022d\r\212"); /* ZFIN before ZEOF is still fatal. */
    failure(-1);
    assert(removes == 1);
    begin();
    OFFER("NEW.BIN\0001");
    expect(START);
    frame(10, 0);
    block(payload, 2, 'h');
    failure(-1);
    assert(!writes);
    begin();
    OFFER("NEW.BIN\0002051");
    expect(START);
    frame(10, 0);
    block(payload, 1024, 'i');
    failure(-2);
    assert(!writes);
    begin();
    OFFER("NEW.BIN\0002051");
    expect(START);
    frame(10, 0);
    block(payload, 1024, 'j');
    expect(ACK1);
    short_write = true;
    failure(-1);
    assert(writes == 1);
    begin();
    OFFER("NEW.BIN\0002051");
    expect(START);
    literal("\030\030");
    failure(-1);

    begin();
    OFFER("NEW.BIN\0001");
    expect(START);
    for (unsigned i = 0; i < 4; i++)
        expect(START); /* Timeout waiting for ZDATA. */
    failure(-1);
    sender();
    return 0;
}
