# Firmware optimization

**Complete · 2026-12-20.** All five orders are complete and archived. Keep
the accepted fast seek maps, FatFs R0.16 patch 2, uniform `-Os` (with LTO,
`-mcall-prologues`, `-mrelax` and `-Wl,--relax`), the
[IORQ and bus transfer optimizations](../complete/firmware/iorq-optimization.md#outcome),
[Disk I/O optimization](../complete/firmware/disk-io-optimization.md#outcome)
at `7c3f622`, `4f7bf1d`, `0e51361`, `e469503` and the verified Milestones 1–3
follow-up (`83f411bbf2ad`),
[Debugger optimization](../complete/firmware/debugger-optimization.md#outcome)
at `7da7427` and `ed6ad48`,
[Code size optimization](../complete/firmware/code-size-optimization.md#outcome)
(`b8e808f05828`, −1,856 B flash / −38 B SRAM vs `83f411bbf2ad`), and
[AVR compiler and linker flags](../complete/firmware/avr-compiler-flags.md#outcome)
on `2edb69e`. This page keeps the shared priorities, baseline and test procedure.

**Next.** All five plans in this series are complete and archived. Final stock
Rev 6 (`b8e808f05828`) uses **84,030 B flash** and **3,835 B static SRAM**
(`+1,716 B` flash, `−32 B` static SRAM vs `016ca8e`). Keep building fast-seek
maps at mount for all supported image formats.

## Work order

This page serves as the README and execution guide for the firmware
optimization series. Each sub-plan ranks its own experiments by expected
benefit relative to implementation and verification cost. Work through the
plans in the recommended execution order below, use the
[same comparison procedure](#schedule-the-comparisons) throughout and
record shared runs once.

| Order | Plan | Estimated LOE | Expected payoff & primary benchmark | Next step |
| ---: | --- | --- | --- | --- |
| 1 | [IORQ and bus transfers](../complete/firmware/iorq-optimization.md) | **Complete** | Phases 1–3 (`59975d0`, `8631492`, fixed dispatch/`survey`/`about features`/autodetected banking, TMS9918A, and J4, `FEAT_*` & `BASE`/`PORT`, `GPIOR0` flags, `#if`-free `iorq_dispatch()`): final **85,822 B flash, 3,871 B SRAM** (`8715b0bdab1a`; `selector-in` **−30.3%**, `selector-out` **−27.7%**, `sys-info` **−3.1%**, `read/write-window` **−6.5%/−6.0%**, Altair `PIP` **−1.99%**, `MD0:` **−3.0/−2.5 ms** vs `0230ec0`) | Archived. |
| 2 | [Disk I/O optimization](../complete/firmware/disk-io-optimization.md#outcome) | **Complete** | Ranks 1–6 + follow-up M1–M3, `disk_sync()` and polish (`zero` dropped): **85,886 B flash (+64), 3,873 B SRAM (+2) vs `d6fdab0`** (`−52.8%` to `−62.4%` block sync, `−5.7%` to `−7.9%` RomWBW `K→A`, `−36.7%` `bdos-open`, `−0.250 s` `hitechc_build`). | Archived (`83f411bbf2ad`). |
| 3 | [Debugger optimization](../complete/firmware/debugger-optimization.md#outcome) | **Complete (`7da7427`, `ed6ad48`, `369e4b8`)** | **+544 B flash, +0 B SRAM vs `e469503`** (`narrow-opfetch` **−70.8%** to `676 kHz` pure, `narrow-memwr` **−76.0%** to `967 kHz` pure, `debug-watch` **−36.3%**, `step 4096` **−21.2% to −26.6%**, `debug-break` **−17.6%**) | Archived (`369e4b8`, `FEAT_DEBUG_SLOW_CPU=0` CMOS default at `4a9d1ec0cd44`). `GPIOR0` `watch_flag` landed in [IORQ optimization](../complete/firmware/iorq-optimization.md); wide-range follow-up lives in [Memory-wait debugging](../firmware-features/mwait-debugging.md). |
| 4 | [Code size optimization](../complete/firmware/code-size-optimization.md#outcome) | **Complete** | Passes 1–3 (`NOINLINE` helpers, `regular_file()`, `cli_shared_usages[]`, `open_cached` `goto done;`, mergeable `PSTR()`, `puts_P`/`putchar`, `iorq_survey`/`breakwatch`, large-frame wrappers including `mem_loadbin_buf` and `path_op_work`, cold `.data` tables): **84,030 B flash (−1,856), 3,835 B SRAM (−38) vs `2cb86d8`**, `bdos_execute` frame **188 → 76 B**. | Archived (`b8e808f05828`). |
| 5 | [AVR compiler and linker flags](../complete/firmware/avr-compiler-flags.md#outcome) | **Complete** | Full `2edb69e` retest (91 extended builds × regular & `FEAT_DISASM=0`, 10 extra Order 2–4 hot modules and `ff.c`, 6 cold-only variants, 19 `--benchmark` & 6 `--timed-smoke` Rev 6 batches): kept uniform `-Os`, LTO, `-mcall-prologues`, `-mrelax`, `-Wl,--relax` (`84,030 B` flash, `3,835 B` SRAM). | Archived (`b8e808f05828`). |

### Why this execution order

1. **High-signal byte I/O first with zero new harness work.** Altair floppy
   `PIP` already runs in the hardware smoke test, exercises `iorq_dispatch`
   and `z80_run` 148,784 times per boot and copy, and repeats within 5 ms.
   Settling `z80_run` and `iorq_dispatch` first gives a stable bus baseline
   for every subsequent storage and debugger trial.
2. **SPI speed, expander setup and storage throughput second.** Restoring
   `SPI2X=1` and streamlining/coalescing MCP23S17 SPI writes need no new
   harness work and speed up SD sector transfers, DMA setup and debugger
   reads together. Next, Disk I/O adds the 514-byte guarded span in
   `benchmark.c` (testing the shared `mem_write_page` loop once for both
   disk and bus plans) and new host/board automation for standalone BDOS and
   repeated-mount `PIP` copies. Its Altair `floppy_read` split builds
   directly on the settled dispatcher.
3. **Software-clock debugger third.** Both normal execution and stepping live
   in `lib/bus/z80.c`; running the four localized debugger trials right after
   bus and file work avoids overlapping edits in `z80.c`.
4. **Code size fourth.** Re-ranking linked symbols after hot-path changes
   keeps size refactorings in `cpmfs.c`, `bdos.c` and monitor commands from
   being invalidated by earlier loop edits or accidentally slowing newly
   tuned paths.
5. **Compiler and linker flags last.** Function sizes and call distances
   determine how much linker relaxation (`rcall` vs `call`), shared
   prologues and LTO partitioning save, so the final flag screen must run
   on the finished codebase.

## Current baseline

| Commit | Decision | Regular flash | Static SRAM |
| --- | --- | ---: | ---: |
| `016ca8e` | [Benchmarks](../complete/firmware/disk-io-optimization.md#integrated-benchmarks) left the regular HEX unchanged. Keep the [stock flags](../complete/firmware/avr-compiler-flags.md#local-optimization-of-the-bus-modules). | 82,314 | 3,867 |
| `a22d0cd` | [Fast seek](../complete/firmware/disk-io-optimization.md#evaluate-fatfs-fast-seek) cut both copies together by 5.7% on slice 0 and 45.5% on slice 3. The boot menu appeared 0.417 s later. | 83,126 (+812) | 4,103 (+236) |
| `f115218` | [FatFs R0.16 patch 2](../complete/guest-software-and-storage/fatfs-upgrade.md#outcome) retained the maps and file semantics. Both regular copy pairs stayed within 0.4% of the previous times. | 83,260 (+134) | 4,103 (+0) |
| `59975d0` | [IORQ and bus transfers](../complete/firmware/iorq-optimization.md#outcome) landed Trials 1–4 (`FEAT_TIMER_IRQ=0` default), cutting regular Altair `PIP` by 7.1% and `simh` by 5.7%. | 83,112 (−148) | 4,099 (−4) |
| `8631492` | [External port optimization](../complete/firmware/iorq-optimization.md#phase-1-linked-sizes-and-rev-6-results-f115218-baseline) bypassed external PROGMEM tables while keeping `tms_save_reg` out of line, cutting external port dispatch to 5–6 cycles and `MD0:` copies by 0.4–0.5%. | 83,094 (−18) | 4,099 (+0) |
| `7c3f622` | [SPI2X and MCP23S17 streamlining](../complete/firmware/disk-io-optimization.md#rank-1-and-rank-2-results) restored `10 MHz` SPI (`SPI2X=1`), pipelined SPI buffer loops, inlined CS/SPDR helpers, shadow-skipped unchanged writes and coalesced Port A/B pairs, cutting RomWBW copies by 7.1–10.0%, Altair `PIP` by 12.8% and `bdostest` by 19.0%. | 83,278 (+184) | 4,099 (+0) |
| `4f7bf1d` | [Page transfer loops](../complete/firmware/disk-io-optimization.md#rank-3-results) replaced dual end/wrap tests with `stop = end + 1` in `DEFINE_MEM_WRITE_PAGE` and `mem_read_page`, cutting 4 cycles/byte (−23.0% 512-byte guest writes, −21.5% to −23.3% 128-byte reads, −4.3% `loadbin`). | 83,266 (−12) | 4,099 (+0) |
| `0e51361` | [Warm-hit record lookup](../complete/firmware/disk-io-optimization.md#rank-5-results) cached canonical `fn[11]` and `dir_len` in `file_slot_t` with `NOINLINE open_record_slow`, cutting 2,248–2,314 cyc/rec (−11% to −12%), `seqread` by 6.4% and `--apps` by 0.483 s (`record_io` stack −51 B). | 83,546 (+280) | 4,123 (+24) |
| `e469503` | [Floppy fast-seek maps](../complete/firmware/disk-io-optimization.md#rank-6-results) reused `diskimg.c` CLMT for SIMH/Altair/floppy images and skipped redundant `raw137_seek` calls, cutting `floppy-read` by 35.5%, `floppy-write` by 58.9%, Altair `PIP` by 24.7% and `check_simh` by 15.5%. | 83,682 (+136) | 4,123 (+0) |
| `ed6ad48` | [Debugger optimization](../complete/firmware/debugger-optimization.md#outcome) (`7da7427` + refactor) added low-address/prefix/`IOXINT` fast-miss filtering, `F_CPU`-scaled 200/250 ns clock delays, `fputs`-based `disasm_mem()`, and shared `ALWAYS_INLINE`, cutting `narrow-opfetch` 67.7% (`597 kHz` pure), `narrow-memwr` 72.2% (`810 kHz` pure), and `debug-watch` 36.2%. | 84,232 (+550) | 4,123 (+0) |
| `369e4b8` | [Debugger optimization](../complete/firmware/debugger-optimization.md#outcome) added compile-time `FEAT_DEBUG_SLOW_CPU` (default `0` for 10 MHz CMOS `60/150 ns` delays; `1` for NMOS `200/250 ns`), cutting `narrow-opfetch` 70.8% (`676 kHz` pure) and `narrow-memwr` 76.0% (`967 kHz` pure) vs `e469503`. | 84,226 (−6) | 4,123 (+0) |
| local (Phase 2) | [Phase 2](../complete/firmware/iorq-optimization.md#phase-2-fixed-port-dispatch-survey-autodetection-and-gpior0-flags) replaced soft ports/`assign` with fixed dispatch, `survey`, `mem_detect()`, autodetected `FEAT_BANKING`/`FEAT_TMS9918`, `iorq_last_data`, `INTERNAL_PORT_MAX` fast-out, `GPIOR0`/`GPR.GPR0` flags, and `z80_run()` loop split. | 84,974 (+748) | 3,870 (−253) |
| local (Phase 3) | [Phase 3](../complete/firmware/iorq-optimization.md#phase-3-flag-normalization-j4-autodetection-and-dispatch-codegen): `FEAT_*` & `BASE`/`PORT` normalization, `survey` (`Memory:` before `I/O wait:`), sorted & gated `about features` (one per line, no wrapping), Rev 5/6 J4 autodetection (`IOWAIT_RANGE`, `GPIOR0` bit 2), `ctrl_sel_read()` + cold-label `sbic` IORQ optimizations, `SYS_INFO` J4 gating, and `sst_write`/`sst_erase`/`cli_base` guards. | 85,822 (+848) | 3,871 (+1) |
| local (Disk M1–M3) | [Follow-up M1–M3](../complete/firmware/disk-io-optimization.md#follow-up-milestones-13-results-vs-d6fdab0): fixed-size `mount`, `disk_sync()`/`CTRL_SYNC`, `diskimg_sync_all()`, `cpmfs.c` single-walk `op_open()`/`op_file_size()` sync cleanup, and polish (`NOINLINE` `prepare_block_slot`/`detect_format`, merged sync error, `file_slot_t.attr` offset, `mmc.c` `CTRL_SYNC` order). | 85,886 (+64) | 3,873 (+2) |
| local (Code size) | [Code size optimization](../complete/firmware/code-size-optimization.md#outcome): Passes 1–3 (`NOINLINE` cold helpers, `regular_file()`, `cli_shared_usages[]`, `open_cached` `goto done;`, mergeable `.progmem.str1.1` `PSTR()`, `puts_P`/`putchar`, `iorq_survey`/`breakwatch`, large-frame wrappers including `mem_loadbin_buf`/`path_op_work`, and cold `.data` table removal). `bdos_execute` frame 188 → 76 B; smoke + `--apps` parity verified. | 84,030 (−1,856) | 3,835 (−38) |

| `2edb69e` (Order 5) | [AVR compiler and linker flags](../complete/firmware/avr-compiler-flags.md#outcome) retested all 91 extended flags (regular + `FEAT_DISASM=0`), 10 extra hot modules/`ff.c` and 6 cold-only variants; kept uniform `-Os`, LTO, `-mcall-prologues`, `-mrelax`, `-Wl,--relax`. | 84,030 (+0) | 3,835 (+0) |

Use the [regular copy times](../complete/firmware/disk-io-optimization.md#current-baseline)
for end-to-end comparisons. The bus and debugger plans give the counts
and timings behind the individual operations.

**Board state.** The verified stock Rev 6 regular image (`b8e808f05828`,
84,030 flash and 3,835 static SRAM bytes) was restored and verified on
`/dev/ttyUSB0` after the Order 5 diagnostic trials (`avrdude`:
`84030 bytes of flash verified`; 3× regular smoke `20261220-040545`,
`040753`, `041001`; 3× `--apps` `20261220-041224`, `041436`, `041610`).
Diagnostic image `593e393df2ba` (97,610 flash / 4,114 static SRAM bytes)
has 3× `--benchmark` (`20261220-095159`, `095203`, `095208`) and 3×
`--timed-smoke` (`20261220-095228`, `095444`, `095700`).

## Supporting evidence

Each plan links to CSV files in a folder with the same name. The
tables retain the measurements and build identities needed for
comparisons. They omit generated binaries, source snapshots and
console transcripts. Use Git to retrieve the source at each revision.

| Shared record | How to use it |
| --- | --- |
| [Firmware images](firmware-optimization/images.csv) | Match the full HEX SHA-256, flash and static SRAM for the regular or diagnostic build. |
| [Run log](firmware-optimization/runs.csv) | Match a diagnostic row by `run_id`. For the comparison tables, select revision, platform and series, then order by sample. Keep the separate standalone checks out of the three-run means. |
| [Input checksums](firmware-optimization/fixtures.csv) | Look up the run's `fixture_set` to check the guest binaries, images and test data. |
| [Original integrated results](firmware-optimization/integrated-means.csv) | Compare the counts, means and ranges of the first host and board batches at `016ca8e`. |

In the run log, `revision` identifies the accepted change.
`checkout_before_commit` gives the Git revision recorded by the runner.
Most runs tested changes before committing them. The run ID retains
the original timestamp. In the copy columns, `ka` means K to A and
`ak` means A to K.
The [fast seek](../complete/firmware/disk-io-optimization/fast-seek.csv) candidate became
the control for the [FatFs comparison](../complete/guest-software-and-storage/fatfs-upgrade/comparison.csv).
Those two tables share the same six board runs at `a22d0cd`.

The [file](../complete/firmware/disk-io-optimization/diagnostics.csv),
[bus](../complete/firmware/iorq-optimization/diagnostics.csv) and
[debugger](../complete/firmware/debugger-optimization/diagnostics.csv) tables together cover
71 operations per diagnostic run. Divide the total by the count for
each nonempty batch. Board totals are AVR cycles at 20 MHz. Host totals
are nanoseconds. Average the per-run figures within one build and
platform. A zero count means the operation never ran.

## Original plan

Keep optimizations applicable across board revisions. Use the board
configuration for pin assignments and bank mappings.

Leave FatFs implementation code and the disk adapter unchanged.
The [disk plan](../complete/firmware/disk-io-optimization.md#original-plan) covers configuration
and targeted build settings.

Follow these priorities in order.

1. **Preserve correctness.** Keep the same results, side effects and error
   handling for the monitor and guest programs.
2. **Preserve or improve hot-path performance.** Judge changes primarily
   by file operations. Measure DMA, byte I/O, memory transfers, IORQ
   dispatch and normal execution to explain the results. Debugger
   operations have lower priority.
3. **Reduce compiled code size.** Count the entire linked flash image,
   including tables, initialized data and library code.

**Code clarity comes fourth.** Preserve or improve readability. Prefer the
simpler implementation when the measured results are equivalent.

### When to spend flash for speed

A measured hot-path speedup can justify a modest increase in flash. Allow
more room for changes that speed up debugging. Consider a debugger slowdown
to save space only if the firmware is running out of flash.

Before accepting a major increase, weigh the measured gain against the
extra bytes, remaining space and smaller alternatives. Set a flash budget
in bytes before the first such change. Deduct each major increase from
that budget and record the balance here. No budget has been set yet.

## Choose and verify a code optimization

Follow the [work order](#work-order) above.
Use time per call and frequency together to estimate the potential
gain across a complete workload.

Compare one code change at a time against the last accepted build. Record
the revision and local changes. Keep the toolchain, flags and features
fixed across each pair of builds.

1. Run the [matching host tests](../../firmware-build.md#handlers-and-matching-tests)
   and benchmarks. Rank candidates by likely time saved across the workload,
   guest command times and linked flash savings. Look for redundant code, tables
   and buffers in the largest modules.
2. For each promising candidate, [schedule the comparisons](#schedule-the-comparisons)
   for the affected paths and the uninstrumented image. Include all hot
   paths when a change affects shared bus or dispatch code.
3. Use the [repeated measurements](#repeat-and-resume) to decide which
   changes to keep. The accepted build becomes the next baseline.

Reject any change that breaks correctness. Reject repeatable hot-path
slowdowns unless the [debugger exception](#when-to-spend-flash-for-speed)
applies.

Report timing changes and both builds' total flash and static SRAM with
signed byte deltas. Check peak stack use when buffers or call depth
change. Use the full linked image to confirm any saving or charge
against the budget.

## Schedule the comparisons

List each candidate, its baseline, the change under test and the affected
workloads. Build and screen the candidates before the board session. Save
each build's ELF, HEX and flags before the next build overwrites them.
Record why a candidate was dropped so the next session can skip it.

Record the build target, board revision, memory mapper, clocks, installed
HEX checksum, guest versions, card marker and benchmark version with each
result. Compare timings only within the same setup.

The [board runner](../../../../firmware/test/run_board.py) rebuilds its
default target with `--upload`. For a separately built image, verify
the upload and run the checks without that option.

| Stage | What to run | When to move on |
| --- | --- | --- |
| Host and AVR builds | Run the relevant host tests and benchmarks. Compare linked sizes and inspect changed AVR instructions. | Drop incorrect candidates. Keep promising AVR changes even if host timings are flat. |
| Diagnostic image | With one upload, run all affected batches and check their outputs. Repeat short operations within each batch. | Resolve timer wrap, missing samples or wrong results before longer runs. |
| Uninstrumented image | Measure linked size and run the [hardware smoke test](../../hardware-validation.md#run-the-checks). | Require a pass, verified file contents and successful cleanup. |

The smoke test already times the [130-record PIP copies](../../hardware-validation.md#time-a-cpm-file-copy)
through final close and verifies both returned files byte for byte. Use
`copies` in `report.json` for each OS and direction. The runner's
`--repeat` repeats the entire smoke test. Based on the [previous runs](../complete/README.md#builds-tests-and-documentation)
of 64–68 seconds each, allow about 6½ minutes for three runs per build
when comparing two builds, plus time for uploads and diagnostic batches.

For pure bus, bank-switching and guest I/O comparisons free of SD card
jitter, [checks.py](../../../../firmware/test/rev6/checks.py) now runs the
SD-free RomWBW `MD0:` (`B:→B:`) 464-record RAM-disk copy (`0.1–3 ms`
spread across three runs) and records `md0`, `romwbw`, `command_seconds`,
and `command_summary` in `report.json` alongside every regular `run`.

For real-world storage, code-size and compiler-flag comparisons, run the
`--apps` suite in [apps.py](../../../../firmware/test/rev6/apps.py)
(Microsoft `M80`/`L80`, SLR `Z80ASM`/`SLRNK`, and HI-TECH C v3.09 staged
from `guest/RomWBW/Source/Images/`). Use it alongside the smoke test and
`MD0:` when evaluating changes that touch file lookup, buffering, or hot
dispatch loops. After firmware C or header edits, run
`python3 -B docs/audit_doxygen.py` (with Doxygen 1.18.0, or
`pio run -e host -t audit-doxygen`) locally before pushing so conditional
profile warnings are caught before CI.

### Repeat and resume

- Monitor diagnostic peak stack headroom whenever adding buffers under
  `BENCHMARK`. During Order 2 (~35 runs), two non-reproducing board glitches
  occurred: one CP/M 2.2 `A>` prompt timeout (`20261218-161314`) and one
  unexpected diagnostic AVR reset during `md0` (`20261218-201612`).

- For the baseline, flag comparisons and most promising changes, start
  with three runs per build. Collect them while each image is installed.
  Use the baseline runs to establish normal variation for each workload.
  Compare arithmetic means and keep all samples, counts and ranges. If
  the variation could change the decision, extend both sets to five runs.
  Report any remaining uncertainty without claiming a speedup.
- Share a baseline across candidates tested under the same conditions.
  Reuse a passed hardware result for an identical image, workload and
  setup. Keep diagnostic and uninstrumented results separate. Recheck
  the baseline after a setup change or if timings drift.
- Save each completed batch and its checks before starting the next.
  On failure, keep the logs, diagnose the cause and [confirm cleanup](../../hardware-validation.md#backups-and-recovery).
  Resume with the affected batch. Exclude failed runs from averages.
  Restart an interrupted smoke test from the beginning.

### Run the benchmarks on the host first

Run each workload on the host before taking it to the board. Use the same
guests, inputs and result checks on both. The [card setup](../../hardware-validation.md#test-files)
copies only the listed programs. Include any new benchmark guest in both
setups and leave the prepared card in place between firmware builds.
Run the [board rehearsal](../../hardware-validation.md#rehearse-without-hardware)
with the intended files and disk images. Confirm all four CP/M copies
and cleanup before scheduling hardware runs.

Measure elapsed time per operation. Also count how often each operation
runs in a representative workload, such as an Altair floppy `PIP` copy,
a 130-record RomWBW `PIP` copy or a GREET debug session. Use the counts and time per call to estimate where
the workload spends its time. Avoid counting time in a DMA handler twice
when it also appears in the dispatch time.

Compare host builds on the same computer and report host results
separately. Host timings include emulator overhead and cannot predict
AVR cycle counts.

### Finish the board session

Restore the original firmware and verify the full flash against its
backup after temporary board trials. Use the [hardware recovery
procedure](../../hardware-validation.md#backups-and-recovery) if cleanup
or restoration fails.
