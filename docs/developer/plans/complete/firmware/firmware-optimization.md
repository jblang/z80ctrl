# Firmware optimization

**Complete · 2026-12-20.** Five plans cut CP/M file copy times on Rev 6 by 15
to 57% from the original firmware (`016ca8e`), for 1,716 more bytes of flash
and 32 fewer of static SRAM. The final stock image uses 84,030 and 3,835 bytes
(`b8e808f05828`). The code is at `2edb69e`. The last flag comparison is at
`75b559f`.

This page covers the results, priorities and methods shared by the series. See
[Measuring size and speed] for current commands. The [full plan] has the
original text.

## Outcome

| Order | Plan | Result |
| ---: | --- | --- |
| 1 | [IORQ and bus transfers][iorq] | `/WAIT` poll loop cut from about 41 AVR cycles to 5–6. Fixed port dispatch, hardware detection and the `survey` command. |
| 2 | [Disk I/O][disk] | FatFs fast seek, 10 MHz SPI, shorter page loops, faster repeated CP/M record lookups and cheaper syncs |
| 3 | [Debugger][debugger] | The narrow-range tests take 70.8% less time on opcode fetches and 76.0% less on memory writes. Watches take 36.3% less. Starting a step takes 25.6% more. |
| 4 | [Code size][size] | 1,856 bytes of flash and 38 of static SRAM recovered. `bdos_execute` stack frame 188 → 76 bytes. |
| 5 | [Compiler and linker flags][flags] | Every tested change rejected. The original flags stay. |

Both ends of this comparison use the same flags.

| Metric | Original | Final | Change |
| --- | ---: | ---: | ---: |
| Flash | 82,314 | 84,030 | +1,716 (+2.08%) |
| Static SRAM | 3,867 | 3,835 | −32 (−0.83%) |
| Selector read / write (cycles) | 132.2 / 137.1† | 69.1 / 73.1 | −47.7% / −46.7% |
| Altair `PIP`, event log (s) | 3.311† | 2.066 | −37.6% |
| Slice 0 K→A copy (s) | 3.4622 | 2.7539 | −20.5% |
| Slice 0 A→K copy (s) | 2.7256 | 2.3133 | −15.1% |
| Slice 3 K→A copy (s) | 4.6131 | 1.9666 | −57.4% |
| Slice 3 A→K copy (s) | 2.1968 | 1.4765‡ | −32.8% |

† Measured at `f115218`, after fast seek and the FatFs upgrade.
‡ Includes one run with a 2.0477 s copy after an SD write stall. The other two
average 1.1909 s (−45.8%).

The Altair row was corrected on 2026-12-23. The original summary reported
−46.4% by comparing the 3.311 s event log time with 1.7731 s from the runner,
which [stopped counting the typed command][timing change] in `db8121c`. The
event logs of the three final runs each give 2.066 s. The RomWBW copy times
exclude typing at both ends.

### Limitations and follow-ups

- SD write stalls of about 0.8 to 2.1 seconds appear now and then in slice 3
  writes and application builds. Every sample is kept.
- [NMOS debugger timing] has not been checked on a physical NMOS CPU.
- [Memory-wait debugging] would extend `mwait` to a wide range.
- The [guest wait] from /IORQ to /BUSACK still needs a logic analyzer.
- A direct change to `iox0_set` and `iox0_clear` could speed up port I/O. The
  [flags plan][flags] explains why `-O2` was the wrong way to get it.

## Original plan

Keep optimizations applicable across board revisions and use the board
configuration for pins and bank mappings. Leave FatFs code and its disk adapter
alone. The [disk plan][disk scope] covers their configuration and build
settings.

Follow these priorities in order:

1. **Preserve correctness.** Keep the same results, side effects and error
   handling for the monitor and guest programs.
2. **Preserve or improve hot path speed.** Judge changes mainly by file
   operations. Use DMA, byte I/O, memory transfers, IORQ dispatch and normal
   execution to explain the results. The debugger matters less.
3. **Reduce compiled size.** Count the whole linked image, including tables,
   initialized data and libraries.
4. **Preserve or improve clarity.** Prefer the simpler code when measurements
   are equivalent.

The order of work followed from these:

- **Byte I/O first.** Altair `PIP` runs the dispatcher 148,784 times per boot
  and copy and varies by less than 5 ms, so it gave a stable baseline.
- **SPI and storage second.** Faster SPI and expander writes help the SD card,
  DMA and debugger alike.
- **Debugger third,** once edits to the shared bus and file code had settled.
- **Code size fourth.** Ranking symbols after the speed work avoided shrinking
  code that was about to change or slowing a tuned loop.
- **Flags last.** Final function sizes and call distances decide what
  relaxation, shared prologues and LTO partitioning save.

### When to spend flash for speed

