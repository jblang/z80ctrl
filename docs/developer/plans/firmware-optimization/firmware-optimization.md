# Firmware optimization

**Open · 2026-12-19.** Keep the accepted fast seek maps, FatFs R0.16
patch 2, uniform `-Os`, the
[IORQ and bus transfer optimizations](iorq-optimization.md#outcome)
at `8631492`,
[Disk I/O optimization](disk-io-optimization.md#outcome)
at `7c3f622`, `4f7bf1d`, `0e51361` and `e469503`, and
[Debugger optimization](../complete/firmware/debugger-optimization.md#outcome)
at `7da7427` and `ed6ad48`. This page keeps the shared
priorities, baseline and test procedure. Record each open trial in its own plan.

**Next.** Order 1 core trials (`59975d0`/`8631492`) and Order 2 Ranks 1–6
(`7c3f622`, `4f7bf1d`, `efad9d5`, `0e51361`, `e469503`) are complete at
`e469503` (`24547a9e20ba`). Both plans are reopened for follow-ups:
[IORQ and bus transfers](iorq-optimization.md) for follow-up trials (fixed
I/O port dispatch, `GPIOR0` flags and `iorq_last_data`), and
[Disk I/O optimization](disk-io-optimization.md#open-follow-up-work)
for fixed disk image sizing (`zero` + `mount`), RomWBW `CTRL_SYNC`,
monitor-return `diskimg_sync_all()`, and `cpmfs.c` `op_open()` /
`op_file_size()` cleanup. Order 3
([Debugger optimization](../complete/firmware/debugger-optimization.md#outcome))
is complete and archived at `7da7427` / `ed6ad48` / `369e4b8` (`FEAT_DEBUG_SLOW_CPU=0` CMOS default, `4a9d1ec0cd44`, `84,226 B` flash / `4,123 B` static SRAM). Keep building fast-seek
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
| 1 | [IORQ and bus transfers](iorq-optimization.md#outcome) | **Reopened (follow-up)** | Core trials landed: **−166 B flash, −4 B SRAM** (`−7.1%` Altair `PIP`, `−5.8%` `simh`, `5–6`-cycle external dispatch). Open follow-ups: fixed I/O port dispatch (`−256 B` SRAM, ~`−350–500 B` flash, ~`11–18` cyc/dispatch), `GPIOR0` flags and `iorq_last_data`. | Core landed at `59975d0` / `8631492` with `FEAT_TIMER_IRQ=0`. Execute [follow-up experiments](iorq-optimization.md#open-follow-up-experiments). |
| 2 | [Disk I/O optimization](disk-io-optimization.md#outcome) | **Reopened (follow-up)** | Ranks 1–6 landed: **+588 B flash, +24 B SRAM vs `8631492`** (`−15.5%` `check_simh`, `−24.7%` Altair `PIP`, `−11%` to `−12%` warm record reads, `−0.483 s` `--apps`). Open follow-up: **~290–830 ms/copy on RomWBW `K→A`** plus eliminating per-block FAT dir-entry writes, typo-created 0-byte images, and double `op_open()` walks. | Landed at `7c3f622`, `4f7bf1d`, `efad9d5`, `0e51361` and `e469503`. Complete [open follow-up work](disk-io-optimization.md#open-follow-up-work): `zero` command, fixed-size `mount`, `CTRL_SYNC`, `diskimg_sync_all()`, and `cpmfs.c` `op_open()` / `op_file_size()` cleanup. |
| 3 | [Debugger optimization](../complete/firmware/debugger-optimization.md#outcome) | **Complete (`7da7427`, `ed6ad48`, `369e4b8`)** | **+544 B flash, +0 B SRAM vs `e469503`** (`narrow-opfetch` **−70.8%** to `676 kHz` pure, `narrow-memwr` **−76.0%** to `967 kHz` pure, `debug-watch` **−36.3%**, `step 4096` **−21.2% to −26.6%**, `debug-break` **−17.6%**) | Archived (`369e4b8`, `FEAT_DEBUG_SLOW_CPU=0` CMOS default at `4a9d1ec0cd44`). Follow-ups live in [IORQ optimization](iorq-optimization.md) (`GPIOR0` `watch_flag`) and [Memory-wait debugging](../firmware-features/mwait-debugging.md). |
| 4 | [Code size optimization](code-size-optimization.md#ranked-experiments) | **Moderate** | **High certainty (−500 to −1,000+ B flash)** plus a 112-byte smaller `bdos_execute` stack frame (`submit_present` + `cpmfs_set_mtime` pre-screened at −508 B) | Refresh the module ranking after hot-path speed changes, then test refactorings in `cpmfs.c`, `src/cpm.c`, `bdos.c` and `src/cli.c` while protecting hot paths. |
| 5 | [AVR compiler and linker flags](avr-compiler-flags.md#ranked-experiments) | **Low – Low-Moderate** | **Confirmation / incremental** (~85% complete; verifies `-mcall-prologues` + `-mrelax`, tests local `-O2` on changed hot modules and rechecks size flags) | Keep uniform `-Os` during code trials. Re-run `avr_flags.py` once code layout settles and recheck the 58 inlining directives only if the winning flag set changes. |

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
| `016ca8e` | [Benchmarks](disk-io-optimization.md#integrated-benchmarks) left the regular HEX unchanged. Keep the [stock flags](avr-compiler-flags.md#local-optimization-of-the-bus-modules). | 82,314 | 3,867 |
| `a22d0cd` | [Fast seek](disk-io-optimization.md#evaluate-fatfs-fast-seek) cut both copies together by 5.7% on slice 0 and 45.5% on slice 3. The boot menu appeared 0.417 s later. | 83,126 (+812) | 4,103 (+236) |
| `f115218` | [FatFs R0.16 patch 2](../complete/guest-software-and-storage/fatfs-upgrade.md#outcome) retained the maps and file semantics. Both regular copy pairs stayed within 0.4% of the previous times. | 83,260 (+134) | 4,103 (+0) |
| `59975d0` | [IORQ and bus transfers](iorq-optimization.md#outcome) landed Trials 1–4 (`FEAT_TIMER_IRQ=0` default), cutting regular Altair `PIP` by 7.1% and `simh` by 5.7%. | 83,112 (−148) | 4,099 (−4) |
| `8631492` | [External port follow-up](iorq-optimization.md#external-port-follow-up-all-iorq-j4-and-md0) bypassed external PROGMEM tables while keeping `tms_save_reg` out of line, cutting external port dispatch to 5–6 cycles and `MD0:` copies by 0.4–0.5%. | 83,094 (−18) | 4,099 (+0) |
| `7c3f622` | [SPI2X and MCP23S17 streamlining](disk-io-optimization.md#rank-1-and-rank-2-results) restored `10 MHz` SPI (`SPI2X=1`), pipelined SPI buffer loops, inlined CS/SPDR helpers, shadow-skipped unchanged writes and coalesced Port A/B pairs, cutting RomWBW copies by 7.1–10.0%, Altair `PIP` by 12.8% and `bdostest` by 19.0%. | 83,278 (+184) | 4,099 (+0) |
| `4f7bf1d` | [Page transfer loops](disk-io-optimization.md#rank-3-results) replaced dual end/wrap tests with `stop = end + 1` in `DEFINE_MEM_WRITE_PAGE` and `mem_read_page`, cutting 4 cycles/byte (−23.0% 512-byte guest writes, −21.5% to −23.3% 128-byte reads, −4.3% `loadbin`). | 83,266 (−12) | 4,099 (+0) |
| `0e51361` | [Warm-hit record lookup](disk-io-optimization.md#rank-5-results) cached canonical `fn[11]` and `dir_len` in `file_slot_t` with `NOINLINE open_record_slow`, cutting 2,248–2,314 cyc/rec (−11% to −12%), `seqread` by 6.4% and `--apps` by 0.483 s (`record_io` stack −51 B). | 83,546 (+280) | 4,123 (+24) |
| `e469503` | [Floppy fast-seek maps](disk-io-optimization.md#rank-6-results) reused `diskimg.c` CLMT for SIMH/Altair/floppy images and skipped redundant `raw137_seek` calls, cutting `floppy-read` by 35.5%, `floppy-write` by 58.9%, Altair `PIP` by 24.7% and `check_simh` by 15.5%. | 83,682 (+136) | 4,123 (+0) |
| `ed6ad48` | [Debugger optimization](../complete/firmware/debugger-optimization.md#outcome) (`7da7427` + refactor) added low-address/prefix/`IOXINT` fast-miss filtering, `F_CPU`-scaled 200/250 ns clock delays, `fputs`-based `disasm_mem()`, and shared `ALWAYS_INLINE`, cutting `narrow-opfetch` 67.7% (`597 kHz` pure), `narrow-memwr` 72.2% (`810 kHz` pure), and `debug-watch` 36.2%. | 84,232 (+550) | 4,123 (+0) |
| `369e4b8` | [Debugger optimization](../complete/firmware/debugger-optimization.md#outcome) added compile-time `FEAT_DEBUG_SLOW_CPU` (default `0` for 10 MHz CMOS `60/150 ns` delays; `1` for NMOS `200/250 ns`), cutting `narrow-opfetch` 70.8% (`676 kHz` pure) and `narrow-memwr` 76.0% (`967 kHz` pure) vs `e469503`. | 84,226 (−6) | 4,123 (+0) |

Use the [regular copy times](disk-io-optimization.md#current-baseline)
for end-to-end comparisons. The bus and debugger plans give the counts
and timings behind the individual operations.

**Board state.** The `369e4b8` (`FEAT_DEBUG_SLOW_CPU=0`) regular image
(`4a9d1ec0cd44`, 84,226 flash and 4,123 static SRAM bytes) is currently
installed on `/dev/ttyUSB0` and passed both `bench_debug.py`
(`cmos-default-reg.json`) and the live Rev 6 smoke suite
(`20261219-110555-684584199`, `127.682 s`); check or restore the installed
image before unrelated trials. The diagnostic HEX SHA-256 prefix is
`2ab27a276b8f` (97,754 flash and 4,402 static SRAM bytes).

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
The [fast seek](disk-io-optimization/fast-seek.csv) candidate became
the control for the [FatFs comparison](../complete/guest-software-and-storage/fatfs-upgrade/comparison.csv).
Those two tables share the same six board runs at `a22d0cd`.

The [file](disk-io-optimization/diagnostics.csv),
[bus](iorq-optimization/diagnostics.csv) and
[debugger](../complete/firmware/debugger-optimization/diagnostics.csv) tables together cover
71 operations per diagnostic run. Divide the total by the count for
each nonempty batch. Board totals are AVR cycles at 20 MHz. Host totals
are nanoseconds. Average the per-run figures within one build and
platform. A zero count means the operation never ran.

## Original plan

Keep optimizations applicable across board revisions. Use the board
configuration for pin assignments and bank mappings.

Leave FatFs implementation code and the disk adapter unchanged.
The [disk plan](disk-io-optimization.md#original-plan) covers configuration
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
