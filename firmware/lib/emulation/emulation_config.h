/**
 * @file
 * @ingroup guest
 * @brief Compile-time guest, monitor and firmware diagnostic options.
 */

#pragma once

#ifndef FEAT_ROMWBW
/** @brief Include the RomWBW monitor launcher, numbered image discovery, and 512-byte block DMA. */
#define FEAT_ROMWBW 1
#endif

#ifndef FEAT_SIMH
/** @brief Include the SIMH FEh pseudo-device for AltairZ80 guests. */
#define FEAT_SIMH 1
#endif

#ifndef FEAT_SIMH_HDSK
/** @brief Include the SIMH FDh hard disk controller. */
#define FEAT_SIMH_HDSK 1
#endif

#ifndef FEAT_SIMH_HDSK_ALTAIR
/** @brief Include the standard AltairZ80 8 MiB HDSK geometry. */
#define FEAT_SIMH_HDSK_ALTAIR FEAT_SIMH_HDSK
#endif

#ifndef FEAT_SIMH_FLOPPY
/** @brief Include Altair 88-DISK and its bootstrap. */
#define FEAT_SIMH_FLOPPY 1
#endif

/** @brief Whether a guest image controller owns monitor mounts. */
#define FEAT_DISK_IMAGES (FEAT_ROMWBW || FEAT_SIMH_FLOPPY || FEAT_SIMH_HDSK)

#ifndef FEAT_BDOS_FAT
/** @brief Enable standalone CP/M programs with FAT-backed BDOS. */
#define FEAT_BDOS_FAT 1
#endif

#ifndef FEAT_CPNET_FAT
/** @brief Enable the RomWBW CP/NET file service. */
#define FEAT_CPNET_FAT FEAT_BDOS_FAT
#endif

/** @brief Include the shared FAT file service and monitor directory exports. */
#define FEAT_CPM_FAT (FEAT_BDOS_FAT || FEAT_CPNET_FAT)

#ifndef FEAT_CPNET_FAT_CPM3
/** @brief Include exact lengths, truncation and labeled full-directory searches on exports. */
#define FEAT_CPNET_FAT_CPM3 FEAT_CPNET_FAT
#endif

#ifndef FEAT_BDOS_FAT_WILDCARD_MUTATIONS
/** @brief Allow wildcard renames and attribute changes on FAT-backed CP/M drives. */
#define FEAT_BDOS_FAT_WILDCARD_MUTATIONS FEAT_CPM_FAT
#endif

#ifndef FEAT_BDOS_FAT_SUBMIT_SCAN
/** @brief Scan for submit files after standalone drive reset. */
#define FEAT_BDOS_FAT_SUBMIT_SCAN FEAT_BDOS_FAT
#endif

#ifndef FEAT_BDOS_FAT_CLOCK_SET
/** @brief Allow standalone programs to set the real-time clock. */
#define FEAT_BDOS_FAT_CLOCK_SET FEAT_BDOS_FAT
#endif

#ifndef FEAT_BDOS_FAT_FILE_STAMP_WRITE
/** @brief Allow ZSDOS function 103 to set FAT modification times. */
#define FEAT_BDOS_FAT_FILE_STAMP_WRITE FEAT_BDOS_FAT
#endif

#ifndef FEAT_BDOS_FAT_PATH
/** @brief Search configured utility directories for standalone programs and support files. */
#define FEAT_BDOS_FAT_PATH FEAT_BDOS_FAT
#endif

#ifndef FEAT_BDOS_FAT_INITIAL_USER
/** @brief Let the monitor set the initial standalone CP/M user. */
#define FEAT_BDOS_FAT_INITIAL_USER FEAT_BDOS_FAT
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
/** @brief Enable monitor date commands and RTC DMA/BDOS services. */
#define FEAT_RTC (FEAT_RTC_DS1302 || FEAT_RTC_DS1306)
#endif

#ifndef FEAT_SST_FLASH
/** @brief Enable SST39SF0x0 flash erase and programming monitor commands. */
#define FEAT_SST_FLASH 0
#endif

#ifndef FEAT_XMODEM_1K
/** @brief Transmit 1024-byte packets in XMODEM send instead of 128-byte packets. */
#define FEAT_XMODEM_1K 1
#endif

#ifndef FEAT_BANKING
/** @brief Enable behavioral autodetection and switching for 2-window and 4-window banked memory cards. */
#define FEAT_BANKING 1
#endif

#ifndef FEAT_TIMER_IRQ
/** @brief Drive Z80 /INT from the 50 Hz DMA timer when enabled by the guest. */
#define FEAT_TIMER_IRQ 0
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

#if FEAT_CPNET_FAT_CPM3 && !FEAT_CPNET_FAT
#error "FEAT_CPNET_FAT_CPM3 requires FEAT_CPNET_FAT"
#endif

#if FEAT_DEBUG_BDOS && !FEAT_CPM_FAT
#error "FEAT_DEBUG_BDOS requires FEAT_BDOS_FAT or FEAT_CPNET_FAT"
#endif

#if FEAT_SST_FLASH && !FEAT_BANKING
#error "FEAT_SST_FLASH requires FEAT_BANKING"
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
