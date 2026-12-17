# Firmware optimization

**Open · 2026-12-17.** Keep [FatFs fast seek](#evaluate-fatfs-fast-seek)
for RomWBW hard disk images. It cut the mean time for two PIP copies
by 45.5% on slice 3 and 5.7% on slice 0 on regular firmware.
The boot menu appeared 0.417 s later on both slices. The
cost was 812 bytes of flash and 236 bytes of static SRAM. The
[compiler comparison](#local-optimization-of-the-bus-modules)
found no clear whole-copy improvement. Keep stock compiler flags.

**Next.** Check the cost of mapping multiple images at discovery,
especially for unused drives and files with more than two extents.
Compare building a map on the first block request with building it
at mount. Include time to the first CP/M prompt and through both
copies. Keep sync after every block write. Then profile a longer
standalone BDOS transfer.

**Handoff.** The benchmark infrastructure is committed at `016ca8e`.
Use the maps from `a22d0cd` with [FatFs R0.16 patch 2](complete/fatfs-upgrade.md#hardware-timings)
as the new baseline. The upgrade added 134 flash bytes and left static
SRAM unchanged. Regular firmware now uses 83,260 flash bytes and
4,103 static SRAM bytes. The local
`firmware-optimization-handoff-20261217-fatfs.zip` contains the source
changes and measurements. Read `HANDOFF.md` and see `fatfs/` for the
upgrade, `fastseek/` for the map comparison and `integrated/` for the
[stock diagnostics](#integrated-benchmarks). The earlier full traces
and build artifacts are in `firmware-optimization-20261216.zip`.
Both archives are ignored by Git.

## Original plan

Keep optimizations applicable across board revisions. Use the board
configuration for pin assignments and bank mappings.

**Leave FatFs implementation code and the disk adapter unchanged.**
Evaluate [configuration options](../../../firmware/lib/fatfs/ffconf.h)
and targeted compiler or linker settings when they could save substantial
file operation time for the bytes spent. Measure the public calls from
z80ctrl and compare complete workloads, linked flash, static SRAM and
peak memory use. Preserve all required features and sequential I/O speed.
The [FatFs upgrade](complete/fatfs-upgrade.md) was tested separately.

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

## File operation priorities

Rank changes by time saved across a verified workload. Give frequent
operations their full weight. Use mean elapsed time and throughput on
regular firmware for the decision. Use diagnostics to locate the cost.
Keep these workloads separate and work through them in order.

1. **RomWBW disk images.** Measure 512-byte reads and writes by unit
   and block number, including positioning and write sync. Compare
   sequential transfers with repeated directory access on both slices.
2. **Standalone BDOS on FAT.** Time opens, searches, sequential reads
   and writes, and close. Check file contents and the guest FCB after
   transfers. Start with [BDOSTEST](../guest-tests.md#bdostest--fat-backed-bdos-calls).
3. **CP/NET.** Measure the exported drive separately from the local
   disk image in each [PIP copy](../hardware-validation.md#time-a-cpm-file-copy).
   Check the complete transfer in both directions after close.
4. **Altair disk operations.** Measure sector selection, byte transfers
   and flushes with the two [SIMH images](../hardware-validation.md#simh-floppy-disks).
   Reopen the second image and check the copied file.

Use normal execution and byte I/O as regression checks alongside DMA.
Keep the existing debugger checks. Defer debugger tuning until the
file workloads have been addressed.

### Stock workload timings

Use regular firmware `cbeb0bb5e55d` for whole-command comparisons.
Three [smoke tests](#local-optimization-of-the-bus-modules) on the
board passed readback and cleanup. The runner recorded PIP times
in `report.json`. For the other commands, subtract the send timestamp
in `events.log` from the timestamp of the next prompt. The numbers
below are mean seconds per command, including guest and UART work.

| Command interval | Slice 0 | Slice 3 |
| --- | ---: | ---: |
| `romwbw` to boot menu | 2.320 | 2.320 |
| Slice selection to first CP/M prompt | 1.590 | 3.026 |
| PIP from K to A | 3.462 | 4.613 |
| PIP from A to K | 2.726 | 2.197 |

BDOSTEST averaged 0.619 s. The Altair PIP copy averaged 3.308 s.
The same Altair command took 4.484 s with dispatch timing enabled.
Use the diagnostic runs to locate costs and regular builds to judge
speedups.

For fast seek, include startup in the comparison so that moving work
to image discovery cannot hide a slowdown. Measure map construction
in the candidate. The stock build has no map. If testing repeated
copies on a single mount or a different image layout, run that same
sequence on stock first. Before tuning standalone BDOS throughput,
add a longer sequential workload with verified contents after close.

### Integrated benchmarks

The [timed smoke test](../hardware-validation.md#time-debugger-operations-and-sequential-records)
now collects 71 rows in one diagnostic build. Three host rehearsals
and three board runs passed with all 12 copies per platform, readback
and cleanup. See `integrated/means.csv` in the handoff for the counts,
ranges and means. Use regular firmware for final speed comparisons.

At `7e0fc5d` with the benchmark changes, diagnostic image `a09707dcb127`
used 95,554 flash bytes (+13,240) and 4,050 static SRAM bytes (+183).
The file test adds a 694-byte stack frame before saved registers and
nested calls. The regular HEX still matched `cbeb0bb5e55d` at 82,314
flash and 3,867 static SRAM bytes (+0 each).

**RomWBW and CP/NET.** Board means below are milliseconds per copy.
The local block totals include positioning and sync. The CP/NET column
counts 130 successful sequential requests on K, excluding open, EOF
and close. Guest execution and other requests also contribute to the
whole copy.

| Slice, copy | Whole copy | Local blocks | Backward seeks | Share of copy | Sync | CP/NET records |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0, K to A | 3,481.5 | 1,281.9 | 104.2 | 3.0% | 301.9 | 180.7 |
| 0, A to K | 2,741.7 | 796.6 | 56.4 | 2.1% | 0.0 | 218.2 |
| 3, K to A | 4,637.9 | 2,938.6 | 2,168.4 | 46.8% | 303.5 | 182.7 |
| 3, A to K | 2,243.3 | 1,068.3 | 813.3 | 36.3% | 0.0 | 232.1 |

The integrated results confirm that backward seeks on slice 3 offer
the largest measured opportunity. On slice 0, sync took longer than
all backward seeks combined during K to A. Keep per-write durability
and compare against the [original copy times](#local-optimization-of-the-bus-modules).

**Standalone BDOS on FAT.** BDOSTEST averaged 618.3 ms including
guest execution and console output. Each row measures dispatch through
handoff, including failed calls and EOF. The guest makes few sequential
requests. Use a larger sequential transfer before estimating a sustained
rate.

| Operation | Calls | Total ms | ms per call |
| --- | ---: | ---: | ---: |
| Open | 12 | 100.09 | 8.34 |
| Close | 10 | 41.98 | 4.20 |
| Search | 10 | 34.52 | 3.45 |
| Read | 3 | 3.79 | 1.26 |
| Write | 2 | 17.18 | 8.59 |

**Altair floppy.** The first boot through the copy included
68,089 data reads (3,074.6 ms), 552 data writes
(16.7 ms) and 80,143 control or status accesses
(618.8 ms). These are aggregate dispatch times including any
disk work. They do not isolate flush latency. PIP alone averaged
4.484 s. The second boot verified the copy after remount.

**Bus and FatFs calls.** The byte-wide /BUSRQ probe now averages
2.57 cycles per masked read including the loop and timer, the same
as /BUSACK. Direct low address and data reads averaged
1.57 cycles, full address reads 212.57 and full writes 221.58.
The compiler unrolled the empty loop differently. Keep these raw
values separate from the [earlier timings](#bus-signal-timings).
Backward seeks over 16 blocks averaged 10.89 and 222.44 ms
on slices 0 and 3. Aligned reads averaged 1.93 ms on both.
The difference between these isolated tests comes from positioning.

### RomWBW host profile

At `7e0fc5d` with the benchmark changes, three temporary host traces
of the smoke test gave identical counts below. Count from the PIP
command through the returning prompt, including loading PIP. Count
completed block requests at DMA handoff and 512-byte sectors at the
host image stream. Mark the interval around `f_lseek` in
[`prepare_block_io`](../../../firmware/lib/emulation/diskimg.c) to
identify the subset of reads needed for positioning.

| Slice, copy | Block reads | Block writes | Seeks | Sectors read during seeks | Total sectors read |
| --- | ---: | ---: | ---: | ---: | ---: |
| 0, K to A | 240 | 37 | 20 | 92 | 423 |
| 0, A to K | 221 | 0 | 12 | 50 | 319 |
| 3, K to A | 114 | 37 | 12 | 831 | 1,036 |
| 3, A to K | 77 | 0 | 5 | 314 | 451 |

On slice 3, the first copy returned repeatedly to blocks 51,232
and 51,234. Eight backward seeks accounted for 808 of the 831 reads
during seeks. The return copy had three such seeks. On slice 0,
backward seeks took at most five sector reads each. The host image
layout can differ from the SD card. These counts identify where to
measure on hardware. They do not establish the fraction of elapsed
time spent seeking.

All three host traces had the same sequence of block requests.
During K to A on slice 3, PIP read blocks 51,232 through 51,245
six times in full. It wrote block 51,246 four times. The return copy
read the full range once. See `integrated/est-ranges.txt` in the
handoff for the request order.

A cache hit on the first block alone would usually move the backward
seek to the second block. Holding the whole range uncompressed would
require 7,168 bytes before bookkeeping. A write to the adjacent block
can still force a seek. Evaluate changes by the seeks they eliminate
across both reads and writes. Preserve the on-disk layout and work
with fragmented images.

### Evaluate FatFs fast seek

At `016ca8e`, stock disabled `FF_USE_FASTSEEK`. The option adds a
pointer to every `FIL`. FatFs clears the pointer on open. The
[disk image handler](../../../firmware/lib/emulation/diskimg.c) supplies a
cluster map in `FIL.cltbl` and calls `f_lseek` with `CREATE_LINKMAP`
on each fixed-size hard disk mount. This walks the cluster chain once.
Ordinary files and floppy images retain normal seeks. Only the
[configuration](../../../firmware/lib/fatfs/ffconf.h) changed in FatFs.

| Regular build | Flash bytes | Δ | Static SRAM bytes | Δ |
| --- | ---: | ---: | ---: | ---: |
| Stock `cbeb0bb5e55d` | 82,314 | 0 | 3,867 | 0 |
| Option alone `a1d3790a5771` | 83,018 | +704 | 3,911 | +44 |
| Option and maps `93d4c8909706` | 83,126 | +812 | 4,103 | +236 |

Each of eight slots reserves 24 bytes for two extent pairs, the length
and a terminator. With three or more extents, map construction still
walks the chain. The caller detaches the undersized map and uses
ordinary seeks. Other failures abort the mount. The linked `f_lseek`
local frame grew from 6 to 14 bytes. The mount frame stayed at 5 bytes.
These figures exclude saved registers and nested calls. With RomWBW
disabled, both HEX files matched at 80,908 flash and 3,803 static
SRAM bytes.

**Host.** Three traced runs used one extent and read 197 sectors to
build the map per discovery (mean 0.358 ms). The [stock request
counts](#romwbw-host-profile) and seek counts held. The 20, 12, 12
and 5 seeks during the four copies each required zero sector reads.
Stock had read 92, 50, 831 and 314 sectors respectively. Host copy
times showed no clear gain. Three more rehearsals per regular build
repeated both copies on the same mount and verified both returned
files for each slice.

An additional host test interleaved allocations on a FAT12 image.
It wrote and reread six blocks in reverse order across a remount for
one, two and three extents. The first two used maps and the third
fell back. Mock tests covered independent drives, read-only images,
fallback, remount and a map read error.

A FAT32 host test mounted three 51,380,224-byte images at once.
Each used four sectors per cluster. The images had one, two and
three extents respectively. Discovery read 197 sectors per image
to build the maps, including the image that fell back. Reading
blocks 51,232 and 51,230 took two sector reads on each mapped
image and 204 on the third. Writes to three positions in each
image survived rediscovery. An unused image still incurs the
entire scan during discovery.

**Hardware.** Three regular runs per build passed all copies,
readback and cleanup on the prepared card. Times are arithmetic
means in seconds. The prompt and session intervals start with
`romwbw`. They include the runner's 0.2 s menu delay. A session
ends when the second PIP command returns, before deleting the
local copy. PIP timings start when the runner sends Enter.

| Interval | Stock slice 0 | Mapped slice 0 | Stock slice 3 | Mapped slice 3 |
| --- | ---: | ---: | ---: | ---: |
| Boot menu | 2.320 | 2.737 | 2.320 | 2.737 |
| First CP/M prompt | 4.110 | 4.465 | 5.546 | 4.603 |
| K to A | 3.462 | 3.256 | 4.613 | 2.363 |
| A to K | 2.726 | 2.578 | 2.197 | 1.351 |
| Both copies | 6.188 | 5.834 | 6.810 | 3.714 |
| Session | 14.185 | 14.011 | 16.053 | 10.904 |

Slice 3 (CP/M 3) reached the first prompt 0.943 s sooner despite the
menu delay. K to A took 48.8% less time and A to K took 38.5% less.
The session took 32.1% less time. Across three runs, the two copies
together took 3.692–3.745 s with the map and 6.786–6.842 s on stock.

Slice 0 (CP/M 2.2) reached the first prompt 0.354 s later. K to A
took 5.9% less time and A to K took 5.4% less. Together the copies
roughly covered the prompt delay. They took 5.823–5.857 s with the
map and 6.181–6.195 s on stock. Including setup commands, the session
saved 0.174 s (1.2%). The menu interval includes ROM loading and
guest startup, so its change only estimates the extra discovery cost.
BDOSTEST averaged 0.605 s and Altair PIP 3.313 s against 0.619 and
3.308 s. Their ranges overlapped.

**Seek timing.** Three additional board runs of diagnostic image
`b4cdb55b65f7` passed with the same seek counts as stock. On slice 3,
eight backward seeks into A averaged 0.486 ms combined, down from
2,168.4 ms. The three on the return took 0.182 ms, down from
813.3 ms. On slice 0, the corresponding totals dropped from 104.2
to 0.759 ms and from 56.4 to 0.274 ms. The diagnostic image used
96,376 flash and 4,286 static SRAM bytes (+822 and +236 against
stock diagnostics). See `fastseek/comparison.csv` for every sample.

**Decision.** Keep the two-extent map and build it at mount. The
slice 3 gains justify the extra flash and SRAM. Preserve sync after
each block write. The board tests used one prepared image. Test
deferring map creation separately with multiple images. The original
board firmware was restored and all 131,072 flash bytes verified.

### RomWBW block timing

A temporary diagnostic build at `7e0fc5d` used the stock flags and
the [extended record timer](../hardware-validation.md#time-debugger-operations-and-sequential-records).
After the marker read, the next two carriage returns on ACIA0 start
the PIP copies. The third ends the measurement. Count block requests
through bus handoff. Time forward and backward seeks in `prepare_block_io`
and sync in `diskimg_write_block` within those requests. Print the
totals after leaving the guest.

Three host rehearsals matched the independent request and seek counts.
On slice 3, seeks averaged 2.16 and 0.81 ms per copy, about 62% and
58% of the host time inside block requests. On slice 0, the means
were 0.24 and 0.14 ms, about 9% and 7%. These percentages exclude
guest execution and CP/NET requests.

On the board, the temporary image `e4d6fb0e42d6` used 88,008 flash
bytes (+5,694) and 3,979 static SRAM bytes (+112) against regular
stock. All three runs passed with the same counts as the host, file
readback and cleanup. These are mean milliseconds per copy. Block
reads and writes include the seeks and syncs shown separately.

| Slice, copy | Whole copy | Block reads | Block writes | Backward seeks | Forward seeks | Sync |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0, K to A | 3,483.7 | 851.1 | 430.3 | 104.2 | 89.9 | 302.0 |
| 0, A to K | 2,764.6 | 796.3 | 0 | 56.4 | 86.0 | 0 |
| 3, K to A | 4,646.9 | 2,498.7 | 447.1 | 2,168.6 | 61.2 | 310.9 |
| 3, A to K | 2,212.1 | 1,068.4 | 0 | 813.4 | 29.5 | 0 |

**Backward seeks on slice 3 took 271 ms each.** They accounted for
46.7% of the copy into A and 36.8% of the return copy. On slice 0,
they accounted for 3.0% and 2.0%. Use these figures to prioritize
experiments. They do not predict how much time can be recovered.

Keep per-write sync, error recovery, media changes and shared access
correct. Check the same files after remount. Compare regular firmware
against the [original copy times](#local-optimization-of-the-bus-modules).

### Individual file and bus operations

Prioritize by frequency times cost. The three host traces agreed on
the following counts. Guest memory reads and writes are from the AVR's
perspective. Each page span requires a high address write. Each
transfer asserts and releases /MREQ once. A short transfer moves at
most 12 bytes.

| Slice, copy | Guest I/O cycles | DMA requests | Transfers | Short | Page spans | Bytes read | Bytes written |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0, K to A | 11,503 | 413 | 1,497 | 957 | 2,051 | 27,148 | 140,372 |
| 0, A to K | 9,363 | 362 | 1,473 | 985 | 2,045 | 24,591 | 114,104 |
| 3, K to A | 10,420 | 287 | 1,124 | 707 | 1,426 | 26,242 | 75,740 |
| 3, A to K | 8,787 | 216 | 1,040 | 694 | 1,324 | 23,484 | 40,229 |

1. Measure RomWBW positioning, aligned 512-byte transfers and sync
   separately. Recheck opens and directory searches with many entries
   when profiling standalone BDOS. Separate 128-byte record transfers
   from close, then repeat through CP/NET. Include 137-byte Altair reads.
2. Measure page selection and /MREQ. Short calls make up 63–67% of
   transfers. Setup costs matter even when copying a single status byte.
3. Measure the low address, data and /WR operations inside
   [page transfers](../../../firmware/lib/bus/memory.c). Block transfers
   account for 62–85% of bytes. Check the linked instructions before
   attributing loop overhead to GPIO.
4. Measure polling and bus handoff separately. The emulator advances
   to the next event and cannot supply an AVR polling frequency.
   Keep full address sampling and debugger work lower in priority.

### Isolated file calls

Three host rehearsals and three board runs of `bench micro` passed
all 36 rows. The temporary image `fcae9d942ebe` used 92,992 flash
bytes (+10,678) and 3,956 static SRAM bytes (+89) against regular
stock. It used a 512-byte local buffer. The stock HEX stayed unchanged.
Each result below is the board mean per call. Timer1 ticks every
3.2 µs for these tests. Times include call and timer overhead.

| FatFs operation | Calls per run | Mean per call |
| --- | ---: | ---: |
| `f_lseek` back 16 blocks to 2,080 / 51,232 | 3 each | 10.894 / 222.424 ms |
| `f_lseek` forward 16 blocks from those positions | 3 each | 0.122 / 0.123 ms |
| `f_read` sequential 512 bytes at those positions | 16 each | 1.928 / 1.931 ms |
| `f_write` aligned 512 bytes | 16 | 1.408 ms |
| `f_sync` after each 512-byte write | 16 | 8.588 ms |
| `f_read` sequential 128 / 137 bytes | 64 / 32 | 0.584 / 0.682 ms |
| `f_write` sequential 128 bytes | 64 | 1.468 ms |
| `f_close` after writing / after read-only open | 1 / 8 | 10.675 / 0.015 ms |
| `f_stat` / read-only `f_open` | 8 each | 7.560 / 7.560 ms |

The seek and 512-byte read tests opened `/ROMWBW/HD0.IMG` read-only.
The other tests used a newly created 8 KiB file in `/TESTS/WORK`,
overwrote existing space, checked both patterns and removed the file.
The 128-byte writes deferred sync until close. Compare all calls
needed to complete a transfer. Directory contents, allocation and
cache state affect these timings. Use the observed 271 ms per backward
seek in PIP when estimating the cost for that workload.

### Bus signal timings

The AVR held the bus. Each run repeated each operation 128 times with
eight operations per loop iteration. The board means below subtract
the empty timer interval and retain loop overhead, about 0.37 cycles
per operation. At 20 MHz a cycle takes 50 ns. A pair includes both
edges. No device was selected during /RD or /WR pulses.

| Operation | AVR cycles | µs |
| --- | ---: | ---: |
| Read / write low address or data | 1.37 / 1.38 | 0.068 / 0.069 |
| Read / write high address | 209.87 / 220.50 | 10.49 / 11.03 |
| Read / write full address | 212.50 / 221.52 | 10.63 / 11.08 |
| Read /WAIT, /BUSACK, /RD, /WR or IOX interrupt | 3.36–3.37 | 0.168 |
| Read /MREQ or /IORQ | 211.64–211.87 | 10.58–10.59 |
| Assert and release /MREQ | 459.95 | 23.00 |
| Pulse /RD or /WR, or change data direction twice | 4.37–4.38 | 0.218–0.219 |

Linked instructions confirm one `in` or `out` for direct byte access.
The first /BUSRQ probe introduced stack spills and took 13.99 cycles.
Discard that result. The integrated test uses a byte operand. Masked reads also
include forming the result. A branch testing one bit can cost less.

At these rates, one high address write per page span plus one /MREQ
pair per transfer would cost about 39–57 ms per copy. These estimates
are already part of DMA timing. Prioritize the repeated backward seeks,
then sync and small transfers. Preserve all required write syncs.

## Establish the benchmarks

### SYS_INFO pilot

At `7e0fc5d` with the local benchmark changes, Z8CTEST issued 4,096
`SYS_INFO` requests per batch. The host counted requests independently.
Clearing the required feature bits in reply 2,048 stopped the guest
at exactly that request. The three good batches passed on both systems.

| Measurement | Run 1 | Run 2 | Run 3 | Mean |
| --- | ---: | ---: | ---: | ---: |
| [Host loop](../host-integration.md#time-sys_info-requests), µs/request | 43.486 | 44.234 | 43.396 | 43.705 |
| [Board command](../guest-tests.md#benchmark-sys_info), seconds/batch | 1.269787 | 1.269784 | 1.269700 | 1.269757 |

The host used an i5-8400 and GCC 16.2.1 at `-O1`. The board ran at 10 MHz
with UART0 at 115200 baud and card E94E-A264, version `86badc7a6698`.
The rehearsal and hardware smoke test passed all four CP/M copies,
readback and cleanup. The hardware command includes guest loading and
serial output. The installed firmware banner omitted the revision and
the HEX checksum is unknown. Use these results to check the procedure.
Use the [verified images](#uninstrumented-comparison) for comparisons.

### Run the benchmarks on the host first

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

The [size report](../firmware-build.md#measure-flash-and-static-sram-by-module)
reproduced the `cee9f25` stock build at `7e0fc5d` with the benchmark
changes. AVR GCC 7.3.0, `-Os` and link-time optimization (LTO) gave
**82,314 bytes of flash** (81,930 text + 384 data) and **3,867 bytes
of static SRAM** (384 data + 3,483 BSS). Both deltas were +0 bytes.

Stock `avr-nm -l` located only compiler runtime routines. Linking with
debug information changed the image. Using `-ffat-lto-objects` kept the
HEX identical and located `bdos_execute` and `record_io` in `bdos.c` and
`breakwatch` in `src/z80.c`. The largest modules in scope were
`lib/emulation/cpmfs.c` (5,716 flash bytes), `lib/emulation/bdos.c`
(5,651) and `src/cli.c` (4,476). Shared or ambiguous names accounted for 621 flash bytes.
Another 4,165 flash bytes and 104 static SRAM bytes were unattributed.

### Time hot-path operations on hardware

Run the [diagnostic batch](../hardware-validation.md#time-bus-operations)
first. The [`bench` command](../../../firmware/src/benchmark.c) checks
Timer1 against a 512-cycle delay before timing anything. Only calibration
masks interrupts. Keep the [SD timeout interrupt](../../../firmware/lib/peripherals/mmc.c)
running. Check results and byte counts outside each timed interval.

At `7e0fc5d` with the local benchmark changes, the host rejected both
corrupted replies and passed three batches. Mean dispatch times were 159.7 ns
for selector writes, 168.3 ns for reads and 588.0 ns for `SYS_INFO`.
The full emulated request loop averaged 44.131 µs/request. Three board
rehearsals and the separate four-copy smoke rehearsal passed.

On the board, the first stock diagnostic image used 85,348 flash bytes
(+3,034) and 3,886 static SRAM bytes (+19). The largest test buffers occupy
390 more bytes on the stack during the memory test. Without `BENCHMARK`
the stock HEX still matched `cbeb0bb5e55d` at 82,314 flash and
3,867 static SRAM bytes (+0 each).

| Path | What to time | Check the result |
| --- | --- | --- |
| AVR port I/O | Enable the data bus pull-ups before timing `io_in` on an unused port. Time `io_out` to the configured bank register separately. | Expect FFh on the idle bus and distinct test patterns in the selected banks. |
| Z80 memory | Time single-byte reads and writes. Test 128-byte records within a 256-byte page, across pages and across banks. Include a [banked transfer](../../../firmware/lib/bus/memory.c) across a 64 KiB window boundary. | Compare every byte and check the bytes on either side. |
| IORQ dispatch | Time `iorq_dispatch` from the port lookup through bus handoff for selector writes and reads without DMA. | Read back each selector the guest writes. |
| DMA | Time the same interval for `SYS_INFO` and for sequential record reads and writes. | Check the mailbox reply and compare the records after close and reopen. |
| Debugger | Time stepping, counted breakpoint hits and opcode watches. Exclude the final UART drain. | Check each stop and listing, then the [GREET stops and disassembly](../hardware-validation.md#breakpoints-and-watches). |

Calibrate the timer against a known cycle count. Measure loop and timer
overhead, account for counter wrap and print results after each batch.
Keep the board, clocks, disposable SD card and inputs fixed. Report the
operation count and AVR cycles per operation. For transfers, also report
bytes per second.

### Optional follow-up on guest wait times

Use [whole guest commands](#uninstrumented-comparison) alongside AVR
dispatch timings for optimization decisions. Neither isolates time
waiting for the bus. Without DMA the [dispatcher](../../../firmware/lib/bus/io.c)
can return before the Z80 regains the bus.

If investigating that interval later with a logic analyzer, measure
from /IORQ assertion to the rising edge of /BUSACK. Measuring /WAIT
alone misses the [DMA transfer](../firmware-architecture.md#from-a-port-write-to-a-dma-reply)
because /BUSRQ releases /WAIT before the AVR takes the bus. This
investigation is independent of the optimization work.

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

The first builds at `7e0fc5d` used separate output directories. The
compiler and linker commands confirmed the selected flags. All four
images differed and used 3,867 bytes of static SRAM (+0).

| Shared prologues | Relaxation | Flash bytes | Δ vs stock |
| --- | --- | ---: | ---: |
| On | On | 82,314 | +0 |
| On | Off | 83,242 | +928 |
| Off | On | 88,282 | +5,968 |
| Off | Off | 89,084 | +6,770 |

### Screen compiler and linker options

Before optimizing code and again after the final changes, repeat the
[flag comparison](../firmware-build.md#compare-avr-compiler-and-linker-options).
The extended screen produced 75 distinct HEX files from 85 builds
including stock. It reproduced all 68 images from the initial screen.
Ten options matched stock byte for byte. Skip those board runs.

| Change from stock | Flash delta | Static SRAM delta |
| --- | ---: | ---: |
| `-mstrict-X` | −338 | +0 |
| `-flto-partition=1to1` | −252 | +0 |
| Both | −588 | +0 |
| `-fno-move-loop-invariants` | −706 | +0 |
| All three | −1,174 | +0 |
| `-O2` throughout | +11,480 | −4 |
| `-O3` throughout | +44,030 | −23 |
| `-O2` for the five hot modules | +1,022 | +0 |
| `-O3` for the five hot modules | +6,022 | +0 |
| `-O2` for `bus/io.c` only | +214 | +0 |
| First two flags with `-O2` for `bus/io.c` | −372 | +0 |
| All three with `-O2` for `bus/io.c` | −966 | +0 |

Global `-O2` and `-O3` cost too much flash to pursue before the local
options. Applying `-O2` separately to `bus/memory.c`, `bus/z80.c`,
`emulation/dma.c` and `util/disasm.c` cost 176, 108, 212 and 308 bytes
respectively. Inspect each function and its callers. Check the loops
for extra work when disabling loop-invariant motion. Include `-O3`
where the resulting code justifies the extra space. Compare each
distinct finalist on the board and [reevaluate inlining](#recheck-inlining-after-flag-changes).

Keep shared prologues and relaxation in the comparison. The
[stock build](../../../firmware/avr.ini) enables shared call prologues
(`-mcall-prologues`) and relaxation (`-mrelax` and `-Wl,--relax`). Test
each option alone, both together and neither. Keep the toolchain, features and
other flags fixed.

Repeat the [disassembler size comparison](complete/disassembler-size.md#measurement-method)
by running the same screen with `PLATFORMIO_BUILD_FLAGS=-DFEAT_DISASM=0`
in a new directory. Across all 85 configurations, enabling the decoder
cost 1,954 to 2,662 flash bytes. It cost 1,962 bytes on both stock and
the leading candidate. That cost rose to 2,270 bytes with `-O2` on
`util/disasm.c` and 2,320 with `-O2` on all five modules.

The AVR flags have no effect on the host executable. Reuse the host run
and the stock hardware baseline for the first comparison. Run the full
set of benchmarks and board checks for each promising configuration on the
same board, card and clock. Follow the [same schedule](#schedule-the-comparisons)
for the final comparison.

Keep the original stock results for the final comparison. After reviewing
inlining, record which settings best meet the [priorities](#original-plan)
and why. Use the selected settings for all code-level experiments.

On an earlier 101,316-byte baseline, linker relaxation saved 854 flash bytes,
shared call prologues saved 5,484 and the combined link saved 6,442. On
the 92,472-byte shared BDOS build, the combined link used 87,364 flash
bytes (−5,108) with static SRAM at 3,949 bytes in both builds.

### Diagnostic results

All 30 [board batches](../hardware-validation.md#time-bus-operations)
passed with the AVR at 20 MHz, Z80 at 10 MHz, UART0 at 115200 baud,
the packed bank register at 78h and card E94E-A264 version `11f053528bf1`.
Each row gives the verified diagnostic HEX SHA-256 prefix and the mean
AVR cycles per operation over three batches. Each batch included 4,096
of each guest operation. The last two builds measured five cycles for
an empty interval and the others measured six. The totals include that
overhead.

| Build | HEX prefix | Selector write | Selector read | SYS_INFO |
| --- | --- | ---: | ---: | ---: |
| Stock | `ae63a9e83184` | 109.1 | 108.1 | 4,558.2 |
| `-mstrict-X` | `9d3800aa27ab` | 109.1 | 108.1 | 4,525.9 |
| `-flto-partition=1to1` | `3faea2e62ce9` | 111.1 | 111.1 | 4,532.7 |
| Both | `89c1ea4959b7` | 111.1 | 111.1 | 4,500.6 |
| `-fno-move-loop-invariants` | `3619f1c97892` | 109.1 | 108.1 | 4,540.8 |
| All three | `38d2dd3e49d5` | 115.1 | 108.0 | 4,491.9 |
| `-O2` on five hot modules | `a49c4b91847f` | 99.1 | 104.1 | 4,511.7 |
| `-O2` on `bus/io.c` | `a4138e0dcd65` | 99.0 | 104.2 | 4,550.9 |
| First two flags plus local `-O2` on `bus/io.c` | `fc08c62cf0d9` | 98.1 | 103.1 | 4,496.3 |
| All three plus local `-O2` on `bus/io.c` | `852210242d4e` | 99.1 | 104.1 | 4,486.6 |

The smallest build slowed selector writes. Compiling just `bus/io.c`
at `-O2` recovered that time. The first candidate for full testing
was `strict-x+partition-1to1+no-loop-invariants+O2-bus-io`.
Its uninstrumented image uses **81,348 flash bytes (−966)** and
**3,867 static SRAM bytes (+0)**. Applying `-O2` across all five modules made single
bytes and within-page records slower and added 1,022 flash bytes.

The direct tests used 256 operations per batch. Each pair gives the
read and write means. Rates include timer overhead for a single byte
or a 128-byte record.

| Operation | Stock cycles | Candidate cycles | Stock B/s | Candidate B/s |
| --- | ---: | ---: | ---: | ---: |
| Port | 762 / 791 | 753 / 782 | — | — |
| Byte | 866 / 872 | 847 / 852 | 23,100 / 22,947 | 23,624 / 23,463 |
| Within a page | 2,648 / 2,906 | 2,626 / 2,887 | 966,939 / 880,877 | 974,932 / 886,777 |
| Across a page | 2,908 / 3,167 | 2,886 / 3,145 | 880,420 / 808,388 | 887,105 / 814,054 |
| Across a bank | 2,907 / 3,167 | 2,886 / 3,145 | 880,653 / 808,303 | 887,167 / 814,029 |
| Across a window | 5,540 / 5,794 | 5,457 / 5,710 | 462,116 / 441,845 | 469,163 / 448,346 |

### Uninstrumented comparison

AVRDUDE verified stock `cbeb0bb5e55d` and the leading candidate
`bf7fa9311415` on the same board and card. Each guest command checked
4,096 results. The times below include loading and console output.
The selector guest checks one read per write.

| Command and build | Run 1 (s) | Run 2 (s) | Run 3 (s) | Mean (s) |
| --- | ---: | ---: | ---: | ---: |
| `benchio` stock | 0.111951 | 0.111966 | 0.111971 | 0.111963 |
| `benchio` candidate | 0.108457 | 0.108458 | 0.108509 | 0.108475 |
| `bench` stock | 1.267987 | 1.268056 | 1.268050 | 1.268031 |
| `bench` candidate | 1.253901 | 1.254019 | 1.254108 | 1.254009 |

The candidate cut whole-command time by 3.12% for selector round trips
and 1.11% for `SYS_INFO`. These times include the [guest wait](#optional-follow-up-on-guest-wait-times).
The linked `mem_read_page` and `mem_write_page` instruction
sequences were unchanged. `iorq_dispatch` grew from 226 to 250 bytes,
`record_io` shrank from 1,128 to 1,096 and `breakwatch` shrank from
1,164 to 1,132. The debugger loop shrank from 504 to 498 bytes.

All ten smoke tests passed, including GREET stops, the 40 [PIP copies](../hardware-validation.md#time-a-cpm-file-copy),
readback and cleanup. The first session ran stock first and the second
ran the candidate first. Both sessions used the same verified images.
Each row gives seconds per 130-record copy over five runs per image.

| Slice and direction | Stock mean | Stock range | Candidate mean | Candidate range | Time change |
| --- | ---: | ---: | ---: | ---: | ---: |
| 0, K to A | 3.4540 | 3.4479–3.4589 | 3.4638 | 3.4498–3.4766 | +0.28% |
| 0, A to K | 2.7186 | 2.6994–2.7490 | 2.7125 | 2.6972–2.7220 | −0.23% |
| 3, K to A | 4.6136 | 4.6072–4.6239 | 4.6309 | 4.6152–4.6465 | +0.37% |
| 3, A to K | 2.2113 | 2.1895–2.2401 | 2.2049 | 2.1878–2.2175 | −0.29% |

The candidate took slightly longer on average reading from K and
slightly less time writing to K. All four ranges overlap. These
whole-copy times alone do not establish a speed change.

### Debugger and sequential records

Three [timed smoke rehearsals](../hardware-validation.md#time-debugger-operations-and-sequential-records)
passed after accounting for PIP's temporary extension on writes. On the
host, a step averaged 532 ns, a counted hit 334 ns and a watch 3,004 ns.
Reads and writes averaged 3,613 and 4,317 ns on slice 0 and 3,638 and
3,904 ns on slice 3. Failed rehearsals with incomplete counts are excluded.

The new diagnostic stock image `8e99a7eea966` used 87,040 flash bytes
(+4,726 over regular stock) and 3,917 static SRAM bytes (+50). The
candidate `a799a2ddb301` used 86,022 flash bytes (−1,018) and 3,917
static SRAM bytes (+0) against diagnostic stock. The debugger adds
327 bytes of local arrays during its test. Peak stack use is unmeasured.

All six board runs passed, including the GREET stops, 24 PIP copies,
readback and cleanup. The table gives the mean and range of AVR cycles
per operation over three runs per image. Each run checked 16 steps,
128 hits in groups of eight, 16 watched NOPs and 130 successful records
per slice and direction. Watch timing includes formatting and queueing
the listing and ends before the final UART drain.

| Operation | Stock mean | Stock range | Candidate mean | Candidate range | Time change |
| --- | ---: | ---: | ---: | ---: | ---: |
| Step | 1,834.0 | 1,834.0–1,834.0 | 1,817.0 | 1,817.0–1,817.0 | −0.93% |
| Counted hit | 796.6 | 796.5–796.7 | 798.5 | 797.6–799.2 | +0.24% |
| Watch | 9,499.0 | 9,489.9–9,508.4 | 9,546.7 | 9,545.0–9,548.2 | +0.50% |
| Slice 0 read | 27,749.7 | 27,747.9–27,752.4 | 27,796.3 | 27,791.8–27,802.6 | +0.17% |
| Slice 0 write | 31,239.9 | 29,744.7–33,907.2 | 32,630.5 | 29,047.1–39,700.7 | +4.45% |
| Slice 3 read | 28,052.5 | 28,039.4–28,061.0 | 28,108.3 | 28,099.4–28,116.2 | +0.20% |
| Slice 3 write | 34,865.4 | 31,610.6–36,519.9 | 34,906.3 | 31,958.2–40,763.6 | +0.12% |

At 20 MHz, the read and write rates in bytes per second were
92,253 / 81,947 on slice 0 and 91,257 / 73,425 on slice 3 for stock.
The candidate gave 92,098 / 78,454 and 91,076 / 73,339 respectively.
These rates cover dispatch through handoff, including file identification.
The write ranges overlap. More write samples would not change the
decision given the repeatable debugger and read slowdowns.

After testing, AVRDUDE verified all 131,072 flash bytes against the
original backup. No logic analyzer was connected, so the interval
from /IORQ assertion to /BUSACK release remains unmeasured.

### Follow-up flag comparison

The candidate used `call` in place of `rcall` when `debug_loop` called
`bus_status` and when `bus_status` called `spi_exchange` four times.
This happened in both the regular and diagnostic builds. Removing
`-fno-move-loop-invariants` alone left the five longer calls in place.
Restoring the default LTO partitioning recovered all five short calls.

Relinking the same objects three times reproduced both regular HEX
files and diagnostic stock every time. The candidate's diagnostic HEX
changed on each link, even with a fixed `-frandom-seed` on the linker
command. The board ran all three repetitions on one verified upload.
Keep that checksum with those results.

The [flag script](../firmware-build.md#compare-avr-compiler-and-linker-options)
reproduced all seven regular images and all seven diagnostic images
from the temporary builds. Each regular image used 3,867 static SRAM
bytes (+0). Three host batches and a timed smoke rehearsal passed
before the board comparison.

All 35 short board batches passed. Each included the bus tests,
checked guest requests, debugger timings and GREET. Compare the five
run means below in AVR cycles per operation. These images include the
record instrumentation, so use the new stock row for every comparison.
All empty intervals took six cycles.

Every variant kept the default LTO partitioning. The modules listed
use `-O2` under `lib/bus/`. The rest of the build uses `-Os`.
The two size flags are `-mstrict-X` and `-fno-move-loop-invariants`,
applied globally. Flash deltas use the regular images.

| Size flags | `-O2` modules | Flash Δ | Diagnostic HEX | Selector write / read | SYS_INFO | Step | Counted hit | Watch |
| --- | --- | ---: | --- | ---: | ---: | ---: | ---: | ---: |
| None | None | +0 | `8e99a7eea966` | 112.2 / 112.1 | 4,558.3 | 1,835.3 | 796.1 | 9,538.9 |
| None | io | +214 | `5577d55704b9` | 101.1 / 106.1 | 4,550.7 | 1,834.0 | 795.9 | 9,532.6 |
| None | io, z80 | +322 | `d9ccc2e1cb43` | 101.1 / 106.1 | 4,550.7 | 1,823.8 | 774.4 | 9,537.9 |
| `-mstrict-X` | io | −124 | `0a3cb794c258` | 101.1 / 106.1 | 4,519.2 | 1,835.4 | 796.1 | 9,565.7 |
| `-mstrict-X` | io, z80 | −16 | `23f6171eb36b` | 101.1 / 106.1 | 4,519.2 | 1,821.3 | 774.6 | 9,557.6 |
| Both | io | −726 | `8523be716094` | 102.1 / 107.1 | 4,510.0 | 1,828.7 | 795.1 | 9,581.4 |
| Both | io, z80 | −624 | `11472b5d8464` | 102.1 / 107.1 | 4,510.2 | 1,816.7 | 772.8 | 9,574.5 |

To choose which image to test at length, first check for slower
operations with nonoverlapping ranges. Both builds disabling loop
invariant motion took longer on port reads, 763.5 and 763.7 cycles
against 762.5. Among the remaining builds, the mean percentage gain
across the 18 operations was highest for `strict-x+O2-bus-io+O2-bus-z80`.
Use individual timings for the acceptance decision.

The finalist cut selector write and read times by 9.84% and 5.36%,
`SYS_INFO` by 0.86%, steps by 0.76% and counted hits by 2.69%.
The watch mean rose 0.20% with overlapping ranges (9,506–9,588
and 9,522–9,607 cycles). Port and memory means changed by less
than 0.04% each and their ranges overlapped.

The [timed smoke test](#debugger-and-sequential-records) exposed a
repeatable watch slowdown on the finalist. All three runs passed.
Watches averaged 9,536.7 cycles (9,530.8–9,548.0), up 0.40% from
9,499.0 on stock. Record reads averaged 27,722.8 and 28,036.8 cycles
on slices 0 and 3. Writes averaged 30,518.5 and 31,500.0 cycles.
The UART transmit interrupt calls `uart_tx_next`, which now pushes
and pops two extra registers. Omitting `-mstrict-X` on the UART source
and link while keeping it on other sources reproduced the same HEX.
Drop this flag and check `O2-bus-io+O2-bus-z80` in the full workload.

The regular image `a70796c9f337` used 82,298 flash bytes (−16)
and 3,867 static SRAM bytes (+0). Five runs averaged 0.111755 seconds
for `benchio` and 1.262303 for `bench`. All 20 PIP copies passed.
Mean times in seconds for K to A and A to K were 3.7897 and 2.7407
on slice 0 and 5.2780 and 2.2755 on slice 3. The last two runs
included 6.2603 and 6.2665 seconds reading from K on slice 3 after
three runs near 4.62 seconds. Keep the slow samples and repeat the
stock measurements before comparing another image.

Three fresh regular stock runs passed. The first timed stock run then
reported an incomplete batch after a 4.427-second write on slice 0.
Cleanup passed and the entire original flash verified. Exclude that
run. A single SD wait longer than 210 ms can overflow the original
record timer.

### Local optimization of the bus modules

The [extended record timer](../hardware-validation.md#time-debugger-operations-and-sequential-records)
originally counted Timer1 wraps during record tests only. It checked
a forced wrap before each slice. A host test checked all 16,711,680
valid tick
values, a pending overflow and saturation. Three timed rehearsals
passed. Compare diagnostic results only between images with this timer.

The regular `O2-bus-io+O2-bus-z80` image `b6c96243db0c` uses
82,636 flash bytes (+322) and 3,867 static SRAM bytes (+0) against
the original `-Os` image `cbeb0bb5e55d`. The flag script reproduced
the original 85 regular images. The expanded screen produced 80
distinct images from 91 builds. The disassembler costs 2,012 flash
bytes with local `-O2`, up from 1,962 bytes.

Five runs per regular image gave these means. Each guest command
checks 4,096 results. Each [debugger run](#debugger-trials) checks
the final breakpoint and includes the listing and prompt.

| Command | Original mean (ms) | Local mean (ms) | Change |
| --- | ---: | ---: | ---: |
| `benchio` | 112.861 | 111.800 | −0.94% |
| `bench` | 1,268.918 | 1,268.955 | <0.01% |
| `step 4096`, opcode fetch | 139.526 | 134.823 | −3.37% |
| `step 4096`, memory read | 143.392 | 138.501 | −3.41% |
| `step 4096`, unmatched read watch | 139.602 | 134.854 | −3.40% |

Three regular smoke tests per build passed all 24 copies, readback
and cleanup. Mean seconds per copy changed from 3.4622 to 3.4640
and 2.7256 to 2.7116 on slice 0, and from 4.6131 to 4.6025 and
2.1968 to 2.1975 on slice 3 (K to A, then A to K). All ranges overlap.

The extended diagnostic images were `1bcf55bdc2a9` (87,272 flash
bytes) and `cde7e8fd137f` (87,812, +540). Both used 3,918 static
SRAM bytes (+0). Five short runs per build showed 18.0% faster
selector writes and 14.1% faster reads inside the dispatcher. The
size of that gain depends on the instrumentation. Prefer the regular
guest timings above when estimating its effect.

Three timed smoke runs per build passed all 24 copies. Record read
means changed by at most 0.05%. Writes averaged 34,864 versus 29,195
cycles on slice 0 and 32,953 versus 35,252 on slice 3. The differences
went in opposite directions. Even the larger difference amounts to
37 ms across 130 writes. **Keep uniform `-Os`.** The extra 322 bytes
and per-file build settings brought no clear whole-copy improvement.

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

The first screen tested 58 directive sites individually in temporary
source copies for stock and both combinations with local `-O2`. For
each build, 27 trials reproduced the original HEX and 31 changed it.
Static SRAM stayed at 3,867 bytes in every trial. Removing `NOINLINE`
from `record_io` cost 124 bytes on stock and 156 on the leading candidate.
For `append_operand` it cost 70 and 46 bytes. Keep both directives.
Letting GCC decide for `bdos_execute`, `diskimg_init` and `spi_xfer`
saved 62, 32 and 10 bytes respectively on the candidate.

All three have the same caller, [`execute`](../../../firmware/lib/emulation/dma.c).
The linked AVR instructions show how many bytes it reserves on entry
for locals and saved registers, excluding the return address and callees.
Each trial reproduced the HEX from the first screen.

| Let GCC decide for | Stock flash delta | Stock stack bytes | Candidate flash delta | Candidate stack bytes |
| --- | ---: | ---: | ---: | ---: |
| None | +0 | 21 | +0 | 21 |
| `bdos_execute` | −76 | 188 | −62 | 188 |
| `diskimg_init` | −16 | 39 | −32 | 37 |
| `spi_xfer` | −12 | 21 | −10 | 21 |

Keep `NOINLINE` on the first two. Inlining them reserves extra stack
on every DMA request, even `SYS_INFO`. These figures describe the
entry to `execute` only. The peak also depends on which calls follow.

Repeating all 58 trials for each [follow-up build](#follow-up-flag-comparison)
gave 28 identical and 30 changed HEX files when only `bus/io.c` used
`-O2`. Including `bus/z80.c` gave 35 identical and 23 changed images.
Letting GCC decide for `spi_xfer` saved 10–12 bytes with SPI headers disabled.

The host passed `Z8CTEST spi-mock` with slow three-byte and fast 256-byte
transfers. With the same `IOX_SPI_MASKS=0x10,0,0,0,0,0,0` on the AVR,
GCC kept `spi_xfer` separate either way. Removing `NOINLINE` reproduced
the same HEX in each pair for stock, the first candidate and the two
`-mstrict-X` follow-ups with only `bus/io.c` at `-O2`. Leave the
directives alone during the flag comparison.

## Choose and verify a code optimization

Start with the [RomWBW host profile](#romwbw-host-profile). Use time
per call and frequency together to prioritize changes in z80ctrl's
disk image and transfer code. Do not give every microbenchmark equal
weight when ranking candidates.

Compare one code change at a time against the last accepted build. Record
the revision and local changes. Keep the toolchain, flags and features
fixed across each pair of builds.

1. Run the [matching host tests](../firmware-build.md#handlers-and-matching-tests)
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

### Debugger trials

At base zero, run `fill 1000 2000 00` and `poke 2001 76` in scratch
RAM. Clear all breakpoints and watches between cases. Use
`break opfetch 1000 2000` and `watch opfetch 2000` for the first
case. Replace `opfetch` with `memrd` for the second. For the third,
use the first case with an additional `watch memrd 3000`.
Run `debug 1000` before timing each `step 4096`. Require exactly
one break at 2000h of the expected type.

**Deferred.** With local `-O2`, five diagnostic runs per build showed
that marking `debug_hit` inline cut the three long step times by
18.8–19.0% and counted hits by 14.5%. The regular build grew from
82,636 to 82,738 flash bytes (+102) with 3,867 static SRAM bytes (+0).
The debugger loop's frame grew from 20 to 38 bytes. This still needs
regular firmware verification if revisited. Drop the separate test
for enabled read ranges. It slowed the two memory watch cases by
2.9% and 4.6%.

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

Moving the 128-byte buffer in `record_io` to `bdos_execute` cost 84
flash bytes. A separate wrapper cost 30. Neither reduced the number
of instructions in the transfer function. Drop both variants.

**Follow-up only.** In temporary builds, keeping `submit_present` and
`cpmfs_set_mtime` out of line saved 80 and 242 bytes individually.
Together they reduced flash from 82,636 to 82,118 bytes (−518) with
local `-O2` and from 82,314 to 81,806 (−508) with uniform `-Os`.
Static SRAM stayed at 3,867 bytes (+0). The `bdos_execute` frame
fell from 188 to 76 bytes. The timestamp helper adds 133 bytes and
a two-byte return address when called. Check peak stack, submit
scans, file timestamps and sequential I/O before adopting either
change. These builds have no runtime measurements.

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
