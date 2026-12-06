#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "bdos.h"
#include "cpnet.h"
#include "disk.h"
#include "filedma.h"
#include "hdisk.h"
#include "io.h"
#include "msxkey.h"
#include "rtc.h"
#include "sio.h"
#include "tms9918.h"
#include "z8csys.h"

static uint8_t address, bus_in, bus_latch, control;
static bool driving;
static unsigned bus_outputs, busrq_lo_calls;
static unsigned gpio_reads, gpio_writes;
static unsigned rtc_reads, rtc_writes;
static unsigned status_reads, reg_writes, sio0_ctrls, hdisk_resets, hdisk_cmds;
static unsigned cpnet_statuses, cpnet_ctrls, cpnet_reads, cpnet_writes;
static unsigned sctim_reads, sctim_writes, irq_syncs;
static uint8_t last_dev, last_reg, last_data, msx_row;

void mock_gpio_direction(uint8_t port, uint8_t mask, bool output)
{
    assert(port == C && mask == GPIO_ALL);
    driving = output;
    if (output)
        bus_outputs++;
}

void mock_gpio_write(uint8_t port, uint8_t value)
{
    if (port == A) {
        address = value;
    } else {
        assert(port == C);
        bus_latch = value;
    }
}

uint8_t mock_gpio_read(uint8_t port)
{
    switch (port) {
    case A:
        return address;
    case C:
        return driving ? bus_latch : bus_in;
    case D:
        return control;
    default:
        assert(0);
        return 0;
    }
}

void mock_gpio_control(uint8_t port, uint8_t mask, bool high)
{
    if (port == B) {
        assert(mask == BUSRQ);
        if (!high)
            busrq_lo_calls++;
    } else {
        assert(port == D && mask == RD);
        if (high)
            control |= mask;
        else
            control &= ~mask;
    }
}

void mock_gpio_toggle(uint8_t port, uint8_t mask) { assert(0); }
void iox0_set(uint8_t reg, uint8_t mask) { assert(mask == IORQ); }
void iox0_clear(uint8_t reg, uint8_t mask) { assert(mask == IORQ); }
void clk_run(void) {}
void clk_stop(void) {}
uint8_t bus_request(void) { assert(0); return 0; }
uint8_t bus_release(void) { assert(0); return 0; }
static char list_buf[2048];
static size_t list_len;

static void mock_reset_list(void)
{
    list_len = 0;
    list_buf[0] = '\0';
}

int printf_P(const char* format, ...)
{
    char fmt[128];
    size_t j = 0;
    for (size_t i = 0; format[i] != '\0' && j + 1 < sizeof fmt; i++) {
        if (format[i] == '%' && format[i + 1] == 'S') {
            fmt[j++] = '%';
            fmt[j++] = 's';
            i++;
        } else if (format[i] == '%' && format[i + 1] == '-' &&
                   format[i + 2] == '8' && format[i + 3] == 'S') {
            memcpy(fmt + j, "%-8s", 4);
            j += 4;
            i += 3;
        } else {
            fmt[j++] = format[i];
        }
    }
    fmt[j] = '\0';

    va_list args;
    va_start(args, format);
    int n = vsnprintf(list_buf + list_len, sizeof list_buf - list_len, fmt, args);
    va_end(args);
    if (n > 0 && list_len + (size_t)n < sizeof list_buf)
        list_len += (size_t)n;
    return 0;
}

uint8_t iox_read(uint8_t dev, uint8_t reg)
{
    gpio_reads++;
    last_dev = dev;
    last_reg = reg;
    return 0x96;
}

void iox_write(uint8_t dev, uint8_t reg, uint8_t data)
{
    gpio_writes++;
    last_dev = dev;
    last_reg = reg;
    last_data = data;
}

uint8_t rtc_read(uint8_t reg)
{
    rtc_reads++;
    last_reg = reg;
    return 0x81;
}

void rtc_write(uint8_t reg, uint8_t data)
{
    rtc_writes++;
    last_reg = reg;
    last_data = data;
}

uint8_t tms_detect(void) { return TMS_BASE; }

void tms_save_status(uint8_t data)
{
    status_reads++;
    last_data = data;
}

void tms_save_reg(uint8_t data)
{
    reg_writes++;
    last_data = data;
}

uint8_t msx_scanrow(void) { return 0xc7; }
void msx_setrow(uint8_t row) { msx_row = row; }

