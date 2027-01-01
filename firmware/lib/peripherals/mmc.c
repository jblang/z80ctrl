/*-----------------------------------------------------------------------*/
/**
 * @file
 * @ingroup peripherals
 * @brief MMC and SD card initialization and sector transfers over AVR SPI.
 */
/*
/  Copyright (C) 2016, ChaN, all right reserved.
/
/ * This software is a free software and there is NO WARRANTY.
/ * No restriction on use. You can use, modify and redistribute it for
/   any purpose as you like UNDER YOUR RESPONSIBILITY.
/ * Redistributions of source code must retain the above copyright notice.
/
/-------------------------------------------------------------------------*/

#include <avr/interrupt.h>
#include <avr/io.h>
#include "diskio.h"

#include "../emulation/emulation_config.h"
#include "mmc.h"
#if FEAT_RTC
#include "rtc.h"
#endif
#include "avr_timer.h"
#include "avr_spi.h"
#include "chipsel.h"

#if (BOARD_REV == 3 || BOARD_REV == 4)
#include "iox.h"
#include "mcp23s17.h"
/** @brief Expander direction register for the Rev 3/4 SD socket signals. */
#define SD_IODIR IODIRB
/** @brief Expander pull-up register for the Rev 3/4 card-detect line. */
#define SD_GPPU GPPUB
/** @brief Expander port carrying SD socket control on Rev 3/4. */
#define SD_GPIO GPIOB
/** @brief Rev 3/4 socket power-control bit. */
#define SDEN (1 << 0)
/** @brief Rev 3/4 card-detect input bit. */
#define SDCD (1 << 6)
#endif

/* Peripheral controls (Platform dependent) */
/** @brief Select the card on the shared SPI bus. */
#define CS_LOW() cs_activate(CS_MMC)
/** @brief Release the card select. */
#define CS_HIGH() cs_activate(CS_IDLE)
/** @brief Card-present value currently fixed true. */
#define MMC_CD 1
/** @brief Write-protect value currently fixed false. */
#define MMC_WP 0
/** @brief Use the slow SPI divider during card initialization. */
#define FCLK_SLOW() spi_speed(SPI_SLOW)
/** @brief Use the fast SPI divider for initialized media. */
#define FCLK_FAST() spi_speed(SPI_FAST)

/*--------------------------------------------------------------------------

   Module Private Functions

---------------------------------------------------------------------------*/

/* Definitions for MMC/SDC command */
/** @brief Enter SPI idle state. */
#define CMD0 (0)
/** @brief Poll initialization for an MMC card. */
#define CMD1 (1)
/** @brief Poll SD initialization with optional high-capacity support. */
#define ACMD41 (0x80 + 41)
/** @brief Check the SD voltage range and interface pattern. */
#define CMD8 (8)
/** @brief Read the card-specific data register. */
#define CMD9 (9)
/** @brief Read the card identification register. */
#define CMD10 (10)
/** @brief Stop a multiple-block read. */
#define CMD12 (12)
/** @brief Query the card status register (R2 response). */
#define CMD13 (13)
/** @brief Read SD status. */
#define ACMD13 (0x80 + 13)
/** @brief Set the sector length for byte-addressed media. */
#define CMD16 (16)
/** @brief Read a single sector. */
#define CMD17 (17)
/** @brief Start reading multiple sectors. */
#define CMD18 (18)
/** @brief MMC block count command index. */
#define CMD23 (23)
/** @brief Set the SD pre-erase count before a multiple-sector write. */
#define ACMD23 (0x80 + 23)
/** @brief Write one sector. */
#define CMD24 (24)
/** @brief Start writing multiple sectors. */
#define CMD25 (25)
/** @brief Set the first SD sector in an erase range. */
#define CMD32 (32)
/** @brief Set the last SD sector in an erase range. */
#define CMD33 (33)
/** @brief Execute an erase for the selected range. */
#define CMD38 (38)
/** @brief Read iSDIO extension data. */
#define CMD48 (48)
/** @brief Write iSDIO extension data. */
#define CMD49 (49)
/** @brief Prefix the following command as SD application-specific. */
#define CMD55 (55)
/** @brief Read the operation conditions register. */
#define CMD58 (58)

