/* z80ctrl control-interface client library for HI-TECH Z80 C 3.09 */
#include <sys.h>
#include "z80ctrl.h"

static void out16(uint16_t v)
{
    outp(Z8C_CTRL_DAT, (int)(v & 0xFF));
    outp(Z8C_CTRL_DAT, (int)((v >> 8) & 0xFF));
}

static void out32(uint32_t v)
{
    out16((uint16_t)(v & 0xFFFFL));
    out16((uint16_t)((v >> 16) & 0xFFFFL));
}

static uint16_t in16(void)
{
    uint16_t lo;
    uint16_t hi;
    lo = (uint16_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    hi = (uint16_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    return lo | (hi << 8);
}

static uint32_t in32(void)
{
    uint32_t lo;
    uint32_t hi;
    lo = (uint32_t)in16();
    hi = (uint32_t)in16();
    return lo | (hi << 16);
}

static uint8_t iox_cmd(uint8_t chip, uint8_t bank, uint8_t reg)
{
    return (uint8_t)(0x80 | ((chip & 7) << 3) | ((bank & 1) << 2) | (reg & 3));
}

int z8c_probe(z8c_sysinfo_t *info)
{
    uint8_t b[16];
    uint8_t i;

    outp(Z8C_CTRL_SEL, Z8C_CMD_SYSINFO);
    if ((inp(Z8C_CTRL_SEL) & 0xFF) != 16)
        return 0;
    for (i = 0; i < 16; i++)
        b[i] = (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    if (b[0] != 0x5A || b[1] != 0x38 || b[2] != 2)
        return 0;
    if (info != NULL) {
        info->magic[0] = b[0];
        info->magic[1] = b[1];
        info->rev = b[2];
        info->features = (uint16_t)b[3] | ((uint16_t)b[4] << 8);
        for (i = 0; i < 4; i++)
            info->acia[i] = b[5 + i];
        for (i = 0; i < 7; i++)
            info->spi_mask[i] = b[9 + i];
    }
    return 1;
}

uint16_t z8c_features(void)
{
    z8c_sysinfo_t info;
    if (!z8c_probe(&info))
        return 0;
    return info.features;
}

uint16_t z8c_get_speed(void)
{
    outp(Z8C_CTRL_SEL, Z8C_CMD_GET_SPEED);
    return in16();
}

void z8c_set_speed(uint16_t khz)
{
    outp(Z8C_CTRL_SEL, Z8C_CMD_SET_SPEED);
    out16(khz);
}

uint32_t z8c_get_ticks(uint8_t *freq)
{
    uint32_t v;
    uint8_t f;
    outp(Z8C_CTRL_SEL, Z8C_CMD_GET_TICKS);
    v = in32();
    f = (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    if (freq != NULL)
        *freq = f;
    return v;
}

void z8c_set_ticks(uint32_t ticks)
{
    outp(Z8C_CTRL_SEL, Z8C_CMD_SET_TICKS);
    out32(ticks);
}

uint32_t z8c_get_secs(uint8_t *subtick)
{
    uint32_t v;
    uint8_t s;
    outp(Z8C_CTRL_SEL, Z8C_CMD_GET_SECS);
    v = in32();
    s = (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    if (subtick != NULL)
        *subtick = s;
    return v;
}

void z8c_set_secs(uint32_t secs)
{
    outp(Z8C_CTRL_SEL, Z8C_CMD_SET_SECS);
    out32(secs);
}

uint32_t z8c_uptime_ms(void)
{
    outp(Z8C_CTRL_SEL, Z8C_CMD_UPTIME_MS);
    return in32();
}

void z8c_delay_ms(uint16_t ms)
{
    uint32_t start;
    start = z8c_uptime_ms();
    while ((uint32_t)(z8c_uptime_ms() - start) < (uint32_t)ms)
        ;
}

uint8_t z8c_rtc_get(z8c_rtc_t *rtc)
{
    uint8_t st;
    uint8_t y, mo, d, h, mi, s;
    outp(Z8C_CTRL_SEL, Z8C_CMD_GET_RTC);
    st = (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    y  = (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    mo = (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    d  = (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    h  = (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    mi = (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    s  = (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    if (rtc != NULL) {
        rtc->year = y;
        rtc->month = mo;
        rtc->day = d;
        rtc->hour = h;
        rtc->min = mi;
        rtc->sec = s;
    }
    return st;
}

uint8_t z8c_rtc_set(z8c_rtc_t *rtc)
{
    outp(Z8C_CTRL_SEL, Z8C_CMD_SET_RTC);
    outp(Z8C_CTRL_DAT, rtc->year);
    outp(Z8C_CTRL_DAT, rtc->month);
    outp(Z8C_CTRL_DAT, rtc->day);
    outp(Z8C_CTRL_DAT, rtc->hour);
    outp(Z8C_CTRL_DAT, rtc->min);
    outp(Z8C_CTRL_DAT, rtc->sec);
    return (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
}

uint8_t z8c_bcd_to_dec(uint8_t b)
{
    return (uint8_t)(((b >> 4) * 10) + (b & 0x0F));
}

uint8_t z8c_dec_to_bcd(uint8_t d)
{
    return (uint8_t)(((d / 10) << 4) | (d % 10));
}

uint8_t z8c_fopen(char *path, uint8_t mode, uint8_t *handle, uint32_t *size)
{
    uint8_t rc;
    uint32_t sz;
    outp(Z8C_CTRL_SEL, Z8C_CMD_FOPEN);
    out16((uint16_t)path);
    outp(Z8C_CTRL_DAT, mode);
    rc = (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    sz = in32();
    if (rc == Z8C_ERR_MISSED)
        return Z8C_ERR_MISSED;
    if (rc & 0x80)
        return (uint8_t)(rc & 0x7F);
    if (handle != NULL)
        *handle = rc;
    if (size != NULL)
        *size = sz;
    return Z8C_FR_OK;
}

uint8_t z8c_fclose(uint8_t handle)
{
    if (handle >= 4)
        return Z8C_FR_INVALID_OBJECT;
    outp(Z8C_CTRL_SEL, (int)(Z8C_CMD_FCLOSE + handle));
    return (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
}

uint8_t z8c_fclose_all(void)
{
    outp(Z8C_CTRL_SEL, Z8C_CMD_FCLOSE_ALL);
    return (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
}

static uint8_t fat_rw(uint8_t op, uint8_t handle, uint16_t buf, uint16_t len, uint16_t *actual)
{
    uint8_t st;
    uint16_t n;
    if (handle >= 4) {
        if (actual != NULL)
            *actual = 0;
        return Z8C_FR_INVALID_OBJECT;
    }
    outp(Z8C_CTRL_SEL, Z8C_CMD_FBUFFER);
    out16(buf);
    outp(Z8C_CTRL_SEL, Z8C_CMD_FLENGTH);
    out16(len);
    outp(Z8C_CTRL_SEL, (int)(op + handle));
    st = (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    if (st == 0) {
        if (actual != NULL)
            *actual = len;
        return Z8C_FR_OK;
    }
    n = in16();
    if (actual != NULL)
        *actual = n;
    if (st == Z8C_FAT_EOF || st == Z8C_FAT_SHORT)
        return Z8C_FR_OK;
    return st;
}

uint8_t z8c_fread(uint8_t handle, void *buf, uint16_t len, uint16_t *actual)
{
    return fat_rw(Z8C_CMD_FREAD, handle, (uint16_t)buf, len, actual);
}

uint8_t z8c_fwrite(uint8_t handle, void *buf, uint16_t len, uint16_t *actual)
{
    return fat_rw(Z8C_CMD_FWRITE, handle, (uint16_t)buf, len, actual);
}

uint8_t z8c_fseek(uint8_t handle, uint32_t pos, uint32_t *actual)
{
    uint8_t st;
    uint32_t act;
    outp(Z8C_CTRL_SEL, Z8C_CMD_FSEEK);
    outp(Z8C_CTRL_DAT, handle);
    out32(pos);
    st = (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    act = in32();
    if (actual != NULL)
        *actual = act;
    return st;
}

uint8_t z8c_ftrunc(uint8_t handle)
{
    outp(Z8C_CTRL_SEL, Z8C_CMD_FTRUNC);
    outp(Z8C_CTRL_DAT, handle);
    return (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
}

uint8_t z8c_fsync(uint8_t handle)
{
    outp(Z8C_CTRL_SEL, Z8C_CMD_FSYNC);
    outp(Z8C_CTRL_DAT, handle);
    return (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
}

uint8_t z8c_fstat(char *path, z8c_stat_t *st)
{
    outp(Z8C_CTRL_SEL, Z8C_CMD_FSTAT);
    out16((uint16_t)path);
    out16((uint16_t)st);
    return (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
}

uint8_t z8c_fopendir(char *path, z8c_stat_t *st, uint8_t *handle)
{
    uint8_t rc;
    outp(Z8C_CTRL_SEL, Z8C_CMD_FOPENDIR);
    out16((uint16_t)path);
    out16((uint16_t)st);
    rc = (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    if (rc == Z8C_ERR_MISSED)
        return Z8C_ERR_MISSED;
    if (rc & 0x80)
        return (uint8_t)(rc & 0x7F);
    if (handle != NULL)
        *handle = rc;
    return Z8C_FR_OK;
}

uint8_t z8c_freaddir(uint8_t handle)
{
    if (handle >= 2)
        return Z8C_FR_INVALID_OBJECT;
    outp(Z8C_CTRL_SEL, (int)(Z8C_CMD_FREADDIR + handle));
    return (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
}

uint8_t z8c_fclosdir(uint8_t handle)
{
    if (handle >= 2)
        return Z8C_FR_INVALID_OBJECT;
    outp(Z8C_CTRL_SEL, (int)(Z8C_CMD_FCLOSDIR + handle));
    return (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
}

uint8_t z8c_fmkdir(char *path)
{
    outp(Z8C_CTRL_SEL, Z8C_CMD_FMKDIR);
    out16((uint16_t)path);
    return (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
}

uint8_t z8c_funlink(char *path)
{
    outp(Z8C_CTRL_SEL, Z8C_CMD_FUNLINK);
    out16((uint16_t)path);
    return (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
}

uint8_t z8c_frename(char *old_path, char *new_path)
{
    outp(Z8C_CTRL_SEL, Z8C_CMD_FRENAME);
    out16((uint16_t)old_path);
    out16((uint16_t)new_path);
    return (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
}

uint8_t z8c_fchdir(char *path)
{
    outp(Z8C_CTRL_SEL, Z8C_CMD_FCHDIR);
    out16((uint16_t)path);
    return (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
}

uint8_t z8c_fgetcwd(char *buf, uint8_t cap, uint8_t *len)
{
    uint8_t st;
    uint8_t n;
    outp(Z8C_CTRL_SEL, Z8C_CMD_FGETCWD);
    out16((uint16_t)buf);
    outp(Z8C_CTRL_DAT, cap);
    st = (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    n = (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    if (len != NULL)
        *len = n;
    return st;
}

uint8_t z8c_fchmod(char *path, uint8_t attr, uint8_t mask)
{
    outp(Z8C_CTRL_SEL, Z8C_CMD_FCHMOD);
    out16((uint16_t)path);
    outp(Z8C_CTRL_DAT, attr);
    outp(Z8C_CTRL_DAT, mask);
    return (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
}

uint8_t z8c_fgetfree(uint32_t *free_kib, uint16_t *spc)
{
    uint8_t st;
    uint32_t kib;
    uint16_t s;
    outp(Z8C_CTRL_SEL, Z8C_CMD_FGETFREE);
    st = (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
    kib = in32();
    s = in16();
    if (free_kib != NULL)
        *free_kib = kib;
    if (spc != NULL)
        *spc = s;
    return st;
}

uint8_t z8c_iox_read(uint8_t chip, uint8_t bank, uint8_t reg)
{
    outp(Z8C_CTRL_SEL, iox_cmd(chip, bank, reg));
    return (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
}

void z8c_iox_write(uint8_t chip, uint8_t bank, uint8_t reg, uint8_t val)
{
    outp(Z8C_CTRL_SEL, iox_cmd(chip, bank, reg));
    outp(Z8C_CTRL_DAT, val);
}

uint8_t z8c_spi_xfer(uint8_t sel, void *buf, uint16_t len)
{
    if (len == 0 || len > 256)
        return 0x02;
    outp(Z8C_CTRL_SEL, Z8C_CMD_SPI_XFER);
    outp(Z8C_CTRL_DAT, sel);
    outp(Z8C_CTRL_DAT, (uint8_t)(len & 0xFF));
    out16((uint16_t)buf);
    return (uint8_t)(inp(Z8C_CTRL_DAT) & 0xFF);
}
