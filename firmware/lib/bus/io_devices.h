/**
 * @file
 * @ingroup bus
 * @brief I/O device rows shared by the device enum and port dispatch tables.
 *
 * Include with IO_INT and IO_EXT defined for the table being generated.
 * Each row supplies the ID, monitor name, display description and two
 * callbacks. An internal read callback returns the byte to drive. An
 * external read observer receives the byte already on the bus. Both
 * write callbacks receive the guest's output byte. A NULL callback
 * leaves that operation unhandled. External IDs start at EXT_UNKNOWN.
 */

/** Port without an assigned device. */
IO_INT(DEV_UNASSIGNED,   "none",    "Unassigned",                    NULL,              NULL)

#if FEAT_SIMH_FLOPPY
/** Altair floppy status on read and drive select on write. */
IO_INT(EMU_88DSK_STATUS,  "dskstat", "88-DSK status",                floppy_status,     floppy_select)
/** Altair floppy sector position on read and head control on write. */
IO_INT(EMU_88DSK_CONTROL, "dskctrl", "88-DSK control",               floppy_sector,     floppy_control)
/** Altair floppy sector byte stream. */
IO_INT(EMU_88DSK_DATA,    "dskdata", "88-DSK data",                  floppy_read,       floppy_write)
#endif

#ifdef MSX_KEY_BASE
/** MSX keyboard columns read from the selected row. */
IO_INT(EMU_MSXKEY_COL,   "msxcol",  "MSX keyboard column",           msxkey_scanrow,    NULL)
/** MSX keyboard row selector. */
IO_INT(EMU_MSXKEY_ROW,   "msxrow",  "MSX keyboard row",              NULL,              msxkey_setrow)
#endif

/** Channel 0 backend status and control. */
IO_INT(Z80CTRL_CTL0,      "z8cctl0", "z80ctrl ch0 ctrl",              channel_ctl0_read, channel_ctl0_write)
/** Channel 0 backend data. */
IO_INT(Z80CTRL_DAT0,      "z8cdat0", "z80ctrl ch0 data",              channel_dat0_read, channel_dat0_write)
/** Channel 1 backend status and control. */
IO_INT(Z80CTRL_CTL1,      "z8cctl1", "z80ctrl ch1 ctrl",              channel_ctl1_read, channel_ctl1_write)
/** Channel 1 backend data. */
IO_INT(Z80CTRL_DAT1,      "z8cdat1", "z80ctrl ch1 data",              channel_dat1_read, channel_dat1_write)
/** Channel 2 backend status and control. */
IO_INT(Z80CTRL_CTL2,      "z8cctl2", "z80ctrl ch2 ctrl",              channel_ctl2_read, channel_ctl2_write)
/** Channel 2 backend data. */
IO_INT(Z80CTRL_DAT2,      "z8cdat2", "z80ctrl ch2 data",              channel_dat2_read, channel_dat2_write)
/** Channel 3 backend status and control. */
IO_INT(Z80CTRL_CTL3,      "z8cctl3", "z80ctrl ch3 ctrl",              channel_ctl3_read, channel_ctl3_write)
/** Channel 3 backend data. */
IO_INT(Z80CTRL_DAT3,      "z8cdat3", "z80ctrl ch3 data",              channel_dat3_read, channel_dat3_write)
/** DMA ABI signature on read and command submission on write. */
IO_INT(Z80CTRL_DMA,       "z80ctrl", "z80ctrl DMA",                   dma_probe,         dma_command)

/** First external ID and default for an unidentified external device. */
IO_EXT(EXT_UNKNOWN,       "extern",  "External device",                NULL,            NULL)

#ifdef BANK_BASE
/** RomWBW 512 KiB ROM/RAM board bank selector. */
IO_EXT(EXT_WBW_RAM,       "wbwbank", "512K ROM/RAM bank",              NULL,            NULL)
#endif

#if FEAT_TMS9918 && defined(TMS_BASE)
/** TMS9918A video RAM data port. */
IO_EXT(EXT_TMS_RAM,       "tmsram",  "TMS9918A RAM",                   NULL,            NULL)
/** TMS9918A register port with AVR tracking of status and writes. */
IO_EXT(EXT_TMS_REG,       "tmsreg",  "TMS9918A register",              tms_save_status, tms_save_reg)
#endif

#ifdef SN76489_PORT
/** SN76489 sound chip port. */
IO_EXT(EXT_SN76489,       "sn76489", "SN76489",                        NULL,            NULL)
#endif