/** @brief Cached media status flags shared with the timer ISR. */
static volatile DSTATUS Stat = STA_NOINIT; /* Disk status */

static volatile BYTE Timer1, /**< Counts down response or initialization ticks. */
    Timer2;                /**< Counts down ticks while polling for card readiness. */

/** @brief Detected card family and addressing capability as CT_* flags. */
static BYTE CardType; /* Card type flags (b0:MMC, b1:SDv1, b2:SDv2, b3:Block addressing) */

/** @brief Free-running performance counter incremented at 100 Hz. */
volatile UINT Timer; /* Performance timer (100Hz increment) */

void mmc_disk_timerproc(void);
/** @brief Start the 100 Hz callback that drives the SD driver's timeouts.
 */
void start_timer(void)
{
    timer_callback_start(100, mmc_disk_timerproc);
}

/** @brief Supply a packed date and time to FatFs.
 * @return FAT date/time packed from the RTC, or the fixed 2018-01-06 19:38 value in a
 * build without a usable RTC value.
 */
DWORD get_fattime(void)
{
#if FEAT_RTC
    rtc_time_t clock;
    rtc_get(&clock);
    if (rtc_valid_time(&clock)) {
        uint16_t date = ((uint16_t)(rtc_to_decimal(clock.year) + 20) << 9)
            | (rtc_to_decimal(clock.month) << 5) | rtc_to_decimal(clock.day);
        uint16_t time = ((uint16_t)rtc_to_decimal(clock.hour) << 11)
            | (rtc_to_decimal(clock.minute) << 5) | (rtc_to_decimal(clock.second) >> 1);
        return ((DWORD)date << 16) | time;
    }
#endif
    // 1/6/2018 7:38PM (first commit of z80ctrl)
    return (38L << 25) | (1L << 21) | (6L << 16) | (19L << 11) | (38L << 5);
}

/*-----------------------------------------------------------------------*/
/* Initialize SD control lines on IO expander                            */
/*-----------------------------------------------------------------------*/
/** @brief Initialize SPI wiring for the socket, including expander pins on Rev 3/4.
 */
static void init_cden()
{
#if (BOARD_REV == 3 || BOARD_REV == 4)
    iox_init();
    // Enable pull up on card detect line
    iox0_set(SD_GPPU, SDCD);

    // Set SD enable high and make it an output
    iox0_set(SD_GPIO, SDEN);
    iox0_clear(SD_IODIR, SDEN);
#else
    cs_init();
    spi_init();
#endif
}

/*-----------------------------------------------------------------------*/
/* Power Control  (Platform dependent)                                   */
/*-----------------------------------------------------------------------*/
/* When the target system does not support socket power control, there   */
/* is nothing to do in these functions and chk_power always returns 1.   */

/** @brief Set the socket power-enable bit on Rev 3/4.
 */
static void power_on(void)
{
#if (BOARD_REV == 3 || BOARD_REV == 4)
    iox0_set(SD_GPIO, SDEN);
#endif
}

/** @brief Clear the socket power-enable bit on Rev 3/4.
 */
static void power_off(void)
{
#if (BOARD_REV == 3 || BOARD_REV == 4)
    iox0_clear(SD_GPIO, SDEN);
#endif
}

/*-----------------------------------------------------------------------*/
/* Wait for card ready                                                   */
/*-----------------------------------------------------------------------*/

/** @brief Poll the selected card until it stops reporting busy.
 * @param wt Timeout in milliseconds, stored as a 10 ms count in the one-byte Timer2.
 * @return One when FFh is received, or zero on timeout.
 */
static int wait_ready(/* 1:Ready, 0:Timeout */
    UINT wt /* Timeout [ms] */
)
{
    /* Received byte tested for the end of the card's busy state. */
    BYTE d;

    Timer2 = wt / 10;
    do
        d = spi_exchange(0xFF);

    /* This loop takes a time. Insert rot_rdq() here for multitask envilonment. */

    while (d != 0xFF && Timer2);

    return (d == 0xFF) ? 1 : 0;
}

/*-----------------------------------------------------------------------*/
/* Deselect the card and release SPI bus                                 */
/*-----------------------------------------------------------------------*/

/** @brief Release card select and send one idle byte to release the card's data output.
 */
