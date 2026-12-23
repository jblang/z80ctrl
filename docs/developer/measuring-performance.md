# Measuring size and speed

This page is for anyone who needs to know what a firmware change costs. Start
by comparing flash and SRAM. If the change affects a frequent path, compare
timings on the host or a board. The later sections cover the individual
benchmarks. To choose the correctness checks for a change, see [Verifying
changes].

Run the commands from the repository root in PlatformIO's Python environment.
The board benchmarks need the [prepared test card].

## Measure flash and SRAM

Keep the review within the change. Look first for redundant code, data
and buffers. Preserve correctness and sequential record speed. Quantify
costs on frequent paths and prefer simple code on uncommon paths.

Choose fresh paths. Run the first command before edits and the second
afterward with the same compiler, flags and features.

```sh
python3 -B docs/review.py size scratch/before
python3 -B docs/review.py size scratch/after --against scratch/before
```

Each new folder contains the linked ELF, HEX and a JSON
record with the checkout, changed paths, AVR compiler, environment flags,
AVR configuration hash, image digest and totals. The comparison rejects
different recorded build settings. Also check platform versions, headers,
project overrides and local patches. A commit plus a list of modified
paths cannot reconstruct a dirty build. Retain the patch or commit.

Report totals and signed byte changes. Flash counts `.text + .data`,
static SRAM counts `.data + .bss`. Measure stack and heap separately
and flag material increases in peak use.
Check large caller frames across guest execution. Confirm actual peak use
with interrupts on the deepest path. Use [linked symbols] to explain
growth, allowing for inlining, shared helpers, literals, alignment and
unassigned bytes. Reconcile the breakdown to the linked total. Test one
candidate at a time and remeasure the combination. Linker relaxation
can change the combined saving.

### Measure flash and static SRAM by module

Run the [size report] with a PlatformIO AVR environment. Add
`--symbols` to see which linked symbols account for each row.

```sh
python3 firmware/scripts/module_sizes.py rev6
```

The tool builds the selected image and a temporary copy with
`-ffat-lto-objects`. It uses the extra object files to match names to
source files only if the two HEX files are identical. All byte counts
come from the original ELF. The totals must match `avr-size`.

The report ranks z80ctrl modules by flash use. It lists FatFs separately
and includes it in the totals. Inlined code counts
with its caller. Names that match several files share a separate row.
Unmatched symbols, padding and other gaps count as unattributed.
Initialized data occupies both flash and SRAM. Static SRAM excludes
the stack and heap.

### Compare AVR compiler and linker options

Run the [flag comparison] from the repository root with PlatformIO on PATH.
Choose a new output directory for each run.

```sh
python3 -B firmware/scripts/avr_flags.py --list
python3 -B firmware/scripts/avr_flags.py --output /tmp/avr-screen
```

Add `--extended` to either command to include alternative LTO partitions,
inlining limits, AVR branch costs, linker section order and individual
optimization passes. Use the default list for the shorter comparison.

The script captures the Rev 6 build commands and replays them with the
packaged toolchain. It checks the stock HEX against PlatformIO before
comparing release builds. Each directory contains the ELF, HEX and
commands for one configuration. Use `results.csv` for signed deltas and
SHA-256 hashes. Skip duplicate images in board tests.

Use `--candidate NAME` once per candidate to limit the comparison.
The script always includes `stock`, which preserves PlatformIO's
per-file optimization levels. Use `Os` to compile every module at
`-Os`. Other named trials start from that uniform setting so that
local optimizations cannot carry over. The `O2-hot` and `O3-hot` builds change
only the compilation of `bus/io.c`, `bus/memory.c`, `bus/z80.c`,
`emulation/dma.c` and `util/disasm.c`. The link still uses `-Os`.

For [board timings], build separate images with `--benchmark`. The size deltas
in that run use the instrumented stock image as their baseline.

```sh
python3 -B firmware/scripts/avr_flags.py --benchmark --output /tmp/avr-timing \
    --candidate strict-x+O2-bus-io \
    --candidate strict-x+no-loop-invariants+O2-bus-io
```

Both builds keep the default LTO partitioning. The size options apply
to compilation and linking. Only `lib/bus/io.c` uses `-O2`. Append
`+O2-bus-z80` to either name to include the debugger loop in
`lib/bus/z80.c`. The rest of the build keeps `-Os`.