A measured hot path speedup can justify a modest increase in flash. Allow more
room for changes that speed up debugging. Slow the debugger to save space only
if the firmware is running out of flash.

Before accepting a major increase, weigh the gain against the extra bytes, the
space left and smaller alternatives. Set a budget in bytes first and deduct
each major increase from it. This series never needed one. About 46 KiB remains
free on Rev 6.

## Measurements

### Baseline progression

Deltas are against the row above. The linked plans have the timings.

| Commit | Change | Flash | Static SRAM |
| --- | --- | ---: | ---: |
| `016ca8e` | [Original baseline][integrated] | 82,314 | 3,867 |
| `a22d0cd` | [Fast seek]. Slice 3 copies −45.5%, slice 0 −5.7%, boot menu 0.417 s slower. | 83,126 (+812) | 4,103 (+236) |
| `f115218` | [FatFs R0.16 patch 2]. Copies within 0.4%. | 83,260 (+134) | 4,103 (+0) |
| `59975d0` | [IORQ dispatch and polling][iorq]. Altair `PIP` −7.1%. | 83,112 (−148) | 4,099 (−4) |
| `8631492` | [External ports]. `MD0:` −0.4% to −0.5%. | 83,094 (−18) | 4,099 (+0) |
| `7c3f622` | [10 MHz SPI and expander writes]. Altair `PIP` −12.8%, `bdostest` −19.0%. | 83,278 (+184) | 4,099 (+0) |
| `4f7bf1d` | [Page transfer loops]. Four cycles less per byte. | 83,266 (−12) | 4,099 (+0) |
| `0e51361` | [Repeated record lookup]. 11–12% fewer cycles per record. | 83,546 (+280) | 4,123 (+24) |
| `e469503` | [Floppy fast seek]. Altair `PIP` −24.7%. | 83,682 (+136) | 4,123 (+0) |
| `ed6ad48` | [Debugger filters and delays][debugger], begun in `7da7427` | 84,232 (+550) | 4,123 (+0) |
| `369e4b8` | [CMOS debugger timing by default][debugger] | 84,226 (−6) | 4,123 (+0) |
| `d6fdab0`, phase 2 | [Fixed dispatch and detection][iorq phase 2] | 84,974 (+748) | 3,870 (−253) |
| `d6fdab0`, phase 3 | [Feature flags and J4 detection][iorq phase 3] | 85,822 (+848) | 3,871 (+1) |
| `2cb86d8` | [Fixed image sizes and cheaper syncs][disk milestones] | 85,886 (+64) | 3,873 (+2) |
| `2edb69e` | [Code size][size] | 84,030 (−1,856) | 3,835 (−38) |
| `75b559f` | [Flag comparison][flags] | 84,030 (+0) | 3,835 (+0) |

### Supporting evidence

The CSV files hold measurements and build identities. Use Git to get the source
at any revision.

| Shared record | How to use it |
| --- | --- |
| [Firmware images] | Full HEX SHA-256, flash and static SRAM for regular and diagnostic builds |
| [Run log] | Match diagnostic rows by `run_id`. Select `revision`, `platform` and `series`, ordered by `sample`. Keep standalone checks out of three-run means. |
| [Input checksums] | Look up `fixture_set` to check guest programs, images and test data. |
| [Original integrated results] | Counts, means and ranges from the first host and board batches at `016ca8e` |

- `revision` names the accepted change. `checkout_before_commit` is the Git
  revision the runner recorded. `ka` and `ak` mean K→A and A→K.
- Some labels predate their commit. `d6fdab0-followup` is `2cb86d8`, and
  `2cb86d8-codesize-p3` is `2edb69e`. The final diagnostic runs are filed under
  `2edb69e`.
- The [fast seek][fast seek data] and [FatFs][FatFs data] tables share six
  board runs at `a22d0cd`.
- The [file], [bus] and [debugger][debugger data] tables cover 71 operations
  per diagnostic run. Board totals are AVR cycles at 20 MHz. Host totals are
  nanoseconds.

### Choose and verify a code optimization

Compare one change at a time against the last accepted build with the same
toolchain, flags and features.

1. Run the [matching host tests] and benchmarks. Rank candidates by workload
   time saved, guest command times and linked flash.