static void deselect(void)
{
    CS_HIGH(); /* Set CS# high */
    spi_exchange(0xFF); /* Dummy clock (force DO hi-z for multiple slave SPI) */
}

/*-----------------------------------------------------------------------*/
/* Select the card and wait for ready                                    */
/*-----------------------------------------------------------------------*/

/** @brief Assert chip select and wait for the card to be ready.
 * @return One with the card still selected, or zero after a timeout and deselect.
 */
static int select(void) /* 1:Successful, 0:Timeout */
{
    CS_LOW(); /* Set CS# low */
    spi_exchange(0xFF); /* Dummy clock (force DO enabled) */

    if (wait_ready(500))
        return 1; /* Leading busy check: Wait for card ready */

    deselect(); /* Timeout */
    return 0;
}

/*-----------------------------------------------------------------------*/
/* Receive a data packet from MMC                                        */
/*-----------------------------------------------------------------------*/

/** @brief Wait for a data token, read the requested bytes, and discard two following bytes.
 * @param [out] buff Destination for btr bytes.
 * @param btr Number of data bytes to clock in.
 * @return One on a valid start token, otherwise zero.
 */
static int rcvr_datablock(
    BYTE* buff, /* Data buffer to store received data */
    UINT btr /* Byte count */
)
{
    /* Received start token after the card's idle fill bytes. */
    BYTE token;

    Timer1 = 20;
    do { /* Wait for data packet in timeout of 200ms */
        token = spi_exchange(0xFF);
    } while ((token == 0xFF) && Timer1);
    if (token != 0xFE) {
        if (token == 0xFF)
            Stat |= STA_NOINIT;
        return 0; /* If not valid data token, retutn with error */
    }

    spi_receive_buf(buff, btr); /* Receive the data block into buffer */
    spi_exchange(0xFF); /* Discard CRC */
    spi_exchange(0xFF);

    return 1; /* Return with success */
}

/*-----------------------------------------------------------------------*/
/* Send a data packet to MMC                                             */
/*-----------------------------------------------------------------------*/

#if _USE_WRITE
/** @brief Wait until ready and send a block or a stop token.
 * @param buff 512-byte source, ignored for a stop token.
 * @param token Data start token or FDh to finish a multi-block write.
 * @return One on a stop token or accepted block; zero on timeout or card rejection.
 */
static int xmit_datablock(
    const BYTE* buff, /* 512 byte data block to be transmitted */
    BYTE token /* Data/Stop token */
)
{
    /* Data response token whose low bits indicate whether the card accepted the block. */
    BYTE resp;

    if (!wait_ready(500)) {
        Stat |= STA_NOINIT;
        return 0; /* Leading busy check: Wait for card ready to accept data block */
    }

    spi_exchange(token); /* Xmit data token */
    if (token == 0xFD)
        return 1; /* Do not send data if token is StopTran */

    spi_send_buf(buff, 512); /* Data */
    spi_exchange(0xFF);
    spi_exchange(0xFF); /* Dummy CRC */

    resp = spi_exchange(0xFF); /* Receive data resp */
    if (resp == 0xFF)
        Stat |= STA_NOINIT;

    return (resp & 0x1F) == 0x05 ? 1 : 0; /* Data was accepted or not */

    /* Busy check is done at next transmission */
}
#endif

/*-----------------------------------------------------------------------*/
/* Send a command packet to MMC                                          */
/*-----------------------------------------------------------------------*/

/** @brief Select and send an SD/MMC command, prefixing an ACMD with CMD55.
 * CMD12 stops an already selected read. The caller finishes the transaction and deselects
 * the card.
 * @param cmd Command index. The high bit indicates an ACMD.
 * @param arg 32-bit command argument, sent big-endian.
 * @return R1 response byte. Bit 7 still set indicates no valid R1.
 */
