/**
 * @file
 * @ingroup guest
 * @brief Compile-time guest, monitor and firmware diagnostic options.
 */

#pragma once

#ifndef FEAT_SIMH_PSEUDO
/** @brief Include the SIMH FEh pseudo-device for AltairZ80 guests. */
#define FEAT_SIMH_PSEUDO 1
#endif

#ifndef FEAT_BLOCK_DISK
/** @brief Include native 512-byte block disks (20h–2Fh, 02h), numbered image discovery and romwbw. */
#define FEAT_BLOCK_DISK 1
#endif

#ifndef FEAT_SIMH_HDSK
/** @brief Include the SIMH FDh hard disk controller and AltairZ80 128-byte HDSK geometry. */
#define FEAT_SIMH_HDSK 1
#endif

/** @brief Whether any 512-byte hard disk service is enabled. */
#define FEAT_HARD_DISK (FEAT_BLOCK_DISK || FEAT_SIMH_HDSK)

#ifndef FEAT_SIMH_FLOPPY
/** @brief Include Altair 88-DISK and its bootstrap. */
#define FEAT_SIMH_FLOPPY 1
#endif

/** @brief Whether a guest image controller owns monitor mounts. */
#define FEAT_DISK_IMAGES (FEAT_SIMH_FLOPPY || FEAT_HARD_DISK)

#ifndef FEAT_FASTSEEK
/** @brief Build FatFs cluster maps for faster seeks in mounted disk images. */
#define FEAT_FASTSEEK FEAT_DISK_IMAGES
#endif

#ifndef FEAT_BDOS_FAT
/** @brief Enable standalone CP/M programs with FAT-backed BDOS. */
#define FEAT_BDOS_FAT 1
#endif

#ifndef FEAT_CPNET_FAT
/** @brief Enable the RomWBW CP/NET file service. */
#define FEAT_CPNET_FAT 1
#endif

/** @brief Include the shared FAT file service and monitor directory exports. */
#define FEAT_CPM_FAT (FEAT_BDOS_FAT || FEAT_CPNET_FAT)

#ifndef FEAT_NATIVE_FAT
/** @brief Provide native guest file and directory access through the DMA mailbox. */
#define FEAT_NATIVE_FAT 1
#endif

#ifndef FEAT_SEARCH_PATH
/** @brief Search monitor directories for programs, scripts and standalone support files. */
#define FEAT_SEARCH_PATH 1
#endif

#ifndef FEAT_DIR_SORT
/** @brief Enable sorting options (/o, -S/-t/-r/-U) and default name sort on ls. */
#define FEAT_DIR_SORT 1
#endif

#ifndef FEAT_RECURSIVE
/** @brief Enable recursive copy (copy /s, cp -r) and delete (deltree, rm -r). */
#define FEAT_RECURSIVE 1
#endif

#ifndef FEAT_FORCE_DELETE
/** @brief Enable /y on deltree and -f on rm to bypass confirmation prompts (requires FEAT_RECURSIVE). */
#define FEAT_FORCE_DELETE 0
#endif

#ifndef FEAT_VOL_LABEL
/** @brief Enable FatFs volume label support (FF_USE_LABEL) and the vol and label commands. */
#define FEAT_VOL_LABEL 0
#endif

#ifndef FEAT_SCRIPT_FLOW
/** @brief Enable do, :label, goto, single-line if, and exit/return in scripts. */
#define FEAT_SCRIPT_FLOW 1
#endif

#ifndef FEAT_DISASM
/** @brief Disassemble Z80 instructions at the monitor and on opcode watches. */
#define FEAT_DISASM 1
#endif

#ifndef FEAT_XYMODEM
/** @brief Enable the optional rx and sx monitor commands for X/YMODEM. */
#define FEAT_XYMODEM 0
#endif

#ifndef FEAT_ZMODEM
/** @brief Send and receive ZMODEM batches at the monitor prompt. */
#define FEAT_ZMODEM 1
#endif