## Compare timings

1. State the workload, metric, unit, direction and expected result.
   Fix the board, clock, card, filesystem layout, guest versions and
   initial data. Save image hashes, compiler options and the exact commands.
   Distinguish host elapsed time, guest cycles, AVR cycles and UART time.
2. Repeat the baseline on the same setup. Alternate baseline and candidate
   to expose drift. Separate first allocation, repeated overwrite, close
   and sync. Compare each slice and direction independently. For a client
   and firmware change, hold one fixed while varying the other where
   compatible. Use a RAM disk or fixed buffer to isolate storage costs.
3. Verify bytes and adjacent guards, operation counts, status and cleanup.
   Keep slow samples and failures. Report sample count, median and range
   for each comparable group. Investigate reversals with focused counters
   or a bus trace. Check SD ready waits and sector counts before blaming
   dispatch. Label hypotheses and the next discriminating test.
4. Use the [regular board runner] for end-to-end times. For deeper work
   follow the [diagnostic build and rehearsal] and [record timing] steps.
   Repeat on regular firmware to rule out instrumentation effects.

Pass explicit run directories or `report.json` files from one setup.
Choose a fresh CSV path. Repeat separately for the other build.

```sh
python3 -B docs/review.py reports RUN1 RUN2 RUN3 --csv scratch/samples.csv
```

The command exports raw fields in input order before checking comparability.
It rejects failed or incomplete steps, mixed setups and mismatched timing
keys. Rehearsal accepts the runner's simulated clock and image readback.
It prints seconds per command and totals divided by positive operation
counts for diagnostic counters. Zero counts stay in the CSV. Compare the
recorded counts too. Check firmware identity manually when the runner
only recorded the host revision. Keep original JSON and console logs in
scratch. Review paths and machine-specific data before publishing a CSV.

## Time FGETFREE requests

```sh
Z80CTRL_SUITE=benchmark pio run -e host -t integration
```

The runner checks that `bench micro` cleans up its scratch file when the disk
image is missing and preserves an existing file with the same name. It then
flips one bit in CTRL count read 2,048 and sets an error status in `FGETFREE`
reply 2,048. Both guests must stop at the bad reply and `bench report` must
reject the incomplete batch. The runner then times three fresh batches of 4,096
requests. Each batch must also pass the [port and memory checks] and 4,096
SYSINFO command/count round trips. Each guest must stop on HALT. The runner
checks every operation count and prints the mean and range in nanoseconds per
operation, including the timer overhead. The `timer` row gives the shortest of
64 empty measurements.

The separate loop timing in microseconds per request starts at the
first CTRL write for `FGETFREE` and ends
when the AVR releases /BUSRQ for the last reply. This includes emulation
and guest checks between requests. Loading the program and printing the
result happen outside the interval. Compare runs on the same host.
Run [the same guest on hardware] to check the board separately.

Use this build to [rehearse bus, file and debugger timings] with the two CP/M
slices. The rehearsal needs the staged card and the system disk used by the
board tests.

## Time bus operations

Use a prepared card with the [Z8CTEST benchmarks]. Start with the [host suite].
Rehearse the same commands on the host before installing a diagnostic image.
Run these commands together so the runner still includes `bench`.

```sh
Z80CTRL_SUITE=benchmark pio run -e host -t integration
Z80CTRL_MTOOLS=firmware/.pio/build/host/mtools/mtools \
    python -B firmware/test/run_board.py rehearse --benchmark --repeat 3 \
    --card guest/build/sd-card --cpm2 guest/build/sd-card/SIMH/CPM2.DSK
```

[Build the diagnostic images] and record the HEX checksum. Upload and verify
each image separately. Leave out `--upload` because it rebuilds the regular
firmware.

```sh
python -B firmware/test/run_board.py run --benchmark --repeat 3
```

The runner checks the card marker, base address, clock, disks, shares
and debugger settings. It sends these commands at the root prompt.

```text
bench
/TESTS/Z8CTEST.PRG benchio
/TESTS/Z8CTEST.PRG bench
bench report
```