static BYTE send_cmd(/* Returns R1 resp (bit7==1:Send failed) */
    BYTE cmd, /* Command index */
    DWORD arg /* Argument */
)
{
    /* n holds the command CRC byte, then the R1 poll count. res holds the card response. */
    BYTE n, res;

    if (cmd & 0x80) { /* ACMD<n> is the command sequense of CMD55-CMD<n> */
        cmd &= 0x7F;
        res = send_cmd(CMD55, 0);
        if (res > 1)
            return res;
    }

    /* Select the card and wait for ready except to stop multiple block read */
    if (cmd != CMD12) {
        deselect();
        if (!select()) {
            Stat |= STA_NOINIT;
            return 0xFF;
        }
    }

    /* Send command packet */
    spi_exchange(0x40 | cmd); /* Start + Command index */
    spi_exchange((BYTE)(arg >> 24)); /* Argument[31..24] */
    spi_exchange((BYTE)(arg >> 16)); /* Argument[23..16] */
    spi_exchange((BYTE)(arg >> 8)); /* Argument[15..8] */
    spi_exchange((BYTE)arg); /* Argument[7..0] */
    n = 0x01; /* Dummy CRC + Stop */
    if (cmd == CMD0)
        n = 0x95; /* Valid CRC for CMD0(0) + Stop */
    if (cmd == CMD8)
        n = 0x87; /* Valid CRC for CMD8(0x1AA) Stop */
    spi_exchange(n);

    /* Receive command response */
    if (cmd == CMD12)
        spi_exchange(0xFF); /* Skip a stuff byte when stop reading */
    n = 10; /* Wait for a valid response in timeout of 10 attempts */
    do
        res = spi_exchange(0xFF);
    while ((res & 0x80) && --n);
    if (res == 0xFF)
        Stat |= STA_NOINIT;

    return res; /* Return with the response value */
}

/*--------------------------------------------------------------------------

   Public Functions

---------------------------------------------------------------------------*/

/*-----------------------------------------------------------------------*/
/* Initialize Disk Drive                                                 */
/*-----------------------------------------------------------------------*/

DSTATUS mmc_disk_initialize(void)
{
    /* n counts clocks or reply bytes, cmd chooses the legacy init command, ty holds type flags and ocr holds four response bytes. */
    BYTE n, cmd, ty, ocr[4];

    init_cden();
    start_timer();
    Stat |= STA_NOINIT;
    CardType = 0;

#if (BOARD_REV == 3 || BOARD_REV == 4)
    power_off(); /* Turn off the socket power to reset the card */
    for (Timer1 = 10; Timer1;)
        ; /* Wait for 100ms */
#endif
    if (Stat & STA_NODISK)
        return Stat; /* No card in the socket? */

    power_on(); /* Turn on the socket power */
    FCLK_SLOW();

    ty = 0;
    BYTE r1 = 0xFF;
    for (BYTE attempt = 0; attempt < 5; attempt++) {
        deselect();
        for (n = 10; n; n--)
            spi_exchange(0xFF); /* 80 dummy clocks */
        r1 = send_cmd(CMD0, 0);
        if (r1 == 1)
            break;
    }
    if (r1 == 1) { /* Put the card SPI mode */
        Timer1 = 100; /* Initialization timeout of 1000 msec */
        if (send_cmd(CMD8, 0x1AA) == 1) { /* Is the card SDv2? */
            for (n = 0; n < 4; n++)
                ocr[n] = spi_exchange(0xFF); /* Get trailing return value of R7 resp */
            if (ocr[2] == 0x01 && ocr[3] == 0xAA) { /* The card can work at vdd range of 2.7-3.6V */
                while (Timer1 && send_cmd(ACMD41, 1UL << 30))
                    ; /* Wait for leaving idle state (ACMD41 with HCS bit) */
                if (Timer1 && send_cmd(CMD58, 0) == 0) { /* Check CCS bit in the OCR */
                    for (n = 0; n < 4; n++)
                        ocr[n] = spi_exchange(0xFF);
                    ty = (ocr[0] & 0x40) ? CT_SD2 | CT_BLOCK : CT_SD2; /* Check if the card is SDv2 */
                }
            }
        } else { /* SDv1 or MMCv3 */
            if (send_cmd(ACMD41, 0) <= 1) {
                ty = CT_SD1;
                cmd = ACMD41; /* SDv1 */
            } else {
                ty = CT_MMC;
                cmd = CMD1; /* MMCv3 */
            }
            while (Timer1 && send_cmd(cmd, 0))
                ; /* Wait for leaving idle state */
            if (!Timer1 || send_cmd(CMD16, 512) != 0) /* Set R/W block length to 512 */
                ty = 0;
        }
    }
    CardType = ty;
    deselect();

    if (ty)
        Stat &= ~STA_NOINIT;
    else
        power_off();
    FCLK_FAST(); /* Other devices share this bus even if the card failed. */

    return Stat;
}

