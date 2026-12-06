// Intentionally included multiple times without a guard to generate the device
// enum, names, descriptions, and dispatch tables from a single source of truth.
// Internal devices must precede external devices (EXT_UNKNOWN).

IO_INT(DEV_UNASSIGNED,   "none",    "Unassigned",                    NULL,              NULL)

IO_INT(EMU_ACIA0_STATUS, "uart0s",  "UART 0 status",                 sio0_status,       sio0_control)
IO_INT(EMU_ACIA0_DATA,   "uart0d",  "UART 0 data",                   sio0_read,         sio0_write)
IO_INT(EMU_ACIA1_STATUS, "uart1s",  "UART 1 status",                 sio1_status,       sio1_control)
IO_INT(EMU_ACIA1_DATA,   "uart1d",  "UART 1 data",                   sio1_read,         sio1_write)

IO_INT(EMU_88DSK_STATUS,  "dskstat", "88-DSK status",                drive_status,      drive_select)
IO_INT(EMU_88DSK_CONTROL, "dskctrl", "88-DSK control",               drive_sector,      drive_control)
IO_INT(EMU_88DSK_DATA,    "dskdata", "88-DSK data",                  drive_read,        drive_write)

#ifdef MSX_KEY_BASE
IO_INT(EMU_MSXKEY_COL,   "msxcol",  "MSX keyboard column",           msx_scanrow,       NULL)
IO_INT(EMU_MSXKEY_ROW,   "msxrow",  "MSX keyboard row",              NULL,              msx_setrow)
#endif

IO_INT(Z80CTRL_DEV,       "z8cdev", "z80ctrl device select",           z8c_getdev,      z8c_setdev)
IO_INT(Z80CTRL_REG,       "z8creg", "z80ctrl register/command select", z8c_getreg,      z8c_setreg)
IO_INT(Z80CTRL_LO,        "z8cdlo", "z80ctrl data (lo)",               z8c_getlo,       z8c_setlo)
IO_INT(Z80CTRL_HI,        "z8cdhi", "z80ctrl data (hi)",               z8c_gethi,       z8c_sethi)
IO_INT(Z80CTRL_FATFS_DMA, "fatfs",  "FatFS DMA control",               file_dma_reset,  file_dma_command)
IO_INT(Z80CTRL_BDOS_EMU,  "bdos",   "BDOS DMA control",                bdos_dma_reset,  bdos_dma_command)
IO_INT(Z80CTRL_DMA,          "z80ctrl","RomWBW z80ctrl DMA",              hdisk_dma_reset,  hdisk_dma_command)
IO_INT(Z80CTRL_CPNET_STATUS, "cpnets", "CP/NET virtual ACIA1 status",     cpnet_ser_status, cpnet_ser_control)
IO_INT(Z80CTRL_CPNET_DATA,   "cpnetd", "CP/NET virtual ACIA1 data",       cpnet_ser_read,   cpnet_ser_write)
IO_INT(Z80CTRL_SCTIM,        "sctim",  "SC737 50Hz system timer",         sctim_read,       sctim_write)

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
