/* z80ctrl control interface (CTRL/DATA ports 05h/06h) for HI-TECH Z80 C */
#ifndef _Z80CTRL_H
#define _Z80CTRL_H

#include <stdint.h>

#define Z8C_CTRL_SEL        0x05
#define Z8C_CTRL_DAT        0x06

/* Control commands */
#define Z8C_CMD_CANCEL      0x00
#define Z8C_CMD_SYSINFO     0x01
#define Z8C_CMD_DISK_INFO   0x02
#define Z8C_CMD_SPI_XFER    0x03
#define Z8C_CMD_GET_SPEED   0x04
#define Z8C_CMD_SET_SPEED   0x05
#define Z8C_CMD_GET_TICKS   0x10
#define Z8C_CMD_GET_SECS    0x11
#define Z8C_CMD_UPTIME_MS   0x12
#define Z8C_CMD_GET_RTC     0x13
#define Z8C_CMD_SET_TICKS   0x14
#define Z8C_CMD_SET_SECS    0x15
#define Z8C_CMD_SET_RTC     0x17

/* Native FAT file and directory commands */
#define Z8C_CMD_FOPEN       0x30
#define Z8C_CMD_FCLOSE_ALL  0x31
#define Z8C_CMD_FBUFFER     0x32
#define Z8C_CMD_FLENGTH     0x33
#define Z8C_CMD_FSEEK       0x34
#define Z8C_CMD_FTRUNC      0x35
#define Z8C_CMD_FSYNC       0x36
#define Z8C_CMD_FSTAT       0x37
#define Z8C_CMD_FOPENDIR    0x38
#define Z8C_CMD_FCHMOD      0x39
#define Z8C_CMD_FGETFREE    0x3A
#define Z8C_CMD_FMKDIR      0x3B
#define Z8C_CMD_FUNLINK     0x3C
#define Z8C_CMD_FRENAME     0x3D
#define Z8C_CMD_FCHDIR      0x3E
#define Z8C_CMD_FGETCWD     0x3F
#define Z8C_CMD_FREAD       0x40
#define Z8C_CMD_FWRITE      0x44
#define Z8C_CMD_FCLOSE      0x48
#define Z8C_CMD_FREADDIR    0x4C
#define Z8C_CMD_FCLOSDIR    0x4E

/* SYSINFO feature bits (low byte of feature word) */
#define Z8C_FEAT_NATIVE_FAT 0x01
#define Z8C_FEAT_BDOS_FAT   0x02
#define Z8C_FEAT_CPNET_FAT  0x04
#define Z8C_FEAT_BLOCK_DISK 0x08
#define Z8C_FEAT_FLOPPY     0x10
#define Z8C_FEAT_SIMH       0x20
#define Z8C_FEAT_SPI        0x40
#define Z8C_FEAT_RTC        0x80

/* FatFs open flags */
#define Z8C_FA_READ          0x01
#define Z8C_FA_WRITE         0x02
#define Z8C_FA_OPEN_EXISTING 0x00
#define Z8C_FA_CREATE_NEW    0x04
#define Z8C_FA_CREATE_ALWAYS 0x08
#define Z8C_FA_OPEN_ALWAYS   0x10
#define Z8C_FA_OPEN_APPEND   0x30

/* FatFs attributes */
#define Z8C_AM_RDO          0x01
#define Z8C_AM_HID          0x02
#define Z8C_AM_SYS          0x04
#define Z8C_AM_DIR          0x10
#define Z8C_AM_ARC          0x20

