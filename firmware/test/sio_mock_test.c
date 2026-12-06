#include <assert.h>
#include <string.h>

#include "avr_uart.h"
#include "ffwrap.h"
#include "sio.h"

static uint16_t mock_rx[2];
static uint16_t mock_txfree[2];
static uint8_t mock_rx_byte[2];
static uint8_t mock_last_tx[2];
static unsigned tx_calls[2];

static FRESULT open_result = FR_OK;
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
    (void)filename;
    (void)mode;
    if (open_result != FR_OK)
        return open_result;
    fil->obj.sclust = 1;
    file_pos = 0;
    return FR_OK;
}

FRESULT ffw_close(FIL* fil)
{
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
    size_t cap = sizeof file_written - file_written_len;
    *bw = btw < cap ? btw : (UINT)cap;
    if (*bw > 0) {
        memcpy(file_written + file_written_len, buff, *bw);
        file_written_len += *bw;
    }
    return FR_OK;
}

int printf_P(const char* format, ...)
{
    (void)format;
    return 0;
}

int main(void)
{
    /* Legacy default state before guest writes ACIA control. */
    mock_rx[0] = 0;
    mock_rx[1] = 0;
    mock_txfree[0] = 64;
    mock_txfree[1] = 64;
    assert(sio0_status() == 0x02);
    assert(sio1_status() == 0x02);

    /* FIFO-aware TDRE: TDRE stays 1 while txfree > 0, clears at 0. */
    mock_txfree[0] = 1;
    assert(sio0_status() == 0x02);
    mock_txfree[0] = 0;
    assert(sio0_status() == 0x00);
    mock_rx[0] = 5;
    assert(sio0_status() == 0x01);
    mock_txfree[0] = 16;
    assert(sio0_status() == 0x03);

    /* RomWBW ACIA_DETECT2 sequence on port 0 while port 1 stays independent. */
    sio0_control(0x03);
    assert(sio0_status() == 0x00);
    assert(sio1_status() == 0x02);
    sio0_control(0x02);
    assert((sio0_status() & 0x0E) == 0x02);
    sio0_control(0x16);
    assert((sio0_status() & 0x03) == 0x03);

    /* Port 1 Master Reset independence. */
    sio1_control(0x97);
    assert(sio1_status() == 0x00);
    assert((sio0_status() & 0x03) == 0x03);
    sio1_control(0x16);
    assert(sio1_status() == 0x02);

    /* Data pass-through on UART endpoints. */
    mock_rx_byte[0] = 'Z';
    assert(sio0_read() == 'Z');
    assert(mock_rx[0] == 4);
    sio0_write('A');
    assert(tx_calls[0] == 1 && mock_last_tx[0] == 'A');

    /* SIO_FILE and SIO_UNATTACHED modes. */
    file_bytes[0] = 0x55;
    file_len = 1;
    file_written_len = 0;
    sio_attach(1, SIO_INPUT, SIO_FILE, "in.txt");
    sio_attach(1, SIO_OUTPUT, SIO_FILE, "out.txt");
    assert(sio1_status() == 0x03);
    assert(sio1_read() == 0x55);
    assert(sio1_read() == 0x1A);
    sio1_write(0xAA);
    assert(file_written_len == 1 && file_written[0] == 0xAA);
    sio1_control(0x03);
    assert(sio1_status() == 0x00);
    sio1_control(0x02);
    assert(sio1_status() == 0x03);

    sio_attach(1, SIO_INPUT, SIO_UNATTACHED, NULL);
    sio_attach(1, SIO_OUTPUT, SIO_UNATTACHED, NULL);
    assert(sio1_status() == 0x00);
    assert(sio1_read() == 0x00);
    sio1_write('Q');
    assert(tx_calls[1] == 0);

    /* RIE + ACIA_RTSOFF gating on port 0. */
    mock_rx[0] = 3;
    mock_txfree[0] = 64;
    sio0_control(0x16); /* RTS asserted, RIE disabled */
    assert(sio0_status() == 0x03);
    assert(!sio0_irq_pending());

    sio0_control(0x96); /* RIE enabled (0x80), RTS asserted */
    assert(sio0_status() == 0x83);
    assert(sio0_irq_pending());

    sio0_control(0xD6); /* ACIA_RTSOFF (0x40) | RIE (0x80) pauses RX */
    assert(sio0_status() == 0x02);
    assert(!sio0_irq_pending());

    sio0_control(0x03); /* Master reset clears IRQ & status */
    assert(sio0_status() == 0x00);
    assert(!sio0_irq_pending());

    sio0_control(0x96); /* Re-enable RIE + RTS resumes RX/IRQ */
    assert(sio0_status() == 0x83);
    assert(sio0_irq_pending());

    /* Session teardown resets ACIA control state (RIE & Master Reset). */
    sio_reset();
    assert(sio0_status() == 0x03);
    assert(!sio0_irq_pending());
    sio_attach(1, SIO_INPUT, SIO_UART1, NULL);
    sio_attach(1, SIO_OUTPUT, SIO_UART1, NULL);
    sio0_control(0x03);
    sio1_control(0x03);
    assert(sio0_status() == 0x00 && sio1_status() == 0x00);
    sio_reset();
    assert(sio0_status() == 0x03 && sio1_status() == 0x02);

    return 0;
}
