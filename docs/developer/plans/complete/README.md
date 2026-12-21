# Completed plans

Each document preserves the original plan and its outcome, including
implementation decisions and test results. Commands, interfaces and checklists reflect the work
at the time. A completed plan can include experiments that were dropped
or hardware checks that were deferred. See [open plans](../README.md)
for remaining work and the [developer guide](../../README.md) for current procedures.

## Firmware

| Plan | Outcome |
| --- | --- |
| [Firmware code review](firmware/firmware-code-review.md) | Findings, fixes and Rev 6 verification |
| [Firmware refactoring](firmware/firmware-refactoring.md) | Shared monitor command definitions and helpers |
| [RomWBW reset bank on Rev 6](firmware/romwbw-boot-hang.md) | Selecting the bank before the first opcode fetch fixed the silent launch. All 28 launches reached the menu. |
| [Firmware feature flags](firmware/firmware-feature-flags.md) | Added monitor, disk and CP/M switches. Recorded linked Rev 6 sizes and verified both CP/M 3 modes in emulation. |
| [Z80 disassembler review](firmware/disassembler-review.md) | Correct indexed decoding and debugger instruction boundaries |
| [Disassembler size and performance](firmware/disassembler-size.md) | Saved 1,722 bytes of Rev 6 flash relative to the corrected decoder |
| [Disassembler and file service stack](firmware/disassembler-and-file-service-measurements.md) | Stock-adjusted Rev 6 peak stack stayed at 755 B for disassembly and 1,348 B (1,372 B from `romwbw`) for mapped `PIP` through close. |
| [ZMODEM receiver stack use](firmware/zmodem-stack-use.md) | Stock-adjusted Rev 6 peak stack stayed at 2,903 B on a 65,539-byte dual-window upload (2,907 B canceled) with over 9,370 B of free SRAM gap. |
| [Debugger optimization](firmware/debugger-optimization.md) | Software-clock debugger fast-miss filtering, `F_CPU`-scaled CMOS/NMOS delays (`FEAT_DEBUG_SLOW_CPU`), `fputs` disassembly, and `z80.c` refactor (`7da7427`, `ed6ad48`, `369e4b8`, +544 B flash, +0 B SRAM) cut `narrow-opfetch` 70.8% (`676 kHz` pure), `narrow-memwr` 76.0% (`967 kHz` pure), and `debug-watch` 36.3%. |
| [IORQ and bus transfers](firmware/iorq-optimization.md) | Phases 1–3 complete (`59975d0`, `8631492`, fixed dispatch/`survey`/`about features`/autodetected banking, TMS9918A, and J4, `FEAT_*` & `BASE`/`PORT`, `GPIOR0` flags, `#if`-free `iorq_dispatch()` with `sbic` + non-hoisted `ctrl_sel_read()`; final `85,822 B` flash / `3,871 B` SRAM, `8715b0bdab1a`). |
| [Disk I/O optimization](firmware/disk-io-optimization.md) | Fast-seek maps, Ranks 1–6 (`7c3f622`, `4f7bf1d`, `efad9d5`, `0e51361`, `e469503`), and follow-up Milestones 1–3 (fixed-size `mount`, `disk_sync()`/`CTRL_SYNC`, `diskimg_sync_all()`, `cpmfs.c` single-walk `op_open()`/`op_file_size()` sync cleanup, and flash/codegen polish; `zero` dropped) verified on host and Rev 6 (`85,886 B` flash / `3,873 B` SRAM, `83f411bbf2ad`, `+64 B` / `+2 B` vs `d6fdab0`). |
| [Code size optimization](firmware/code-size-optimization.md) | Three passes (`NOINLINE` cold helpers, `regular_file()`, shared `cli_shared_usages[]`, `open_cached` `goto done;`, mergeable `.progmem.str1.1` `PSTR()`, `puts_P`/`putchar`, `iorq_survey`/`breakwatch`, large-frame wrappers including `mem_loadbin_buf` and `path_op_work`, and cold `.data` table removal) saved 1,856 B flash and 38 B static SRAM (`85,886 → 84,030 B`, `3,873 → 3,835 B`, `b8e808f05828`) and shrank `bdos_execute`'s frame `188 → 76 B`; host, Doxygen, smoke, and `--apps` checks passed. |
| [AVR compiler and linker flags](firmware/avr-compiler-flags.md) | Full `2edb69e` retest (91 extended builds × regular and `FEAT_DISASM=0`, 10 extra hot modules and `ff.c`, 6 cold-only variants, 19 `--benchmark` and 6 `--timed-smoke` Rev 6 batches) confirmed uniform `-Os`, LTO, `-mcall-prologues`, `-mrelax` and `-Wl,--relax` (`84,030 B` flash / `3,835 B` SRAM, `b8e808f05828`; `+1,716 B` / `−32 B` vs `016ca8e`). |
| [Firmware optimization](firmware/firmware-optimization.md) | All five orders complete and archived (`016ca8e` → `2edb69e`/`75b559f`, `b8e808f05828`): `84,030 B` flash (`+1,716 B`), `3,835 B` static SRAM (`−32 B`), `/WAIT` poll `~41 → 5–6 cyc`, `selector-in/out` `−47.7%/−46.7%`, Altair `PIP` `−46.4%`, slice 0 `−20.5%/−15.1%`, slice 3 `−57.4%/−32.8%`. |
| [SIMH pseudo-device](firmware/simh-pseudo-device.md) | Stock Rev 6 supports FEh services and FDh hard disks. CP/M 2.2 and native-banked CP/M 3 passed file copies on the board. |
| [Simplify the DMA interface](firmware/dma-interface.md) | Retained the existing protocol and guest code after Rev 6 timing, size and correctness trials. The marginal gains did not justify the added complexity. |