/*-----------------------------------------------------------------------*/
/* Get Disk Status                                                       */
/*-----------------------------------------------------------------------*/

DSTATUS mmc_disk_status(void)
{
    return Stat;
}

/*-----------------------------------------------------------------------*/
/* Read Sector(s)                                                        */
/*-----------------------------------------------------------------------*/

DRESULT mmc_disk_read(
    BYTE* buff, /* Pointer to the data buffer to store read data */
    DWORD sector, /* Start sector number (LBA) */
    UINT count /* Sector count (1..128) */
)
{
    /* Single- or multiple-block read command selected by count. */
    BYTE cmd;

    if (!count)
        return RES_PARERR;
    if (Stat & STA_NOINIT)
        return RES_NOTRDY;

    if (!(CardType & CT_BLOCK))
        sector *= 512; /* Convert to byte address if needed */

    cmd = count > 1 ? CMD18 : CMD17; /*  READ_MULTIPLE_BLOCK : READ_SINGLE_BLOCK */
    if (send_cmd(cmd, sector) == 0) {
        do {
            if (!rcvr_datablock(buff, 512))
                break;
            buff += 512;
        } while (--count);
        if (cmd == CMD18)
            send_cmd(CMD12, 0); /* STOP_TRANSMISSION */
    }
    deselect();

    return count ? RES_ERROR : RES_OK;
}

/*-----------------------------------------------------------------------*/
/* Write Sector(s)                                                       */
/*-----------------------------------------------------------------------*/

#if _USE_WRITE
DRESULT mmc_disk_write(
    const BYTE* buff, /* Pointer to the data to be written */
    DWORD sector, /* Start sector number (LBA) */
    UINT count /* Sector count (1..128) */
)
{
    if (!count)
        return RES_PARERR;
    if (Stat & STA_NOINIT)
        return RES_NOTRDY;
    if (Stat & STA_PROTECT)
        return RES_WRPRT;

    if (!(CardType & CT_BLOCK))
        sector *= 512; /* Convert to byte address if needed */

    if (count == 1) { /* Single block write */
        if ((send_cmd(CMD24, sector) == 0) /* WRITE_BLOCK */
            && xmit_datablock(buff, 0xFE)) {
            count = 0;
        }
    } else { /* Multiple block write */
        if (CardType & CT_SDC)
            send_cmd(ACMD23, count);
        if (send_cmd(CMD25, sector) == 0) { /* WRITE_MULTIPLE_BLOCK */
            do {
                if (!xmit_datablock(buff, 0xFC))
                    break;
                buff += 512;
            } while (--count);
            if (!xmit_datablock(0, 0xFD))
                count = 1; /* STOP_TRAN token */
        }
    }
    deselect();

    return count ? RES_ERROR : RES_OK;
}
#endif

/*-----------------------------------------------------------------------*/
/* Miscellaneous Functions                                               */
/*-----------------------------------------------------------------------*/

DRESULT mmc_disk_sync(void)
{
    if (Stat & STA_NOINIT)
        return RES_NOTRDY;
    DRESULT res = select() ? RES_OK : RES_ERROR;
    if (res != RES_OK)
        Stat |= STA_NOINIT;
    deselect();
    return res;
}