The first command checks Timer1 against a 512-cycle delay on the AVR.
It times 256 operations per case. The idle port must read FFh. Writes
to the bank register must select the expected data. Memory tests cover
one byte and 128-byte records within a page and across 256-byte,
32 KiB and 64 KiB boundaries, plus 512-byte unaligned guest writes at
4064h and 406Ch. The command checks the data and adjacent
bytes, restores the memory and selects the first window. Loading
the two guests then overwrites guest RAM.

The guests check 4,096 SYSINFO command/count round trips and
4,096 `FGETFREE` calls.
`bench report` stops counting and rejects incomplete or overflowed
batches. It measures dispatch through bus handoff, including any DMA
work. Use a bus trace for the guest's wait time.

Each `BENCH` line gives the unit, operation, count and total. Divide
the total by the count for cycles per operation on hardware or
nanoseconds on the host. Values include timer overhead. The `timer`
row measures an empty interval. Use `benchmark` in `report.json` for
raw values, `command_seconds` for command times including UART traffic
and `benchmark_summary` for means and ranges across successful runs
in this invocation. Use the regular firmware for final [smoke test]
and copy-time comparisons.

## Time debugger operations and sequential records

`--timed-smoke` adds bus, file and debugger timings to the [smoke test] on
diagnostic firmware. It uses the existing guests and disposable card. Rehearse
first with the same host build as the [bus tests].

```sh
Z80CTRL_SUITE=benchmark pio run -e host -t integration
Z80CTRL_MTOOLS=firmware/.pio/build/host/mtools/mtools \
    python -B firmware/test/run_board.py rehearse --timed-smoke --repeat 3 \
    --card guest/build/sd-card --cpm2 guest/build/sd-card/SIMH/CPM2.DSK
```

After verifying the diagnostic image on the board, run the same checks
over UART0. Allow about a minute per repetition.

```sh
python -B firmware/test/run_board.py run --timed-smoke --repeat 3
```

**Bus and file operations.** The runner sends `bench micro` before the
file tests. At base zero with the Z80 stopped, the AVR checks bus
ownership, samples the signals and restores the address. Each bus
row measures 128 operations, eight per iteration. A pair includes
both edges. The request strobes stay inactive during /RD and /WR
pulses. The `data-read` test selects memory for the whole batch.
The `empty` row shows the cost of timing a batch with no bus access.
Check the linked instructions before subtracting overhead. The
compiler can unroll the empty loop differently.

Leave `/TESTS/WORK/Z8TIME.TMP` absent. The command creates this file
exclusively, allocates 8 KiB, then times public FatFs calls. It syncs
each aligned 512-byte write and closes after 64 sequential 128-byte
writes. It also checks both patterns, times 128-byte and 137-byte
reads, checks the size and removes the file. If interrupted, check
for a leftover file before repeating. A separate read-only handle on
`/ROMWBW/HD0.IMG` measures 512-byte reads and 16-block seeks back
and forth at blocks 2,080 and 51,232.

**Debugger.** `bench debug` resets the Z80 and steps through NOPs at
1000h. Start at base zero with address breakpoints and watches disabled.
The command restores the reset vector, scratch memory and debugger
settings. The previous guest cannot resume. The runner checks the
listing at 1091h–10A0h and the final stop, then checks GREET as usual.

| Row | What the time includes | Count |
| --- | --- | ---: |
| `debug-step` | Release the bus, stop at the next opcode and reclaim the bus. | 16 steps |
| `debug-break` | Count eight opcode breakpoint hits per call, including one release and reclaim per call. | 128 hits |
| `debug-watch` | Obtain the bus and format and queue one disassembly line. Timing ends before waiting for the UART to drain. | 16 listings |

**Standalone BDOS.** The runner wraps BDOSTEST in `bench bdos` and
`bench report`. The five `bdos-` rows cover open, close, first and
next search combined, sequential read and sequential write. They
include unsuccessful calls and EOF probes. Check `command_seconds`
for the entire suite, which also exercises other BDOS functions.

**Altair floppy.** The runner sends `bench floppy` before the first
SIMH boot and `bench report` after leaving CP/M. The `floppy-` rows
count data reads, data writes and status or control accesses through
the copy. They include any disk work performed during dispatch.
Use the separate PIP command time for the copy alone. The runner
remounts the second disk and checks the result outside the interval.