#ifndef FEAT_INTEL_HEX
/** @brief Load and save Intel HEX through the monitor. */
#define FEAT_INTEL_HEX 1
#endif

#ifndef FEAT_HELP_DESCRIPTIONS
/** @brief Include command descriptions in monitor help. */
#define FEAT_HELP_DESCRIPTIONS 1
#endif

#ifndef FEAT_TMS9918
/** @brief Include AVR-side TMS9918A detection, initialization, port observers and monitor commands. */
#define FEAT_TMS9918 1
#endif

#ifndef FEAT_SN76489
/** @brief Mute and report the write-only SN76489 sound chip at SN76489_PORT. */
#define FEAT_SN76489 1
#endif

#ifndef FEAT_MSX_KEY
/** @brief Enable emulated MSX keyboard matrix ports at MSX_KEY_BASE. */
#define FEAT_MSX_KEY 1
#endif

#ifndef FEAT_RTC_DS1306
/** @brief Select the DS1306+ SPI real-time clock driver. */
#define FEAT_RTC_DS1306 0
#endif

#ifndef FEAT_RTC_DS1302
#ifdef FEAT_RTC
/** @brief Select the DS1302+ multiplexed real-time clock driver. */
#define FEAT_RTC_DS1302 (FEAT_RTC && !FEAT_RTC_DS1306)
#else
/** @brief Select the DS1302+ multiplexed real-time clock driver. */
#define FEAT_RTC_DS1302 (!FEAT_RTC_DS1306)
#endif
#endif

#ifndef FEAT_RTC
/** @brief Enable the monitor date command and RTC access through BDOS and SIMH. */
#define FEAT_RTC (FEAT_RTC_DS1302 || FEAT_RTC_DS1306)
#endif

#ifndef FEAT_SST_FLASH
/** @brief Enable SST39SF0x0 flash erase and programming monitor commands. */
#define FEAT_SST_FLASH 0
#endif

#ifndef FEAT_BANKING
/** @brief Enable behavioral autodetection and switching for 2-window and 4-window banked memory cards. */
#define FEAT_BANKING 1
#endif

#ifndef FEAT_DEBUG_SLOW_CPU
/** @brief Lengthen software-clock debugger pulse and settling delays for slower NMOS Z80 CPUs. */
#define FEAT_DEBUG_SLOW_CPU 0
#endif

#ifndef FEAT_DEBUG_BDOS
/** @brief Include monitor-controlled tracing for standalone and exported-drive BDOS calls. */
#define FEAT_DEBUG_BDOS 0
#endif

#ifndef FEAT_BENCHMARK
/** @brief Enable the monitor bench command and hot-path diagnostic counters. */
#define FEAT_BENCHMARK 0
#endif

#if FEAT_DEBUG_BDOS && !FEAT_CPM_FAT
#error "FEAT_DEBUG_BDOS requires FEAT_BDOS_FAT or FEAT_CPNET_FAT"
#endif

#if FEAT_SST_FLASH && !FEAT_BANKING
#error "FEAT_SST_FLASH requires FEAT_BANKING"
#endif

#if FEAT_FORCE_DELETE && !FEAT_RECURSIVE
#error "FEAT_FORCE_DELETE requires FEAT_RECURSIVE"
#endif

#if FEAT_RTC_DS1302 && FEAT_RTC_DS1306
#error "Select only one of FEAT_RTC_DS1302 or FEAT_RTC_DS1306"
#endif

#if defined(__AVR__) && FEAT_RTC && !FEAT_RTC_DS1302 && !FEAT_RTC_DS1306
#error "FEAT_RTC requires FEAT_RTC_DS1302 or FEAT_RTC_DS1306"
#endif

#if !FEAT_RTC && (FEAT_RTC_DS1302 || FEAT_RTC_DS1306)
#error "FEAT_RTC_DS1302 and FEAT_RTC_DS1306 require FEAT_RTC"
#endif
