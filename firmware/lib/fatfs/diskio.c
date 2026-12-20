/*-----------------------------------------------------------------------*/
/**
 * @file
 * @ingroup peripherals
 * @brief FatFs disk callbacks that route physical drive requests to the SD backend.
 */
/*  (C)ChaN, 2016                                                        */
/*-----------------------------------------------------------------------*/
/* If a working storage control module is available, it should be        */
/* attached to the FatFs via a glue function rather than modifying it.   */
/* This is an example of glue functions to attach various exsisting      */
/* storage control modules to the FatFs module with a defined API.       */
/*-----------------------------------------------------------------------*/

#include "diskio.h" /* FatFs lower layer API */
#ifdef DRV_MMC
#include "mmc.h" /* Header file of existing SD control module */
#endif

DSTATUS disk_status(
    BYTE pdrv /* Physical drive nmuber to identify the drive */
)
{
    switch (pdrv) {
#ifdef DRV_CFC
    case DRV_CFC:
        return cf_disk_status();
#endif
#ifdef DRV_MMC
    case DRV_MMC:
        return mmc_disk_status();
#endif
    }
    return STA_NOINIT;
}

DSTATUS disk_initialize(
    BYTE pdrv /* Physical drive nmuber to identify the drive */
)
{
    switch (pdrv) {
#ifdef DRV_CFC
    case DRV_CFC:
        return cf_disk_initialize();
#endif
#ifdef DRV_MMC
    case DRV_MMC:
        return mmc_disk_initialize();
#endif
    }
    return STA_NOINIT;
}

DRESULT disk_read(
    BYTE pdrv, /* Physical drive nmuber to identify the drive */
    BYTE* buff, /* Data buffer to store read data */
    DWORD sector, /* Sector address in LBA */
    UINT count /* Number of sectors to read */
)
{
    switch (pdrv) {
#ifdef DRV_CFC
    case DRV_CFC:
        return cf_disk_read(buff, sector, count);
#endif
#ifdef DRV_MMC
    case DRV_MMC:
        return mmc_disk_read(buff, sector, count);
#endif
    }
    return RES_PARERR;
}

#if _USE_WRITE
DRESULT disk_write(
    BYTE pdrv, /* Physical drive nmuber to identify the drive */
    const BYTE* buff, /* Data to be written */
    DWORD sector, /* Sector address in LBA */
    UINT count /* Number of sectors to write */
)
{
    switch (pdrv) {
#ifdef DRV_CFC
    case DRV_CFC:
        return cf_disk_write(buff, sector, count);
#endif
#ifdef DRV_MMC
    case DRV_MMC:
        return mmc_disk_write(buff, sector, count);
#endif
    }
    return RES_PARERR;
}
#endif

DRESULT disk_sync(
    BYTE pdrv /* Physical drive number (0..) */
)
{
    switch (pdrv) {
#ifdef DRV_CFC
    case DRV_CFC:
        return cf_disk_ioctl(CTRL_SYNC, 0);
#endif
#ifdef DRV_MMC
    case DRV_MMC:
        return mmc_disk_sync();
#endif
    }
    return RES_PARERR;
}

#if _USE_IOCTL
DRESULT disk_ioctl(
    BYTE pdrv, /* Physical drive nmuber (0..) */
    BYTE cmd, /* Control code */
    void* buff /* Buffer to send/receive control data */
)
{
    switch (pdrv) {
#ifdef DRV_CFC
    case DRV_CFC:
        return cf_disk_ioctl(cmd, buff);
#endif
#ifdef DRV_MMC
    case DRV_MMC:
        return mmc_disk_ioctl(cmd, buff);
#endif
    }
    return RES_PARERR;
}
#endif

void disk_timerproc(void)
{
#ifdef DRV_CFC
    cf_disk_timerproc();
#endif
#ifdef DRV_MMC
    mmc_disk_timerproc();
#endif
}