/* FatFs result codes */
#define Z8C_FR_OK                0
#define Z8C_FR_DISK_ERR          1
#define Z8C_FR_INT_ERR           2
#define Z8C_FR_NOT_READY         3
#define Z8C_FR_NO_FILE           4
#define Z8C_FR_NO_PATH           5
#define Z8C_FR_INVALID_NAME      6
#define Z8C_FR_DENIED            7
#define Z8C_FR_EXIST             8
#define Z8C_FR_INVALID_OBJECT    9
#define Z8C_FR_WRITE_PROTECTED   10
#define Z8C_FR_INVALID_DRIVE     11
#define Z8C_FR_NOT_ENABLED       12
#define Z8C_FR_NO_FILESYSTEM     13
#define Z8C_FR_MKFS_ABORTED      14
#define Z8C_FR_TIMEOUT           15
#define Z8C_FR_LOCKED            16
#define Z8C_FR_NOT_ENOUGH_CORE   17
#define Z8C_FR_TOO_MANY_OPEN     18
#define Z8C_FR_INVALID_PARAMETER 19

/* Transfer and bus-grant status codes */
#define Z8C_FAT_EOF         0xFD
#define Z8C_FAT_SHORT       0xFE
#define Z8C_ERR_MISSED      0xFF

typedef struct {
    uint8_t magic[2];
    uint8_t rev;
    uint16_t features;
    uint8_t acia[4];
    uint8_t spi_mask[7];
} z8c_sysinfo_t;

typedef struct {
    uint8_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t min;
    uint8_t sec;
} z8c_rtc_t;

/* 22-byte metadata record written by FSTAT / FREADDIR */
typedef struct {
    uint32_t size;
    uint16_t fdate;
    uint16_t ftime;
    uint8_t attrib;
    char name[13];
} z8c_stat_t;

/* Discovery, speed, timers, and RTC */
int      z8c_probe(z8c_sysinfo_t *info);
uint16_t z8c_features(void);
uint16_t z8c_get_speed(void);
void     z8c_set_speed(uint16_t khz);
uint32_t z8c_get_ticks(uint8_t *freq);
void     z8c_set_ticks(uint32_t ticks);
uint32_t z8c_get_secs(uint8_t *subtick);
void     z8c_set_secs(uint32_t secs);
uint32_t z8c_uptime_ms(void);
void     z8c_delay_ms(uint16_t ms);
uint8_t  z8c_rtc_get(z8c_rtc_t *rtc);
uint8_t  z8c_rtc_set(z8c_rtc_t *rtc);
uint8_t  z8c_bcd_to_dec(uint8_t b);
uint8_t  z8c_dec_to_bcd(uint8_t d);

/* Native FAT files and directories */
uint8_t z8c_fopen(char *path, uint8_t mode, uint8_t *handle, uint32_t *size);
uint8_t z8c_fclose(uint8_t handle);
uint8_t z8c_fclose_all(void);
uint8_t z8c_fread(uint8_t handle, void *buf, uint16_t len, uint16_t *actual);
uint8_t z8c_fwrite(uint8_t handle, void *buf, uint16_t len, uint16_t *actual);
uint8_t z8c_fseek(uint8_t handle, uint32_t pos, uint32_t *actual);
uint8_t z8c_ftrunc(uint8_t handle);
uint8_t z8c_fsync(uint8_t handle);
uint8_t z8c_fstat(char *path, z8c_stat_t *st);
uint8_t z8c_fopendir(char *path, z8c_stat_t *st, uint8_t *handle);
uint8_t z8c_freaddir(uint8_t handle);
uint8_t z8c_fclosdir(uint8_t handle);
uint8_t z8c_fmkdir(char *path);
uint8_t z8c_funlink(char *path);
uint8_t z8c_frename(char *old_path, char *new_path);
uint8_t z8c_fchdir(char *path);
uint8_t z8c_fgetcwd(char *buf, uint8_t cap, uint8_t *len);
uint8_t z8c_fchmod(char *path, uint8_t attr, uint8_t mask);
uint8_t z8c_fgetfree(uint32_t *free_kib, uint16_t *spc);

/* External MCP23S17 GPIO and SPI */
uint8_t z8c_iox_read(uint8_t chip, uint8_t bank, uint8_t reg);
void    z8c_iox_write(uint8_t chip, uint8_t bank, uint8_t reg, uint8_t val);
uint8_t z8c_spi_xfer(uint8_t sel, void *buf, uint16_t len);

#endif