**Sequential transfers.** The runner starts `bench records` before
booting each CP/M slice and uses `bench report` after returning to the
monitor. Each slice must complete 130 sequential reads from `DATA.BIN`
and 130 writes to the PIP destination. PIP writes under a temporary
extension before renaming the file. The count excludes marker reads,
EOF probes and close. The runner verifies the final contents of both
files after close. A failed verification or cleanup excludes the run
from the averages.

Use `slice-0-dma-read`, `slice-0-dma-write` and the corresponding
`slice-3` rows in `report.json`. Each interval covers IORQ dispatch
through the DMA handoff, including the record identification check.
The `ka-` and `ak-` rows under each slice measure local disk activity
during K to A and A to K respectively. After the marker read, three
carriage returns delimit the two commands. Block reads and writes
include positioning and sync. The `back`, `forward` and `sync` rows
measure those calls separately within the block totals. Count them
only once.

**Interpreting results.** For each timed row, `benchmark_summary`
records the count range and the mean and range of the per-run totals.
The `per_operation` statistics average each run's total divided by its
count. Runs with no calls contribute only to the totals. Timer1 uses
a divide-by-64 clock for the file and floppy tests. Before each batch
the firmware forces a wrap and checks that the overflow
interrupt counts it. At 20 MHz a single request can span nearly
53.5 seconds. An unserviced overflow, a saturated counter or a total
that exceeds 32 bits invalidates the batch. The reported totals are
CPU cycles. Use `copies` for complete PIP times, including guest work
and close.

## Check raw HDSK transfers

Use a prepared test card and stock Rev 6 firmware. The board must run at 10 MHz
with I/O wait coverage from 00h to FFh. Leave `/SIMHTST` free and use the
prepared card’s standard files. Run the direct drive tests and benchmark from
the repository root.

```sh
pio run -e host -t z80asm
python -B firmware/test/run_disk_bench.py run
```

To rehearse first, build the host integration runner and use the extracted card
contents and CP/M 2.2 reference disk as for the normal [rehearsal].

```sh
pio run -e host -t integration
python -B firmware/test/run_disk_bench.py rehearse \
    --card guest/build/sd-card --cpm2 guest/build/sd-card/SIMH/CPM2.DSK
```

The runner creates two disposable 8 MiB raw images, one read-only, a
1 KiB raw image and a copy of the test floppy. The guest checks mount
discovery, geometry, read/write round trips, the last block,
invalid requests, write protection and HDSK reset behavior. After the
benchmark, the runner unmounts the images, reads back the data from the
files and removes the fixtures.

Each timed row transfers 64 KiB using 128 HDSK sectors of 512 bytes or
512 HDSK records of 128 bytes by default. The nonsequential rows visit
the same 512-byte groups with a stride of 73 modulo 128. Each AltairZ80
HDSK group uses four physical sectors. Use `--romwbw` to select
RomWBW's 512-byte sectors and 256 sectors per track. This also tests
small raw images and rejects requests past their actual file length.

The FEh elapsed timer measures guest execution and disk I/O, including the cost
of marking or checking each 128-byte record with its block number. After
timing, the guest verifies writes and repeats reads through HDSK. It clears the
read buffer before each verification and compares every byte. The `benchmark`
rows in `report.json` give elapsed milliseconds and bytes per second. Use
hardware results for throughput comparisons.

[linked symbols]: #measure-flash-and-static-sram-by-module
[size report]: ../../firmware/scripts/module_sizes.py
[regular board runner]: hardware-validation.md#run-the-checks
[diagnostic build and rehearsal]: #time-bus-operations
[record timing]: #time-debugger-operations-and-sequential-records
[the same guest on hardware]: guest-tests.md#benchmark-sys_info
[smoke test]: hardware-validation.md#smoke-test
[Verifying changes]: verifying-changes.md
[prepared test card]: hardware-validation.md#prepare-the-card
[flag comparison]: ../../firmware/scripts/avr_flags.py
[board timings]: #time-bus-operations
[port and memory checks]: #time-bus-operations
[rehearse bus, file and debugger timings]:
  #time-debugger-operations-and-sequential-records
[Z8CTEST benchmarks]: guest-tests.md#benchmark-sys_info
[host suite]: #time-fgetfree-requests
[Build the diagnostic images]: #compare-avr-compiler-and-linker-options
[bus tests]: #time-bus-operations
[rehearsal]: hardware-validation.md#rehearse-without-hardware
