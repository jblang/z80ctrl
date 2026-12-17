# Firmware optimization

**Open · 2026-12-17.** Keep the accepted fast seek maps, FatFs R0.16
patch 2 and uniform `-Os` at `f115218`. The first compiler and inlining
reviews are complete. This page keeps the shared priorities, baseline
and test procedure. Record each trial in its own plan.

**Next.** Add the [512-byte guest write benchmark](disk-io-optimization.md#isolate-the-512-byte-guest-write)
before changing the RomWBW block transfer loop. Rehearse on the host,
then measure cycles on the board. Keep building maps at mount. Startup
time is acceptable and copies run far more often.

## Work order

Each plan ranks its proposed experiments by likely benefit relative to
the work needed to implement and verify them. Start with the first
experiment in the relevant plan. Use the [same comparison procedure](#schedule-the-comparisons)
throughout and record shared results once.

| Plan | Decision or next question |
| --- | --- |
| [Disk I/O optimization](disk-io-optimization.md#ranked-experiments) | Start with RomWBW block DMA, then standalone BDOS on FAT, CP/NET and Altair. |
| [IORQ and bus transfers](iorq-optimization.md#ranked-experiments) | Count bank writes reaching the dispatcher. Check short transfers, DMA and the normal run loop against guest timings. |
| [Debugger optimization](debugger-optimization.md#ranked-experiments) | After file and bus work, isolate breakpoint checks, watch reads and listing output. Hardware memory waits are a separate proposal. |
| [Code size optimization](code-size-optimization.md#ranked-experiments) | Refresh the linked module ranking. Test savings in CP/M services and the monitor while protecting the measured hot paths. |
| [AVR compiler and linker flags](avr-compiler-flags.md#ranked-experiments) | Keep the current settings during code trials. Repeat the screen on the final code and recheck explicit inlining after flag changes. |

## Current baseline

| Commit | Decision | Regular flash | Static SRAM |
| --- | --- | ---: | ---: |
| `016ca8e` | [Benchmarks](disk-io-optimization.md#integrated-benchmarks) left the regular HEX unchanged. Keep the [stock flags](avr-compiler-flags.md#local-optimization-of-the-bus-modules). | 82,314 | 3,867 |
| `a22d0cd` | [Fast seek](disk-io-optimization.md#evaluate-fatfs-fast-seek) cut both copies together by 5.7% on slice 0 and 45.5% on slice 3. The boot menu appeared 0.417 s later. | 83,126 (+812) | 4,103 (+236) |
| `f115218` | [FatFs R0.16 patch 2](../complete/guest-software-and-storage/fatfs-upgrade.md#outcome) retained the maps and file semantics. Both regular copy pairs stayed within 0.4% of the previous times. | 83,260 (+134) | 4,103 (+0) |

Use the [regular copy times](disk-io-optimization.md#current-baseline)
for end-to-end comparisons. The bus and debugger plans give the counts
and timings behind the individual operations.

**Board state.** All seven FatFs validation runs passed cleanup. The board was restored
to its original firmware and all 131,072 bytes verified. Check the
installed image before timing. The tested regular and diagnostic HEX
SHA-256 prefixes were `4ce8bc49d0f2` and `3ff0defed5d2`. The diagnostic
build used 96,510 flash bytes and 4,286 static SRAM bytes.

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
[debugger](debugger-optimization/diagnostics.csv) tables together cover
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

Start with the [disk experiments](disk-io-optimization.md#ranked-experiments).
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

### Repeat and resume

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
runs in a representative workload, such as a 130-record PIP copy or a
GREET debug session. Use the counts and time per call to estimate where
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