/* Other devices are linked into the production tables. */
uint8_t sio0_read(void) { assert(0); return 0; }
uint8_t sio1_read(void) { assert(0); return 0; }
uint8_t sio0_status(void) { assert(0); return 0; }
uint8_t sio1_status(void) { assert(0); return 0; }
void sio0_write(uint8_t data) { assert(0); }
void sio1_write(uint8_t data) { assert(0); }
void sio0_control(uint8_t data) { sio0_ctrls++; last_data = data; }
void sio1_control(uint8_t data) { assert(0); }
uint8_t drive_status(void) { assert(0); return 0; }
uint8_t drive_sector(void) { assert(0); return 0; }
uint8_t drive_read(void) { assert(0); return 0; }
void drive_select(uint8_t data) { assert(0); }
void drive_control(uint8_t data) { assert(0); }
void drive_write(uint8_t data) { assert(0); }
uint8_t file_dma_reset(void) { assert(0); return 0; }
void file_dma_command(uint8_t data) { assert(0); }
uint8_t bdos_dma_reset(void) { assert(0); return 0; }
void bdos_dma_command(uint8_t data) { assert(0); }
uint8_t hdisk_dma_reset(void) { hdisk_resets++; return HDISK_MAGIC; }
void hdisk_dma_command(uint8_t data) { hdisk_cmds++; last_data = data; }
uint8_t cpnet_ser_status(void) { cpnet_statuses++; return 0x02; }
void cpnet_ser_control(uint8_t data) { cpnet_ctrls++; last_data = data; }
uint8_t cpnet_ser_read(void) { cpnet_reads++; return 0x06; }
void cpnet_ser_write(uint8_t data) { cpnet_writes++; last_data = data; }
uint8_t sctim_read(void) { sctim_reads++; return 0x82; }
void sctim_write(uint8_t data) { sctim_writes++; last_data = data; }

static void mock_irq_sync(void)
{
    /* Must run while Z80 is still held in /WAIT, before BUSRQ_LO releases it. */
    assert(busrq_lo_calls == 0);
    irq_syncs++;
}

static uint8_t request(uint8_t port, uint8_t signals, uint8_t data)
{
    address = port;
    control = signals;
    bus_in = data;
    bus_outputs = 0;
    busrq_lo_calls = 0;
    uint8_t result = iorq_dispatch();
    assert(!driving);
    return result;
}

static void check_device_registers(void)
{
    request(0x00, RD, 0x03);
    request(0x01, RD, 0x07);
    assert(request(0x00, WR, 0xff) == 0x03);
    assert(request(0x01, WR, 0xff) == 0x07);

    assert(request(0x02, WR, 0xff) == 0x96);
    assert(gpio_reads == 1 && gpio_writes == 0);
    assert(last_dev == 0x03 && last_reg == 0x07 && bus_outputs == 1);

    request(0x02, RD, 0xb7);
    assert(gpio_reads == 1 && gpio_writes == 1);
    assert(last_dev == 0x03 && last_reg == 0x07 && last_data == 0xb7);
    assert(bus_outputs == 0);

    assert(request(0x03, WR, 0x00) == 0xff && bus_outputs == 1);
    request(0x03, RD, 0x5a);
    assert(gpio_reads == 1 && gpio_writes == 1 && bus_outputs == 0);

    request(0x00, RD, 0x08); // Unsupported device ID.
    assert(request(0x02, WR, 0x00) == 0xff);
    request(0x02, RD, 0x5a);
    assert(gpio_reads == 1 && gpio_writes == 1);

    request(0x00, RD, 0x00); // RTC device ID.
#ifdef USE_RTC
    assert(request(0x02, WR, 0xff) == 0x81);
    assert(rtc_reads == 1 && rtc_writes == 0 && last_reg == 0x07);
    request(0x02, RD, 0xd0);
    assert(rtc_reads == 1 && rtc_writes == 1 && last_reg == 0x07 && last_data == 0xd0);
#else
    assert(request(0x02, WR, 0x00) == 0xff);
    request(0x02, RD, 0xd0);
    assert(rtc_reads == 0 && rtc_writes == 0);
#endif
}