2. [Schedule the comparisons](#schedule-the-comparisons) for the affected paths
   and the regular image. Cover all hot paths after a change to shared bus or
   dispatch code.
3. Decide from [repeated measurements](#repeat-and-resume). Reject a
   correctness failure or a repeatable hot path slowdown, unless the [debugger
   exception](#when-to-spend-flash-for-speed) applies. Report flash and static
   SRAM with signed deltas, and peak stack when buffers or call depth change.

### Schedule the comparisons

Save each candidate's ELF, HEX and flags before rebuilding, and record why a
candidate was dropped. With each result record the board, mapper, clocks, HEX
checksum, guest versions, card and benchmark version. `run_board.py --upload`
rebuilds its default target. Flash a separately built image with `avrdude` and
run without `--upload`.

| Stage | What to run | When to move on |
| --- | --- | --- |
| Host and AVR builds | Host tests and benchmarks, linked sizes, changed AVR instructions | Drop incorrect candidates. Keep a promising AVR change even if host timings are flat, since emulator overhead doesn't predict AVR cycles. |
| Diagnostic image | All affected batches on one upload, repeating short operations | Resolve timer wraps, missing samples and wrong results before longer runs. |
| Regular image | Linked size and the [hardware smoke test] | Tests pass, file contents verify and the card is clean. |

Rehearse on the host with the same guests, inputs and checks before booking
board time. Don't count DMA handler time again inside dispatch time. After a
temporary trial, restore the original firmware and verify all of flash against
its [backup][backups].

#### Repeat and resume

- Start with three runs per build. Extend both sets to five if variance could
  change the decision. Keep every sample, count and range.
- Share a baseline only under identical conditions. Reuse a passed result only
  for the same image, workload and setup. Keep diagnostic and regular results
  apart.
- Save each batch before starting the next. After a failure keep the logs, find
  the cause, confirm [cleanup][backups] and restart the smoke test. Leave
  failed runs out of averages.
- Watch peak stack when adding buffers to a diagnostic build. The disk work had
  three failures with no recorded cause: a CP/M 2.2 prompt timeout
  (`20261218-161314`), an AVR reset during `MD0:` on diagnostic firmware
  (`20261218-201612`) and an AVR reset in `zas.com` on `d6fdab0`
  (`20261219-201815`). Later runs passed.

## Verification

AVRDUDE verified `b8e808f05828` on the board at the end of the series. The
final runs all passed, three of each kind:

| Image | Test | Runs on 2026-12-20 |
| --- | --- | --- |
| Regular `b8e808f05828` | Smoke | `040545`, `040753`, `041001` |
| Regular `b8e808f05828` | `--apps` | `041224`, `041436`, `041610` |
| Diagnostic `593e393df2ba` | `--benchmark` | `095159`, `095203`, `095208` |
| Diagnostic `593e393df2ba` | `--timed-smoke` | `095228`, `095444`, `095700` |

[Measuring size and speed]: ../../../measuring-performance.md
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/firmware/firmware-optimization.md
[iorq]: iorq-optimization.md#outcome
[disk]: disk-io-optimization.md#outcome
[debugger]: debugger-optimization.md#outcome
[size]: code-size-optimization.md#outcome
[flags]: avr-compiler-flags.md#outcome
[timing change]: disk-io-optimization.md#timing-change
[NMOS debugger timing]: ../../builds-tests-and-documentation/alternate-hardware-checks.md#nmos-z80-debugger-timing
[Memory-wait debugging]: ../../firmware-features/mwait-debugging.md
[guest wait]: iorq-optimization.md#measuring-guest-wait-times
[disk scope]: disk-io-optimization.md#original-plan
[integrated]: disk-io-optimization.md#integrated-benchmarks
[Fast seek]: disk-io-optimization.md#evaluate-fatfs-fast-seek
[FatFs R0.16 patch 2]:
  ../guest-software-and-storage/fatfs-upgrade.md#outcome
[External ports]:
  iorq-optimization.md#phase-1-linked-sizes-and-rev-6-results-f115218-baseline
[10 MHz SPI and expander writes]:
  disk-io-optimization.md#rank-1-and-rank-2-results
[Page transfer loops]: disk-io-optimization.md#rank-3-results
[Repeated record lookup]: disk-io-optimization.md#rank-5-results
[Floppy fast seek]: disk-io-optimization.md#rank-6-results
[iorq phase 2]:
  iorq-optimization.md#phase-2-fixed-port-dispatch-survey-autodetection-and-gpior0-flags
[iorq phase 3]:
  iorq-optimization.md#phase-3-flag-normalization-j4-autodetection-and-dispatch-codegen
[disk milestones]:
  disk-io-optimization.md#follow-up-milestones-13-results-vs-d6fdab0
[Firmware images]: firmware-optimization/images.csv
[Run log]: firmware-optimization/runs.csv
[Input checksums]: firmware-optimization/fixtures.csv
[Original integrated results]: firmware-optimization/integrated-means.csv
[fast seek data]: disk-io-optimization/fast-seek.csv
[FatFs data]: ../guest-software-and-storage/fatfs-upgrade/comparison.csv
[file]: disk-io-optimization/diagnostics.csv
[bus]: iorq-optimization/diagnostics.csv
[debugger data]: debugger-optimization/diagnostics.csv
[matching host tests]:
  ../../../firmware-architecture.md#handlers-and-matching-tests
[hardware smoke test]: ../../../hardware-validation.md#run-the-checks
[backups]: ../../../hardware-validation.md#backups-and-recovery
