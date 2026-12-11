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
/** @brief Include Altair 88-DISK, its bootstrap, and the default 88-2SIO port aliases. */
#define FEAT_SIMH_FLOPPY 1
#endif

/** @brief Whether a guest image controller owns monitor mounts. */
#define FEAT_DISK_IMAGES (FEAT_ROMWBW || FEAT_SIMH_FLOPPY)

#ifndef FEAT_DISASM
/** @brief Disassemble Z80 instructions at the monitor and on opcode watches. */
#define FEAT_DISASM 1
#endif

#ifndef FEAT_XYMODEM
/** @brief Transfer files through the monitor using X/YMODEM. */
#define FEAT_XYMODEM 1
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