static void check_other_ports(void)
{
    assert(request(TMS_BASE + 1, WR, 0x4d) == 0x4d);
    assert(status_reads == 1 && reg_writes == 0 && last_data == 0x4d && bus_outputs == 0);
    request(TMS_BASE + 1, RD, 0x5e);
    assert(status_reads == 1 && reg_writes == 1 && last_data == 0x5e && bus_outputs == 0);

    assert(request(0x75, WR, 0xff) == 0xff && bus_outputs == 0);
    iorq_assign(0x76, IORQ_RW, EXT_UNKNOWN);
    assert(request(0x76, WR, 0x35) == 0x35 && bus_outputs == 0);
    assert(status_reads == 1);

    assert(request(MSX_KEY_BASE, WR, 0xff) == 0xc7 && bus_outputs == 1);
    request(MSX_KEY_BASE + 1, RD, 0x04);
    assert(msx_row == 0x04 && bus_outputs == 0);

    request(0x80, RD, 0x03);
    assert(sio0_ctrls == 1 && last_data == 0x03 && bus_outputs == 0);

    assert(request(0x07, WR, 0xff) == HDISK_MAGIC && bus_outputs == 1);
    assert(hdisk_resets == 1);
    request(0x07, RD, 0x42);
    assert(hdisk_cmds == 1 && last_data == 0x42 && bus_outputs == 0);

    assert(request(0x0D, WR, 0xff) == 0x02 && bus_outputs == 1);
    assert(cpnet_statuses == 1);
    request(0x0D, RD, 0x16);
    assert(cpnet_ctrls == 1 && last_data == 0x16 && bus_outputs == 0);
    assert(request(0x0E, WR, 0xff) == 0x06 && bus_outputs == 1);
    assert(cpnet_reads == 1);
    request(0x0E, RD, 0x05);
    assert(cpnet_writes == 1 && last_data == 0x05 && bus_outputs == 0);

    irq_sync_function = mock_irq_sync;
    assert(request(0x0F, WR, 0xff) == 0x82 && bus_outputs == 1);
    assert(sctim_reads == 1 && irq_syncs == 1 && busrq_lo_calls == 1);
    request(0x0F, RD, 0xff);
    assert(sctim_writes == 1 && last_data == 0xff && irq_syncs == 2 && busrq_lo_calls == 1);
    irq_sync_function = NULL;
}

static void check_device_lookup_and_listing(void)
{
    assert(iorq_deviceid("none") == DEV_UNASSIGNED);
    assert(iorq_deviceid("UART0D") == EMU_ACIA0_DATA);
    assert(iorq_deviceid("msxrow") == EMU_MSXKEY_ROW);
    assert(iorq_deviceid("tmsreg") == EXT_TMS_REG);
    assert(iorq_deviceid("sn76489") == EXT_SN76489);
    assert(iorq_deviceid("z80ctrl") == Z80CTRL_DMA);
    assert(iorq_deviceid("cpnets") == Z80CTRL_CPNET_STATUS);
    assert(iorq_deviceid("cpnetd") == Z80CTRL_CPNET_DATA);
    assert(iorq_deviceid("sctim") == Z80CTRL_SCTIM);
    assert(iorq_deviceid("unknown_dev") == DEV_INVALID);

    iorq_assign(0x60, IORQ_READ, EMU_ACIA0_STATUS);
    iorq_assign(0x61, IORQ_WRITE, EMU_ACIA0_DATA);
    iorq_assign(0x62, IORQ_READ, EMU_ACIA1_STATUS);
    iorq_assign(0x62, IORQ_WRITE, EMU_ACIA1_DATA);
    iorq_assign(0xfe, IORQ_RW, EXT_SN76489);
    iorq_assign(0xff, IORQ_RW, EXT_SN76489);

    mock_reset_list();
    iorq_list();
    assert(strstr(list_buf, "   0D RW cpnets") != NULL);
    assert(strstr(list_buf, "   0E RW cpnetd") != NULL);
    assert(strstr(list_buf, "   60 R  uart0s") != NULL);
    assert(strstr(list_buf, "   61  W uart0d") != NULL);
    assert(strstr(list_buf, "   62 R  uart1s") != NULL);
    assert(strstr(list_buf, "   62  W uart1d") != NULL);
    assert(strstr(list_buf, "FE-FF RW sn76489") != NULL);
}

int main(void)
{
    bus_in = 0xff;
    iorq_init();
    check_device_registers();
    check_other_ports();
    check_device_lookup_and_listing();
    return 0;
}