#if _USE_IOCTL
DRESULT mmc_disk_ioctl(
    BYTE cmd, /* Control code */
    void* buff /* Buffer to send/receive control data */
)
{
    /* Control request result returned to the disk adapter. */
    DRESULT res;
    /* n is a byte count or CSD size shift, csd stages register bytes, and ptr writes to the caller's result buffer. */
    BYTE n, csd[16], *ptr = buff;
    /* dp reads the trim range st through ed. csize is decoded from the capacity fields. */
    DWORD *dp, st, ed, csize;
#if _USE_ISDIO
    /* iSDIO control descriptor. rc holds the card token, bp walks the data bytes, and dc counts transfer bytes. */
    SDIO_CTRL* sdi;
    BYTE rc, *bp;
    UINT dc;
#endif

    if (cmd == CTRL_SYNC) /* Make sure that no pending write process. Do not remove this or written sector might not left updated. */
        return mmc_disk_sync();

    if (cmd == CTRL_PROBE) {
        if (Stat & STA_NOINIT)
            return RES_NOTRDY;
        BYTE r1 = send_cmd(CMD13, 0);
        if (!(r1 & 0x80))
            spi_exchange(0xFF); /* Discard second byte of R2 response. */
        deselect();
        if (r1 != 0) {
            Stat |= STA_NOINIT;
            return RES_NOTRDY;
        }
        return RES_OK;
    }

    if (Stat & STA_NOINIT)
        return RES_NOTRDY;

    res = RES_ERROR;
    switch (cmd) {
    case GET_SECTOR_COUNT: /* Get number of sectors on the disk (DWORD) */
        if ((send_cmd(CMD9, 0) == 0) && rcvr_datablock(csd, 16)) {
            if ((csd[0] >> 6) == 1) { /* SDC ver 2.00 */
                csize = csd[9] + ((WORD)csd[8] << 8) + ((DWORD)(csd[7] & 63) << 16) + 1;
                *(DWORD*)buff = csize << 10;
            } else { /* SDC ver 1.XX or MMC*/
                n = (csd[5] & 15) + ((csd[10] & 128) >> 7) + ((csd[9] & 3) << 1) + 2;
                csize = (csd[8] >> 6) + ((WORD)csd[7] << 2) + ((WORD)(csd[6] & 3) << 10) + 1;
                *(DWORD*)buff = csize << (n - 9);
            }
            res = RES_OK;
        }
        deselect();
        break;

    case GET_BLOCK_SIZE: /* Get erase block size in unit of sector (DWORD) */
        if (CardType & CT_SD2) { /* SDv2? */
            if (send_cmd(ACMD13, 0) == 0) { /* Read SD status */
                spi_exchange(0xFF);
                if (rcvr_datablock(csd, 16)) { /* Read partial block */
                    for (n = 64 - 16; n; n--)
                        spi_exchange(0xFF); /* Purge trailing data */
                    *(DWORD*)buff = 16UL << (csd[10] >> 4);
                    res = RES_OK;
                }
            }
        } else { /* SDv1 or MMCv3 */
            if ((send_cmd(CMD9, 0) == 0) && rcvr_datablock(csd, 16)) { /* Read CSD */
                if (CardType & CT_SD1) { /* SDv1 */
                    *(DWORD*)buff = (((csd[10] & 63) << 1) + ((WORD)(csd[11] & 128) >> 7) + 1) << ((csd[13] >> 6) - 1);
                } else { /* MMCv3 */
                    *(DWORD*)buff = ((WORD)((csd[10] & 124) >> 2) + 1) * (((csd[11] & 3) << 3) + ((csd[11] & 224) >> 5) + 1);
                }
                res = RES_OK;
            }
        }
        deselect();
        break;

    case CTRL_TRIM: /* Erase a block of sectors (used when _USE_TRIM in ffconf.h is 1) */
        if (!(CardType & CT_SDC))
            break; /* Check if the card is SDC */
        if (mmc_disk_ioctl(MMC_GET_CSD, csd))
            break; /* Get CSD */
        if (!(csd[0] >> 6) && !(csd[10] & 0x40))
            break; /* Check if sector erase can be applied to the card */
        dp = buff;
        st = dp[0];
        ed = dp[1]; /* Load sector block */
        if (!(CardType & CT_BLOCK)) {
            st *= 512;
            ed *= 512;
        }
        if (send_cmd(CMD32, st) == 0 && send_cmd(CMD33, ed) == 0 && send_cmd(CMD38, 0) == 0 && wait_ready(30000)) { /* Erase sector block */
            res = RES_OK; /* FatFs does not check result of this command */
        }
        break;

        /* Following commands are never used by FatFs module */

    case MMC_GET_TYPE: /* Get card type flags (1 byte) */
        *ptr = CardType;
        res = RES_OK;
        break;

    case MMC_GET_CSD: /* Receive CSD as a data block (16 bytes) */
        if (send_cmd(CMD9, 0) == 0 && rcvr_datablock(ptr, 16)) { /* READ_CSD */
            res = RES_OK;
        }
        deselect();
        break;

    case MMC_GET_CID: /* Receive CID as a data block (16 bytes) */
        if (send_cmd(CMD10, 0) == 0 && rcvr_datablock(ptr, 16)) { /* READ_CID */
            res = RES_OK;
        }
        deselect();
        break;

    case MMC_GET_OCR: /* Receive OCR as an R3 resp (4 bytes) */
        if (send_cmd(CMD58, 0) == 0) { /* READ_OCR */
            for (n = 4; n; n--)
                *ptr++ = spi_exchange(0xFF);
            res = RES_OK;
        }
        deselect();
        break;

    case MMC_GET_SDSTAT: /* Receive SD statsu as a data block (64 bytes) */
        if (send_cmd(ACMD13, 0) == 0) { /* SD_STATUS */
            spi_exchange(0xFF);
            if (rcvr_datablock(ptr, 64))
                res = RES_OK;
        }
        deselect();
        break;

    case CTRL_POWER_OFF: /* Power off */
        power_off();
        Stat |= STA_NOINIT;
        res = RES_OK;
        break;
#if _USE_ISDIO
    case ISDIO_READ:
        sdi = buff;
        if (send_cmd(CMD48, 0x80000000 | (DWORD)sdi->func << 28 | (DWORD)sdi->addr << 9 | ((sdi->ndata - 1) & 0x1FF)) == 0) {
            for (Timer1 = 100; (rc = spi_exchange(0xFF)) == 0xFF && Timer1;)
                ;
            if (rc == 0xFE) {
                for (bp = sdi->data, dc = sdi->ndata; dc; dc--)
                    *bp++ = spi_exchange(0xFF);
                for (dc = 514 - sdi->ndata; dc; dc--)
                    spi_exchange(0xFF);
                res = RES_OK;
            }
        }
        deselect();
        break;

    case ISDIO_WRITE:
        sdi = buff;
        if (send_cmd(CMD49, 0x80000000 | (DWORD)sdi->func << 28 | (DWORD)sdi->addr << 9 | ((sdi->ndata - 1) & 0x1FF)) == 0) {
            spi_exchange(0xFF);
            spi_exchange(0xFE);
            for (bp = sdi->data, dc = sdi->ndata; dc; dc--)
                spi_exchange(*bp++);
            for (dc = 514 - sdi->ndata; dc; dc--)
                spi_exchange(0xFF);
            if ((spi_exchange(0xFF) & 0x1F) == 0x05)
                res = RES_OK;
        }
        deselect();
        break;

    case ISDIO_MRITE:
        sdi = buff;
        if (send_cmd(CMD49, 0x84000000 | (DWORD)sdi->func << 28 | (DWORD)sdi->addr << 9 | sdi->ndata >> 8) == 0) {
            spi_exchange(0xFF);
            spi_exchange(0xFE);
            spi_exchange(sdi->ndata);
            for (dc = 513; dc; dc--)
                spi_exchange(0xFF);
            if ((spi_exchange(0xFF) & 0x1F) == 0x05)
                res = RES_OK;
        }
        deselect();
        break;
#endif
    default:
        res = RES_PARERR;
    }

    return res;
}
#endif

/*-----------------------------------------------------------------------*/
/* Device Timer Interrupt Procedure                                      */
/*-----------------------------------------------------------------------*/
/* This function must be called in period of 10ms                        */

void mmc_disk_timerproc(void)
{
    Timer++; /* Performance counter for this module */

    /* Countdown tick value, reused for both timer counters. */
    BYTE n = Timer1; /* 100Hz decrement timer */
    if (n)
        Timer1 = --n;
    n = Timer2;
    if (n)
        Timer2 = --n;

    /* Local copy of the status flags updated before the optional hook runs. */
    BYTE s = Stat;

    if (MMC_WP) { /* Write protected */
        s |= STA_PROTECT;
    } else { /* Write enabled */
        s &= ~STA_PROTECT;
    }
    if (MMC_CD) { /* Card inserted */
        s &= ~STA_NODISK;
    } else { /* Socket empty */
        s |= (STA_NODISK | STA_NOINIT);
    }
    Stat = s; /* Update MMC status */
}
