#include <assert.h>
#include <string.h>

#include "avr_uart.h"
#include "ffwrap.h"
#include "acia.h"
#include "cpmfs.h"
#include "diskimg.h"
#include "fat.h"

static uint16_t mock_rx[2];
static uint16_t mock_txfree[2];
static uint8_t mock_rx_byte[2];
static uint8_t mock_last_tx[2];
static unsigned tx_calls[2];

static FRESULT open_result = FR_OK;
#if FEAT_SIMH
static FRESULT close_result = FR_OK;
static unsigned open_calls, write_calls;
#endif
static uint8_t file_bytes[8];
static size_t file_len;
static size_t file_pos;
static uint8_t file_written[8];
static size_t file_written_len;

uint16_t uart_testrx(uint8_t uart) { return mock_rx[uart & 1]; }
uint16_t uart_txfree(uint8_t uart) { return mock_txfree[uart & 1]; }

uint8_t uart_getc(uint8_t uart)
{
    uart &= 1;
    if (mock_rx[uart] > 0)
        mock_rx[uart]--;
    return mock_rx_byte[uart];
}

void uart_putc(uint8_t uart, uint8_t d)
{
    uart &= 1;
    mock_last_tx[uart] = d;
    tx_calls[uart]++;
}

FRESULT ffw_open(FIL* fil, FILE* file, const TCHAR* filename, BYTE mode)
{
    (void)file;
    if (open_result != FR_OK)
        return open_result;
#if FEAT_SIMH
    open_calls++;
    if (mode == (FA_WRITE | FA_CREATE_ALWAYS)) {
        FIL candidate = { .obj.sclust = filename[0] };
        if (diskimg_has_file(&candidate) || fat_check_open(&candidate, true) != FR_OK)
            return FR_DENIED;
        file_written_len = 0;
    } else
#endif
        assert(mode == FA_READ || mode == (FA_WRITE | FA_OPEN_APPEND));
    fil->obj.sclust = filename[0];
    file_pos = 0;
    return FR_OK;
}

FRESULT ffw_close(FIL* fil)
{
#if FEAT_SIMH
    if (close_result != FR_OK)
        return close_result;
#endif
    fil->obj.sclust = 0;
    return FR_OK;
}

FRESULT ffw_read(FIL* fil, void* buff, UINT btr, UINT* br)
{
    (void)fil;
    size_t rem = file_pos < file_len ? file_len - file_pos : 0;
    *br = btr < rem ? btr : (UINT)rem;
    if (*br > 0) {
        memcpy(buff, file_bytes + file_pos, *br);
        file_pos += *br;
    }
    return FR_OK;
}

FRESULT ffw_write(FIL* fil, const void* buff, UINT btw, UINT* bw)
{
    (void)fil;
#if FEAT_SIMH
    write_calls++;
#endif
    size_t cap = sizeof file_written - file_written_len;
    *bw = btw < cap ? btw : (UINT)cap;
    if (*bw > 0) {
        memcpy(file_written + file_written_len, buff, *bw);
        file_written_len += *bw;
    }
    return *bw == btw ? FR_OK : FR_DENIED;
}

#if FEAT_SIMH
FRESULT ffw_seek(FIL* fil, FSIZE_t ofs)
{
    assert(fil->obj.sclust);
    file_pos = ofs;
    return FR_OK;
}
#endif

int printf_P(const char* format, ...)
{
    (void)format;
    return 0;
}

FRESULT cpmfs_close_cache(void) { return FR_OK; }
FRESULT fat_check_open(const FIL* file, bool writing)
{
    return acia_conflict(file, writing) ? FR_LOCKED : FR_OK;
}

static unsigned syncs;
FRESULT f_sync(FIL* fil) { assert(fil->obj.sclust); syncs++; return FR_OK; }
bool diskimg_has_file(const FIL* file) { return file->obj.sclust == 'd'; }
bool ffw_same_file(const FIL* a, const FIL* b) { return a->obj.sclust == b->obj.sclust; }

