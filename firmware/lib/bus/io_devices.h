// Intentionally included multiple times without a guard to generate the device
// enum, names, descriptions, and dispatch tables from a single source of truth.
// Internal devices must precede external devices (EXT_UNKNOWN).

IO_INT(DEV_UNASSIGNED,   "none",    "Unassigned",                    NULL,              NULL)

IO_INT(EMU_88DSK_STATUS,  "dskstat", "88-DSK status",                floppy_status,     floppy_select)
IO_INT(EMU_88DSK_CONTROL, "dskctrl", "88-DSK control",               floppy_sector,     floppy_control)
IO_INT(EMU_88DSK_DATA,    "dskdata", "88-DSK data",                  floppy_read,       floppy_write)

#ifdef MSX_KEY_BASE
IO_INT(EMU_MSXKEY_COL,   "msxcol",  "MSX keyboard column",           msxkey_scanrow,    NULL)
IO_INT(EMU_MSXKEY_ROW,   "msxrow",  "MSX keyboard row",              NULL,              msxkey_setrow)
#endif

IO_INT(Z80CTRL_CTL0,      "z8cctl0", "z80ctrl ch0 ctrl",              channel_ctl0_read, channel_ctl0_write)
IO_INT(Z80CTRL_DAT0,      "z8cdat0", "z80ctrl ch0 data",              channel_dat0_read, channel_dat0_write)
IO_INT(Z80CTRL_CTL1,      "z8cctl1", "z80ctrl ch1 ctrl",              channel_ctl1_read, channel_ctl1_write)
IO_INT(Z80CTRL_DAT1,      "z8cdat1", "z80ctrl ch1 data",              channel_dat1_read, channel_dat1_write)
IO_INT(Z80CTRL_CTL2,      "z8cctl2", "z80ctrl ch2 ctrl",              channel_ctl2_read, channel_ctl2_write)
IO_INT(Z80CTRL_DAT2,      "z8cdat2", "z80ctrl ch2 data",              channel_dat2_read, channel_dat2_write)
IO_INT(Z80CTRL_CTL3,      "z8cctl3", "z80ctrl ch3 ctrl",              channel_ctl3_read, channel_ctl3_write)
IO_INT(Z80CTRL_DAT3,      "z8cdat3", "z80ctrl ch3 data",              channel_dat3_read, channel_dat3_write)
IO_INT(Z80CTRL_DMA,       "z80ctrl", "z80ctrl DMA",                   dma_reset,         dma_command)

IO_EXT(EXT_UNKNOWN,       "extern",  "External device",                NULL,            NULL)

#ifdef BANK_BASE
IO_EXT(EXT_WBW_RAM,       "wbwbank", "512K ROM/RAM bank",              NULL,            NULL)
#endif

#ifdef TMS_BASE
IO_EXT(EXT_TMS_RAM,       "tmsram",  "TMS9918A RAM",                   NULL,            NULL)
IO_EXT(EXT_TMS_REG,       "tmsreg",  "TMS9918A register",              tms_save_status, tms_save_reg)
#endif

#ifdef SN76489_PORT
IO_EXT(EXT_SN76489,       "sn76489", "SN76489",                        NULL,            NULL)
#endif