## Guest software and storage

| Plan | Outcome |
| --- | --- |
| [FatFs upgrade](guest-software-and-storage/fatfs-upgrade.md) | R0.16 patch 2 retained fast seek and retry handling. Both PIP copy pairs stayed within 0.4% of the previous times on regular firmware. |
| [RomWBW drivers, DMA and CP/NET](guest-software-and-storage/romwbw-cpnet.md) | Implementation and Rev 6 acceptance runs |
| [CP/M FAT directory enhancements](guest-software-and-storage/zsdos-cpnet-fat.md) | ZSDOS integration, file dates and application tests |
| [RomWBW FAT drives](guest-software-and-storage/romwbw-fat-drives.md) | Shared BDOS requests and stock CP/NET drive mapping |
| [Guest files and disk discovery](guest-software-and-storage/guest-files-and-disk-discovery.md) | Verified `ED.COM` persistence, CP/M 2.2 `CPNETSTS` and read-only `HD7`-to-`HD5` slot discovery on Rev 6 with DTR resets and ZMODEM readback. |

## Builds, tests and documentation

| Plan | Outcome |
| --- | --- |
| [Host test harness](builds-tests-and-documentation/test-harness.md) | Automated monitor, guest and RomWBW integration tests |
| [Interactive host console and debugger](builds-tests-and-documentation/interactive-host-console-and-debugger.md) | Booted both CP/M versions in one Linux session. Verified first-fetch breakpoints, stepping and I/O traces on the host and stock Rev 6. |
| [macOS host checks](builds-tests-and-documentation/macos-host-checks.md) | Fixed macOS PTY handling (`f56fee1`, `ae2bccc`, `0e1f745`) and passed local `check`, `integration`, packaged `integration-all`, and a live interactive console check on macOS. |
| [Guest service board tests](builds-tests-and-documentation/guest-service-board-tests.md) | Both RomWBW slices passed 130-record copies and warm boots on the replacement disk. Hardware Validation replaced the routine checklist. |
| [Automated Rev 6 validation](builds-tests-and-documentation/automated-rev6-validation.md) | Ten smoke tests passed in 64–68 seconds each, including timed CP/NET copies, ZMODEM readback and cleanup. Card backups were verified separately. |
| [PlatformIO migration](builds-tests-and-documentation/platformio-build.md) | One build system for firmware, guest programs and host tests |
| [Documentation overhaul](builds-tests-and-documentation/documentation-overhaul.md) | Wiki import, task guides and reference material |
| [Task plan workflow](builds-tests-and-documentation/task-plan-workflow.md) | Added guidelines for starting, updating and archiving a plan and applied them to this example. |
| [Blog publishing workflow](builds-tests-and-documentation/blog-publishing.md) | Documented draft visibility, publication and automatic deployment. |
| [Firmware Doxygen reference](builds-tests-and-documentation/doxygen.md) | Generated API documentation and configuration audits |
