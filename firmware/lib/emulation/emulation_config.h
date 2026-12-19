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

#ifndef FEAT_SIMH_FLOPPY
/** @brief Include Altair 88-DISK and its bootstrap. */
#define FEAT_SIMH_FLOPPY 1
#endif

/** @brief Whether a guest image controller owns monitor mounts. */
#define FEAT_DISK_IMAGES (FEAT_ROMWBW || FEAT_SIMH_FLOPPY)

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
/** @brief Include AVR-side TMS9918A support on boards with a configured video port. */
#define FEAT_TMS9918 1
#endif

#ifndef FEAT_TIMER_IRQ
/** @brief Drive Z80 /INT from the 50 Hz DMA timer when enabled by the guest. */
#define FEAT_TIMER_IRQ 0
#endif

#ifndef FEAT_DEBUG_SLOW_CPU
/** @brief Lengthen software-clock debugger pulse and settling delays for slower NMOS Z80 CPUs. */
#define FEAT_DEBUG_SLOW_CPU 0
#endif

#ifndef DEBUG_BDOS
/** @brief Include monitor-controlled tracing for standalone and exported-drive BDOS calls. */
#define DEBUG_BDOS 0
#endif

#if FEAT_CPNET_FAT_CPM3 && !FEAT_CPNET_FAT
#error "FEAT_CPNET_FAT_CPM3 requires FEAT_CPNET_FAT"
#endif

#if DEBUG_BDOS && !FEAT_CPM_FAT
#error "DEBUG_BDOS requires FEAT_BDOS_FAT or FEAT_CPNET_FAT"
#endif