#if FEAT_SIMH
static void check_simh(void)
{
    open_result = FR_OK;
    acia_attach(1, ACIA_INPUT, ACIA_UART1, NULL);
    acia_attach(1, ACIA_OUTPUT, ACIA_UART1, NULL);
    mock_txfree[1] = 64;
    mock_rx[1] = 1;
    mock_rx_byte[1] = 'U';
    unsigned opens = open_calls;
    acia_control(1, 3);
    acia_simh_prepare_read();
    assert(acia_status(1) == 2 && mock_rx[1] == 1); // deferred callback skipped
    acia_simh_prepare_read();
    assert(!acia_simh_attach(ACIA_INPUT, "in.txt"));
    assert(!acia_simh_attach(ACIA_OUTPUT, "out.txt"));
    assert(open_calls == opens);
    assert(acia_status(1) == 2 && acia_status(1) == 3);
    assert(acia_read(1) == 'U');
    acia_attach(1, ACIA_INPUT, ACIA_UART0, NULL);
    acia_simh_prepare_read();
    assert(!acia_simh_attach(ACIA_INPUT, "in.txt"));
    assert(!(acia_status(1) & 1) && open_calls == opens);
    acia_attach(1, ACIA_INPUT, ACIA_UNATTACHED, NULL);
    assert(acia_simh_attach(ACIA_INPUT, "in.txt")); // output still UART1
    mock_txfree[1] = 0;
    assert(acia_status(1) == 1);
    mock_txfree[1] = 64;
    assert(acia_status(1) == 3);
    assert(acia_simh_detach(ACIA_INPUT));
    acia_attach(1, ACIA_OUTPUT, ACIA_UART0, NULL);
    assert(!acia_simh_attach(ACIA_OUTPUT, "out.txt"));
    acia_attach(1, ACIA_OUTPUT, ACIA_UNATTACHED, NULL);
    assert(!acia_attached(1));
    acia_simh_prepare_read();
    open_result = FR_NO_FILE;
    assert(!acia_simh_attach(ACIA_INPUT, "missing"));
    assert(acia_attached(1) && acia_status(1) == 2 && acia_read(1) == 0);
    open_result = FR_OK;
    file_bytes[0] = 0x1a;
    file_bytes[1] = 0x42;
    file_len = 2;
    assert(acia_simh_attach(ACIA_INPUT, "in.txt"));
    assert(acia_status(1) == 3 && acia_read(1) == 0x1a);
    assert(acia_status(1) == 3 && acia_read(1) == 0x42);
    assert(acia_status(1) == 3 && acia_read(1) == 0x1a);
    assert(acia_status(1) == 2 && acia_read(1) == 0);
    acia_simh_rewind();
    assert(acia_status(1) == 3 && acia_read(1) == 0x1a);
    close_result = FR_DISK_ERR;
    acia_simh_prepare_read();
    assert(!acia_simh_attach(ACIA_INPUT, "replacement"));
    assert(acia_conflict(&(FIL){ .obj.sclust = 'i' }, true));
    assert(acia_status(1) == 2 && acia_read(1) == 0);
    close_result = FR_OK;
    assert(acia_simh_attach(ACIA_INPUT, "replacement"));
    assert(acia_attached(1) && acia_status(1) == 3);
    open_result = FR_NO_FILE;
    assert(!acia_simh_attach(ACIA_INPUT, "missing"));
    assert(!acia_conflict(&(FIL){ .obj.sclust = 'r' }, true));
    assert(acia_status(1) == 2 && acia_read(1) == 0);
    open_result = FR_OK;
    assert(acia_simh_detach(ACIA_INPUT) && !acia_attached(1));

    acia_attach(1, ACIA_OUTPUT, ACIA_FILE, "out.txt");
    file_written_len = sizeof file_written;
    assert(acia_simh_attach(ACIA_OUTPUT, "out.txt") && file_written_len == 0);
    assert(acia_attached(1));
    for (unsigned i = 0; i < sizeof file_written; i++)
        acia_write(1, i);
    unsigned writes = write_calls;
    acia_write(1, 'X'); // full card
    acia_write(1, 'Y'); // discard after first failure
    assert(write_calls == writes + 1 && acia_status(1) == 2);
    close_result = FR_DISK_ERR;
    assert(!acia_simh_detach(ACIA_OUTPUT));
    acia_simh_end();
    assert(acia_conflict(&(FIL){ .obj.sclust = 'o' }, true));
    close_result = FR_OK;
    acia_simh_end();
    assert(!acia_attached(1));
    assert(!acia_simh_attach(ACIA_OUTPUT, "disk.img"));
    assert(!acia_attached(1));
    assert(acia_simh_attach(ACIA_OUTPUT, "out.txt"));
    assert(acia_attach(1, ACIA_OUTPUT, ACIA_UART1, NULL));
    acia_simh_end(); // monitor's replacement survives final exit
    acia_write(1, 'K');
    assert(mock_last_tx[1] == 'K');
    assert(acia_attach(1, ACIA_INPUT, ACIA_FILE, "in.txt"));
    acia_simh_end();
    assert(acia_read(1) == 0x1a && acia_status(1) == 3);
    acia_attach(1, ACIA_INPUT, ACIA_UNATTACHED, NULL);
}
#endif

