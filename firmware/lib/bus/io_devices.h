/**
 * @file
 * @ingroup bus
 * @brief I/O device rows shared by the device enum and port dispatch tables.
 *
 * Include with IO_INT and IO_EXT defined for the table being generated.
 * Each row supplies the ID, monitor name, block width and two
 * callbacks. An internal read callback returns the byte to drive. An
 * external read observer receives the byte already on the bus. Both
 * write callbacks receive the guest's output byte. A NULL callback
 * leaves that operation unhandled. A zero width continues the preceding
 * block. Only its first register has a monitor name.
 * External IDs start at EXT_UNKNOWN.
 */

/** Port without an assigned device. */
IO_INT(DEV_UNASSIGNED,     "none",     1, NULL,              NULL)

#if FEAT_SIMH_FLOPPY
/** Altair floppy status on read and drive select on write. */
IO_INT(EMU_88DSK_STATUS,   "floppy",   3, floppy_status,     floppy_select)
/** Altair floppy sector position on read and head control on write. */
IO_INT(EMU_88DSK_CONTROL,  "",         0, floppy_sector,     floppy_control)
/** Altair floppy sector byte stream. */
IO_INT(EMU_88DSK_DATA,     "",         0, floppy_read,       floppy_write)
#endif

#ifdef MSX_KEY_BASE
/** MSX keyboard columns read from the selected row. */
IO_INT(EMU_MSXKEY_COL,     "msxkey",   2, msxkey_scanrow,    NULL)
/** MSX keyboard row selector. */
IO_INT(EMU_MSXKEY_ROW,     "",         0, NULL,              msxkey_setrow)
#endif

/** ACIA 0 status and control. */
IO_INT(ACIA0_CTL,          "acia0",    2, acia_ctl0_read,    acia_ctl0_write)
/** ACIA 0 data. */
IO_INT(ACIA0_DAT,          "",         0, acia_dat0_read,    acia_dat0_write)
/** ACIA 1 status and control. */
IO_INT(ACIA1_CTL,          "acia1",    2, acia_ctl1_read,    acia_ctl1_write)
/** ACIA 1 data. */
IO_INT(ACIA1_DAT,          "",         0, acia_dat1_read,    acia_dat1_write)
/** ACIA 2 status and control. */
IO_INT(ACIA2_CTL,          "acia2",    2, acia_ctl2_read,    acia_ctl2_write)
/** ACIA 2 data. */
IO_INT(ACIA2_DAT,          "",         0, acia_dat2_read,    acia_dat2_write)
/** ACIA 3 status and control. */
IO_INT(ACIA3_CTL,          "acia3",    2, acia_ctl3_read,    acia_ctl3_write)
/** ACIA 3 data. */
IO_INT(ACIA3_DAT,          "",         0, acia_dat3_read,    acia_dat3_write)
/** Select an RTC, timer or expander function. */
IO_INT(CTRL_SEL,           "z80ctrl",  3, ctrl_sel_read,     ctrl_sel_write)
/** Data for the selected function. */
IO_INT(CTRL_DAT,           "",         0, ctrl_dat_read,     ctrl_dat_write)
/** DMA ABI signature on read and command submission on write. */
IO_INT(CTRL_DMA,           "",         0, dma_probe,         dma_command)

/** First external ID and default for an unidentified external device. */
IO_EXT(EXT_UNKNOWN,        "extern",   1, NULL,              NULL)

#ifdef BANK_BASE
/** RomWBW 512 KiB ROM/RAM board bank selector. */
IO_EXT(EXT_WBW_RAM,        "wbwbank",  1, NULL,              NULL)
#endif

#if FEAT_TMS9918 && defined(TMS_BASE)
/** TMS9918A video RAM data port. */
IO_EXT(EXT_TMS_RAM,        "tms9918",  2, NULL,              NULL)
/** TMS9918A register port with AVR tracking of status and writes. */
IO_EXT(EXT_TMS_REG,        "",         0, tms_save_status,   tms_save_reg)
#endif

#ifdef SN76489_PORT
/** SN76489 sound chip port. */
IO_EXT(EXT_SN76489,        "sn76489",  1, NULL,              NULL)
#endif
