# Firmware optimization

**Open · 2026-12-16.** The [default AVR build](../../../firmware/avr.ini)
from a clean checkout at `cee9f25` used **82,314 bytes of flash** and
**3,867 bytes of static SRAM** with AVR GCC 7.3.0, `-Os` and link-time
optimization (LTO). The earlier totals at `4e01bf1` were 81,496 and
3,863 bytes respectively.

**Next.** Time a batch of `SYS_INFO` requests on the host and report
module sizes for the stock AVR image. Check the measurement setup before
collecting the full baseline. Compare AVR flags before optimizing the
code and again on the final revision.

## Original plan

Keep optimizations applicable across board revisions. Use the board
configuration for pin assignments and bank mappings. Follow these
priorities in order.

1. **Preserve correctness.** Keep the same results, side effects and error
   handling for the monitor and guest programs.
2. **Preserve or improve hot-path performance.** Focus on I/O and memory
   transfers, IORQ dispatch and DMA requests, including sequential record I/O.
   Keep stepping, breakpoint checks and watches at least as fast.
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

## Establish the benchmarks

### Run the benchmarks on the host first

Start with a fixed batch of `SYS_INFO` requests on the
[host build](../host-integration.md#how-the-host-runs-a-guest). This
exercises IORQ dispatch, bus handoff and a DMA reply without disk access.
Check the request count and [reply fields](../../../guest/z8ctest.asm).
Give the result checker a bad reply and confirm that it rejects the batch.

Run each workload on the host before taking it to the board. Use the same
guests, inputs and result checks on both. The [card setup](../hardware-validation.md#test-files)
copies only the listed programs. Include any new benchmark guest in both
setups and leave the prepared card in place between firmware builds.
Run the [board rehearsal](../hardware-validation.md#rehearse-without-hardware)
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

### Report linked size by module

Add a host tool that groups [linked symbols](complete/disassembler-size.md#measurement-method)
by source file and sorts the modules by flash use. Show flash and static
SRAM bytes per module. LTO can inline a helper into another module. Count
those instructions with the caller and list shared or unattributed bytes
separately. If source attribution needs debug information, verify that
the resulting HEX file matches the stock build.

Check the sums against `avr-size` on the same ELF. At `cee9f25`,
flash was 81,930 bytes of `.text` plus 384 of `.data`. Static SRAM was
384 bytes of `.data` plus 3,483 of `.bss`, excluding stack and heap.

### Time hot-path operations on hardware

Build the diagnostic firmware before the board session. The optional
[`bench` command](../../../firmware/src/benchmark.c) uses a [retired timer
API](loose-ends.md#two-proposed-build-options), disables interrupts during
file I/O and expects `/cpm2.dsk`. When adapting it, update the timer,
keep the [SD timeout interrupt](../../../firmware/lib/peripherals/mmc.c)
running and use `/TESTS/WORK/DATA.BIN` for file reads. Check the result
and byte count before accepting a timing.

Check timer calibration and capture the bus signals for `SYS_INFO` first.
Run the full baseline on hardware. Group the monitor tests that need the
AVR to own the bus, then run guest I/O, DMA and debugger tests. Restore
the bank, port and debugger state after each batch.

| Path | What to time | Check the result |
| --- | --- | --- |
| AVR port I/O | Enable the data bus pull-ups before timing `io_in` on an unused port. Time `io_out` to the configured bank register separately. | Expect FFh on the idle bus and distinct test patterns in the selected banks. |
| Z80 memory | Time single-byte reads and writes. Test 128-byte records within a 256-byte page, across pages and across banks. Include a [banked transfer](../../../firmware/lib/bus/memory.c) across a 64 KiB window boundary. | Compare every byte and check the bytes on either side. |
| IORQ dispatch | Time `iorq_dispatch` through bus release for selector port writes and reads without DMA. | Read back each selector the guest writes. |
| DMA | Time dispatch through bus release for `SYS_INFO` and for sequential record reads and writes. | Check the mailbox reply and compare the records after close and reopen. |
| Debugger | Time stepping, breakpoint checks and opcode watches separately from serial output. | Check the [GREET stops and disassembly](../hardware-validation.md#breakpoints-and-watches). |

For guest I/O and DMA, measure latency separately from time inside the
AVR handlers. Start when the Z80 asserts /IORQ and stop when it regains
the bus (/BUSACK rises). Measuring /WAIT alone misses the
[DMA transfer](../firmware-architecture.md#from-a-port-write-to-a-dma-reply)
because /BUSRQ releases /WAIT before the AVR takes the bus.

Calibrate the timer against a known cycle count. Measure loop and timer
overhead, account for counter wrap and print results after each batch.
Keep the board, clocks, disposable SD card and inputs fixed. Report the
operation count and AVR cycles per operation. For transfers, also report
bytes per second.

## Schedule the comparisons

List each candidate, its baseline, the change under test and the affected
workloads. Build and screen the candidates before the board session. Save
each build's ELF, HEX and flags before the next build overwrites them.
Record why a candidate was dropped so the next session can skip it.

Record the build target, board revision, memory mapper, clocks, installed
HEX checksum, guest versions, card marker and benchmark version with each
result. Compare timings only within the same setup.

The [board runner](../../../firmware/test/run_board.py) rebuilds its
default target with `--upload`. For a separately built image, verify
the upload and run the checks without that option.

| Stage | What to run | When to move on |
| --- | --- | --- |
| Host and AVR builds | Run the relevant host tests and benchmarks. Compare linked sizes and inspect changed AVR instructions. | Drop incorrect candidates. Keep promising AVR changes even if host timings are flat. |
| Diagnostic image | With one upload, run all affected batches and check their outputs. Repeat short operations within each batch. | Resolve timer wrap, missing samples or wrong results before longer runs. |
| Uninstrumented image | Measure linked size and run the [hardware smoke test](../hardware-validation.md#run-the-checks). | Require a pass, verified file contents and successful cleanup. |

The smoke test already times the [130-record PIP copies](../hardware-validation.md#time-a-cpm-file-copy)
through final close and verifies both returned files byte for byte. Use
`copies` in `report.json` for each OS and direction. The runner's
`--repeat` repeats the entire smoke test. Based on the [previous runs](complete/README.md#builds-tests-and-documentation)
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
  On failure, keep the logs, diagnose the cause and [confirm cleanup](../hardware-validation.md#backups-and-recovery).
  Resume with the affected batch. Exclude failed runs from averages.
  Restart an interrupted smoke test from the beginning.

## AVR compiler and linker settings

Before optimizing the code, compare two builds of the same revision. The
[stock build](../../../firmware/avr.ini) enables shared call prologues
(`-mcall-prologues`) and relaxation (`-mrelax` and `-Wl,--relax`). Remove
all three flags for the second build. Keep the toolchain, features and
other flags fixed.

Compare linked flash and static SRAM. Repeat the [disassembler size
comparison](complete/disassembler-size.md#measurement-method) for each
configuration to see how much of the decoder saving remains.

The AVR flags have no effect on the host executable. Reuse the host run
and the stock hardware baseline for the first comparison. Run the full
set of benchmarks and board checks for the other configuration on the
same board, card and clock. Follow the [same schedule](#schedule-the-comparisons)
for the final comparison.

Keep the original stock results for the final comparison. After reviewing
inlining, record which settings best meet the [priorities](#original-plan)
and why. Use the selected settings for all code-level experiments.

On an earlier 101,316-byte baseline, linker relaxation saved 854 flash bytes,
shared call prologues saved 5,484 and the combined link saved 6,442. On
the 92,472-byte shared BDOS build, the combined link used 87,364 flash
bytes (−5,108) with static SRAM at 3,949 bytes in both builds.

### Recheck inlining after flag changes

Whenever AVR optimization flags change, first measure the new build with
the existing directives to isolate the effect of the flags. Then hold the
new flags fixed and compare each explicit `inline`, `always_inline` and
`noinline` with GCC's default choice for that function. Include macros
such as `DISASM_INLINE`, `NOINLINE` and `MEMSTREAM_NOINLINE`. Preserve
linkage and unrelated attributes such as `noclone`.

Test one directive at a time against the same baseline for that flag set.
Group identical HEX files before scheduling board time. For different
images, inspect the [function and its callers](complete/disassembler-size.md#disassembler-inlining)
even when the byte counts match.

Use the [code optimization checks](#choose-and-verify-a-code-optimization)
for promising changes. Record which directives still help and verify the
combined result since inlining decisions can interact.

## Choose and verify a code optimization

Compare one code change at a time against the last accepted build. Record
the revision and local changes. Keep the toolchain, flags and features
fixed across each pair of builds.

1. Run the [matching host tests](../firmware-build.md#handlers-and-matching-tests)
   and benchmarks. Rank candidates by likely time saved across the workload,
   guest latency and linked flash savings. Look for redundant code, tables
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

### Review large local buffers

Look for functions where a large local array makes AVR-GCC repeatedly
adjust the frame pointer to reach small variables. Try allocating the
array on the caller's stack and passing it to a `NOINLINE` helper, as in
[`zm_receive`](../../../firmware/lib/util/zmodem.c). In isolation, this change
across the four X/YMODEM and ZMODEM transfer paths reduced flash from
84,462 to 83,664 bytes (−798) against `036ba28`. Static SRAM stayed at
3,869 bytes (+0).

Check the generated instructions and measure each candidate with the
same toolchain, flags and features. Compare flash, static SRAM and peak
stack use including the extra call. Time frequent operations such as
sequential record I/O before keeping a change.

## Recheck the AVR settings on the final code

Once the code changes are complete, repeat the [compiler and linker
comparison](#avr-compiler-and-linker-settings) on the final revision.
The new code layout can affect how many calls the linker can shorten
and how much shared prologues save. If the flags change, [recheck
inlining](#recheck-inlining-after-flag-changes) before recording the
final choice and why. Check all hot paths and the full smoke test on
the chosen build, filling any gaps in the recorded results.

Compare the starting and final code with the same flags to isolate the
effect of the code changes. Then report the overall change in flash,
static SRAM and average hardware timings from the original stock build
to the final build with the chosen settings.