int main(void)
{
    acia_init();
    assert(acia_uart_pairs() == 1);
    assert(acia_attached(0) && !acia_attached(1) && !acia_attached(2) && !acia_attached(3));
    assert(!acia_status(1) && !acia_status(2) && !acia_status(3));
    mock_rx[0] = 0;
    mock_rx[1] = 0;
    mock_txfree[0] = 64;
    mock_txfree[1] = 64;
    assert(acia_status(0) == 0x02);
#if FEAT_SIMH
    /* Reader and punch can attach straight from startup. */
    file_bytes[0] = 0x55;
    file_len = 1;
    acia_simh_prepare_read();
    assert(acia_simh_attach(ACIA_INPUT, "input.txt"));
    assert(acia_attached(1) && acia_status(1) == 3 && acia_read(1) == 0x55);
    assert(acia_simh_detach(ACIA_INPUT) && !acia_attached(1));
    assert(acia_simh_attach(ACIA_OUTPUT, "output.txt"));
    acia_write(1, 0x55);
    assert(file_written_len == 1 && file_written[0] == 0x55);
    assert(acia_simh_detach(ACIA_OUTPUT) && !acia_attached(1));
#endif
    assert(acia_attach(1, ACIA_INPUT, ACIA_UART1, NULL));
    assert(acia_uart_pairs() == 1);
    assert(acia_attach(1, ACIA_OUTPUT, ACIA_UART1, NULL));
    assert(acia_uart_pairs() == 3);
    assert(acia_status(1) == 0x02);

    /* FIFO-aware TDRE: TDRE stays 1 while txfree > 0, clears at 0. */
    mock_txfree[0] = 1;
    assert(acia_status(0) == 0x02);
    mock_txfree[0] = 0;
    assert(acia_status(0) == 0x00);
    mock_rx[0] = 5;
    assert(acia_status(0) == 0x01);
    mock_txfree[0] = 16;
    assert(acia_status(0) == 0x03);

    /* RomWBW ACIA_DETECT2 sequence on port 0 while port 1 stays independent. */
    acia_control(0, 0x03);
    assert(acia_status(0) == 0x00);
    assert(acia_status(1) == 0x02);
    acia_control(0, 0x02);
    assert((acia_status(0) & 0x0E) == 0x02);
    acia_control(0, 0x16);
    assert((acia_status(0) & 0x03) == 0x03);

    /* Port 1 Master Reset independence. */
    acia_control(1, 0x97);
    assert(acia_status(1) == 0x00);
    assert((acia_status(0) & 0x03) == 0x03);
    acia_control(1, 0x16);
    assert(acia_status(1) == 0x02);

    /* Data pass-through on UART endpoints. */
    mock_rx_byte[0] = 'Z';
    assert(acia_read(0) == 'Z');
    assert(mock_rx[0] == 4);
    acia_write(0, 'A');
    assert(tx_calls[0] == 1 && mock_last_tx[0] == 'A');

    /* ACIA_FILE and ACIA_UNATTACHED modes. */
    file_bytes[0] = 0x55;
    file_len = 1;
    file_written_len = 0;
    acia_attach(1, ACIA_INPUT, ACIA_FILE, "in.txt");
    acia_attach(1, ACIA_OUTPUT, ACIA_FILE, "out.txt");
    assert(acia_status(1) == 0x03);
    assert(acia_read(1) == 0x55);
    assert(acia_read(1) == 0x1A);
    acia_write(1, 0xAA);
    assert(file_written_len == 1 && file_written[0] == 0xAA);
    assert(acia_attach(1, ACIA_OUTPUT, ACIA_FILE, "out.txt"));
    assert(acia_attach(1, ACIA_INPUT, ACIA_FILE, "in.txt"));
    assert(acia_read(1) == 0x55); // Reattaching input rewinds it.
    acia_control(1, 0x03);
    assert(acia_status(1) == 0x00);
    acia_control(1, 0x02);
    assert(acia_status(1) == 0x03);

    assert(acia_conflict(&(FIL){ .obj.sclust = 'i' }, true));
    assert(!acia_conflict(&(FIL){ .obj.sclust = 'i' }, false));
    acia_attach(2, ACIA_INPUT, ACIA_FILE, "out.txt");
    acia_attach(2, ACIA_OUTPUT, ACIA_FILE, "in.txt");
    acia_attach(3, ACIA_OUTPUT, ACIA_FILE, "disk.img");
    assert(!acia_status(2) && !acia_status(3));
    acia_reset();
    assert(syncs == 1 && acia_status(1) == 3);
    acia_attach(1, ACIA_INPUT, ACIA_UNATTACHED, NULL);
    acia_attach(1, ACIA_OUTPUT, ACIA_UNATTACHED, NULL);
    assert(acia_status(1) == 0x00);
    assert(acia_read(1) == 0x00);
    acia_write(1, 'Q');
    assert(tx_calls[1] == 0);

    /* RIE + ACIA_RTSOFF gating on port 0. */
    mock_rx[0] = 3;
    mock_txfree[0] = 64;
    acia_control(0, 0x16); /* RTS asserted, RIE disabled */
    assert(acia_status(0) == 0x03);

    acia_control(0, 0x96); /* RIE enabled (0x80), RTS asserted */
    assert(acia_status(0) == 0x83);

    acia_control(0, 0xD6); /* ACIA_RTSOFF (0x40) | RIE (0x80) pauses RX */
    assert(acia_status(0) == 0x02);

    acia_control(0, 0x03); /* Master reset clears IRQ & status */
    assert(acia_status(0) == 0x00);

    acia_control(0, 0x96); /* Re-enable RIE + RTS resumes RX/IRQ status */
    assert(acia_status(0) == 0x83);

    /* Session teardown resets ACIA control state (RIE & Master Reset). */
    acia_reset();
    assert(acia_status(0) == 0x03);
    acia_attach(1, ACIA_INPUT, ACIA_UART1, NULL);
    acia_attach(1, ACIA_OUTPUT, ACIA_UART1, NULL);
    acia_control(0, 0x03);
    acia_control(1, 0x03);
    assert(acia_status(0) == 0 && acia_status(1) == 0);
    assert(acia_status(0) == 3 && acia_status(1) == 2);

    acia_attach(2, ACIA_INPUT, ACIA_UART1, NULL);
    acia_attach(2, ACIA_OUTPUT, ACIA_UART0, NULL);
    acia_attach(3, ACIA_INPUT, ACIA_UART0, NULL);
    acia_attach(3, ACIA_OUTPUT, ACIA_UART0, NULL);
    assert(acia_attached(0) && acia_attached(1) && acia_attached(2) && acia_attached(3));
    mock_rx[1] = 1;
    mock_rx_byte[1] = 'X';
    assert(acia_read(2) == 'X' && acia_read(3) == 'Z');
    open_result = FR_NO_FILE;
    acia_attach(2, ACIA_OUTPUT, ACIA_FILE, "missing");
    acia_write(2, 'K');
    assert(mock_last_tx[0] == 'K');

    /* The conflict scan includes both directions of the highest unit. */
    open_result = FR_OK;
    assert(acia_attach(3, ACIA_INPUT, ACIA_FILE, "last.txt"));
    assert(acia_conflict(&(FIL){ .obj.sclust = 'l' }, true));
    assert(!acia_conflict(&(FIL){ .obj.sclust = 'l' }, false));
    assert(acia_attach(3, ACIA_OUTPUT, ACIA_FILE, "end.txt"));
    assert(acia_conflict(&(FIL){ .obj.sclust = 'e' }, true));
    assert(acia_conflict(&(FIL){ .obj.sclust = 'e' }, false));
    assert(acia_attach(3, ACIA_INPUT, ACIA_UNATTACHED, NULL) && acia_attached(3));
    assert(acia_attach(3, ACIA_OUTPUT, ACIA_UNATTACHED, NULL) && !acia_attached(3));
#if FEAT_SIMH
    check_simh();
#endif
    return 0;
}
