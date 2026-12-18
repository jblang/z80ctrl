# IORQ and bus transfer optimization

**Open · 2026-12-17.** Use `f115218` with the [accepted settings](avr-compiler-flags.md#selection-record).
Use Altair 88-DSK floppy byte I/O as the primary end-to-end benchmark for
`/WAIT` polling, port dispatch and non-DMA bus handoff, alongside
`Z8CTEST` and RomWBW PIP for DMA and memory transfers.
[Debugger work](debugger-optimization.md) follows these paths.

**Next.** Inspect and streamline internal port dispatch and non-DMA bus
handoff in [iorq_dispatch](../../../../firmware/lib/bus/io.c), starting
with unconditional pull-up setup ahead of internal read callbacks.
Rehearse on the host, then measure diagnostic dispatch cycles and regular
elapsed time on the two-disk Altair floppy boot and `PIP` copy. Run the
512-byte page-writer loop trial once under
[Disk I/O](disk-io-optimization.md#ranked-experiments).

## Where the guest spends I/O cycles

### Altair floppy byte I/O (primary benchmark)

Altair 88-DSK emulation (`08h–0Ah`) is the most demanding IORQ workload
in the suite. Unlike RomWBW block DMA, every sector poll, control write
and byte transfer enters `iorq_dispatch` individually, and ports
`08h–0Ah` remain inside the `00h–3Fh`
[J4 wait window](../../../reference/classic-jumpers.md#j4-io-wait-address)
recommended on Rev 6.

Three diagnostic board runs on `f115218`
([diagnostics.csv](disk-io-optimization/diagnostics.csv)) recorded
**148,784 internal port dispatches** across the first Altair boot and
`PIP B:CHECK.TXT=A:EX.SUB`:

| Operation | Ports | Dispatches | Mean total (ms) | Mean AVR cycles / call |
| --- | --- | ---: | ---: | ---: |
| Control, status and sector polls | `08h`, `09h` | 80,143 | 619.08 | 154.5 |
| Data reads | `0Ah` | 68,089 | 3,075.08 | 903.3 |
| Data writes | `0Ah` | 552 | 16.74 | 606.6 |
| **Total** | `08h–0Ah` | **148,784** | **3,710.90** | **498.8** |

Clean status and sector polls perform no SD card I/O. Only 1 in 137
`floppy_read` calls (~497 sector loads at ~0.682 ms each, or ~339 ms
total) calls FatFs; roughly **90% of the 3.71 s spent in Altair port
handlers** is pure AVR `/WAIT` detection, `iorq_dispatch`, RAM-buffered
byte or status return, and `/BUSRQ` clock-toggle handoff.

Regular uninstrumented Altair `PIP` averaged 3.311 s on `f115218` and
3.308 s on stock with a **5 ms range** (`3.306–3.311 s` in
[stock.csv](disk-io-optimization/stock.csv)), free of the multi-hundred-millisecond
`f_sync` spikes seen on RomWBW image writes. Adding `BENCHMARK` dispatch
timing alone increased that command to 4.484 s (+1.176 s, +35.5%),
confirming that per-dispatch overhead translates directly into elapsed
Altair time. At 20 MHz, saving 10 AVR cycles per dispatch across 148,784
calls saves about **74.4 ms**.

### RomWBW bank writes and DMA requests

Three original [host traces](iorq-optimization/workload.csv) show how
often RomWBW `PIP` wrote the packed bank register at `78h` versus the
DMA port at `07h`. Counts include loading `PIP`.

| Slice, copy | Guest I/O cycles | Bank writes | DMA commands |
| --- | ---: | ---: | ---: |
| 0, K to A | 11,503 | 10,911 | 413 |
| 0, A to K | 9,386–9,387 | 8,832–8,833 | 362 |
| 3, K to A | 10,420 | 9,928 | 287 |
| 3, A to K | 8,787 | 8,366 | 216 |

All four RomWBW copies issue only 1,278 DMA port writes combined. About
95% of their guest I/O cycles (~38,037 writes) target port `78h`, which
reaches `iorq_dispatch` only when J4 selects `40h–7Fh` or *All I/O
addresses* (zero dispatches when J4 selects `00h–3Fh`). Even if every
bank write reaches the AVR, saving 10 cycles per write saves at most
19 ms across all four copies against a 16–34 ms normal copy spread.

## Supporting evidence

The [port counts](iorq-optimization/dispatch.csv) group the original
guest events by port, direction, DMA opcode and BDOS function. The
separate [seek traces](disk-io-optimization/host-seeks.csv) counted
9,363 I/O cycles and 8,833 bank writes on the slice 0 return copy.
The [workload totals](iorq-optimization/workload.csv) retain both sets
of counts. DMA requests and memory transfer totals agreed across both
sets. Use the seek traces for the [page counts](#individual-file-and-bus-operations)
below.

The [transfer distribution](iorq-optimization/transfers.csv) groups
guest memory accesses by request, direction from the AVR, low address
byte and length. Multiply each row's page counts by its frequency.
Subtract full pages from total pages to count partial spans.

The [early signal tests](iorq-optimization/primitives.csv) include all
three raw samples and the adjusted estimates. Discard the original
/BUSRQ result as explained [below](#bus-signal-timings). Use the
[integrated signal samples](iorq-optimization/diagnostics.csv) with the
[shared run log](firmware-optimization.md#supporting-evidence) for
the current baseline.

## Ranked experiments

| Rank | Experiment | Potential payoff | Effort |
| ---: | --- | --- | --- |
| 1 | Streamline internal port dispatch and non-DMA handoff | High on Altair byte I/O (~148,784 dispatches per boot and copy; ~74 ms per 10 AVR cycles saved) | Low. Localized to `iorq_dispatch` in `lib/bus/io.c`. |
| 2 | Cache `halt_mask` and tighten `/WAIT` polling in `z80_run` | Moderate to high across all 148,784 Altair `/WAIT` stops and `benchio` | Low. Inspect register allocation and polling instructions first. |
| 3 | Call `mem_write_page` directly for short single-page writes | Small to moderate on `SYS_INFO` and mailbox replies if LTO still emits an indirect call | Low. Check disassembly and the 4,096-request `SYS_INFO` batch. |
| 4 | Share bus setup for paired same-page FCB writes | Small (~4.3 ms ceiling per 130-record return copy) | Moderate. Verify field addresses, overlap and crossing cases. |
| 5 | Skip the null `EXT_UNKNOWN` write handler lookup | Conditional (~19 ms across four RomWBW copies only if J4 intercepts `78h`; zero on Altair or `00h–3Fh`) | Low, but drop immediately if an extra branch slows internal dispatches. |

1. **Internal port dispatch.** On every read cycle,
   [iorq_dispatch](../../../../firmware/lib/bus/io.c) currently writes
   `DATA_WRITE(UNASSIGNED_PORT_VALUE)` before testing `devid < EXT_UNKNOWN`
   and calling `read_func`, which immediately overwrites the data port and
   switches direction (~148,000 internal reads per Altair run). Inspect the
   linked instructions for internal read and write lookup, pull-up setup
   and the non-DMA `irq_sync_function` / `/BUSRQ` clock-toggle release.
   Apply pull-ups only when no internal read handler drives the bus.
   Preserve unassigned port FFh reads, external device observers, DMA
   requests, interrupt synchronization and bus handoff timing. Measure
   `floppy-control`, `floppy-read` and regular Altair `PIP` elapsed time
   alongside `benchio`. Coordinate with the buffered `floppy_read` split
   in [Disk I/O](disk-io-optimization.md#ranked-experiments) so device and
   dispatcher gains are measured cleanly.
2. **Normal execution.** Check whether [z80_run](../../../../firmware/lib/bus/z80.c)
   reloads `halt_mask` after each `iorq_dispatch` call or incurs register
   spills around the polling loop. If the mask stays fixed throughout a
   run, compare a local copy taken at entry and count instructions per
   `/WAIT` poll so the AVR enters `iorq_dispatch` sooner on every waited
   port cycle. Keep interrupt synchronization and stop priority intact.
   Time regular Altair `PIP`, `benchio` and a complete guest boot. Drop
   the change if polling or guest times do not improve. Check the halt
   key, reset, external I/O and interrupt delivery with each stop mask,
   including zero.
3. **Short transfers.** [mem_iterate](../../../../firmware/lib/bus/memory.c)
   already handles single pages separately. If the AVR still calls through
   a pointer, try a direct call to `mem_write_page` for one-page writes
   from `mem_write16`. Measure one-byte status writes, three-byte replies
   and the [4,096-request batch](#sys_info-pilot). Leave the 512-byte
   `mem_write_page` inner loop trial to
   [Disk I/O](disk-io-optimization.md#ranked-experiments). Stop if the
   extra branch costs as much as the call saves. Retain bus ownership
   checks, pin order, zero-length behavior, wraparound and the banked path.
   Verify guard bytes and memory across boundaries.
4. **Sequential DMA writes.** Trace the [single-byte writes](#individual-file-and-bus-operations)
   from [write_record_fcb](../../../../firmware/lib/emulation/bdos.c).
   Count how often the record count (RC) and current record (CR) both
   change on one page. Each eligible pair could save about 681 cycles
   of [bus setup](#current-signal-measurements)
   before overhead. Try two separate /WR pulses under one /MREQ, leaving
   intervening bytes untouched. Keep the existing path for overlap,
   extent changes and page crossings. Compare cycles per successful
   record and PIP write times. Drop it if too few pairs qualify or the
   gain disappears in the full request. Verify the entire FCB and file.
5. **External writes.** With the packed mapper,
   [iorq_init](../../../../firmware/lib/bus/io.c) assigns `78h` to
   [EXT_UNKNOWN](../../../../firmware/lib/bus/io_devices.h), which has no
   write callback. Inspect the linked cost of fetching that null pointer
   from flash only if J4 must cover `78h`. Keep the port configurable and
   preserve sampled data, observers, unassigned reads, internal writes and
   other mapper configurations. Drop it if it adds cycles to internal port
   reads/writes on Altair `PIP` or leaves ordinary guest times unchanged.

Run [host tests first](firmware-optimization.md#run-the-benchmarks-on-the-host-first).
Use the same workloads on hardware and compare the means of at least
three regular runs, using the two-disk Altair `PIP` copy and `benchio`
for byte I/O and RomWBW `PIP` plus `bench` for DMA and memory transfers.
The [flag trials](avr-compiler-flags.md#local-optimization-of-the-bus-modules)
show why matching the workload to the path matters: faster selector
dispatch under local `-O2` saved under 1% in `benchio` and gave no clear
change in DMA-heavy RomWBW `PIP`, whereas Altair floppy transfers enter
the byte dispatcher nearly 149,000 times per boot and copy. Keep the
current clock and pin timing unless a separate hardware test verifies a
change.

## Original plan

Measure the operations used most often by the monitor and guests.
Distinguish bus setup, byte loops and time in the service itself. Use
the [shared acceptance checks](firmware-optimization.md#choose-and-verify-a-code-optimization)
and the [disk workload](disk-io-optimization.md#current-baseline).
Preserve correctness across board configurations.

### Individual file and bus operations

Prioritize by frequency times cost. The three host runs with seek
tracing agreed on these counts. Guest memory reads and writes are
from the AVR's perspective. Each page span requires a high address write. Each
transfer asserts and releases /MREQ once. A short transfer moves at
most 12 bytes.

| Slice, copy | Guest I/O cycles | DMA requests | Transfers | Short | Page spans | Bytes read | Bytes written |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0, K to A | 11,503 | 413 | 1,497 | 957 | 2,051 | 27,148 | 140,372 |
| 0, A to K | 9,363 | 362 | 1,473 | 985 | 2,045 | 24,591 | 114,104 |
| 3, K to A | 10,420 | 287 | 1,124 | 707 | 1,426 | 26,242 | 75,740 |
| 3, A to K | 8,787 | 216 | 1,040 | 694 | 1,324 | 23,484 | 40,229 |

1. Use the [file timings](disk-io-optimization.md#where-the-current-copies-spend-time)
   to distinguish storage work from memory transfers.
2. Measure page selection and /MREQ. Short calls make up 63–67% of
   transfers. Setup costs matter even when copying a single status byte.
3. Measure the low address, data and /WR operations inside
   [page transfers](../../../../firmware/lib/bus/memory.c). Block transfers
   account for 62–85% of bytes. Check the linked instructions before
   attributing loop overhead to GPIO.
4. Measure polling and bus handoff separately. The emulator advances
   to the next event and cannot supply an AVR polling frequency.
   Keep full address sampling and debugger work lower in priority.

The original K to A traces on each slice show 131 sequential requests.
Each read a 12-byte mailbox and 33 FCB bytes from the guest and wrote
a three-byte reply. The 130 successful reads also transferred a
128-byte record. On each return copy, 130 sequential write requests
included 256 single-byte writes to guest RAM. The [transfer counts](iorq-optimization/transfers.csv)
show low address bytes 63 and 80 on slice 0, and 85 and 102 on slice 3
(decimal). In each copy, [126 requests](iorq-optimization/workload.csv)
wrote both fields on the same page. Saving 681 cycles per pair would
save at most 4.3 ms per copy at 20 MHz before overhead. Confirm the
pair count on the current build before adding a special case.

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
are already part of DMA timing. The [maps](disk-io-optimization.md#evaluate-fatfs-fast-seek)
addressed the dominant backward seeks. Preserve all required write syncs.

### Current signal measurements

The integrated probe on `f115218` measured each operation 128 times in
each of three board runs. These are mean AVR cycles per operation
including loop and timer overhead. The empty interval averaged 0.19
cycles per iteration. The compiler unrolled that loop differently.
Keep these values separate from the earlier adjusted figures.

| Operation | Mean cycles |
| --- | ---: |
| Read / write low address or data | 1.57 / 1.58 |
| Read / write high address | 209.92 / 220.57 |
| Read / write full address | 212.57 / 221.58 |
| Read /WAIT, /BUSRQ, /BUSACK, /RD, /WR or IOX interrupt | 2.57 |
| Read /MREQ or /IORQ | 210.94 / 210.57 |
| Assert and release /MREQ | 460.15 |
| Pulse /RD or /WR | 4.57 |
| Change data direction twice | 4.58 |

## Benchmark procedure

### SYS_INFO pilot

At `7e0fc5d` with the local benchmark changes, Z8CTEST issued 4,096
`SYS_INFO` requests per batch. The host counted requests independently.
Clearing the required feature bits in reply 2,048 stopped the guest
at exactly that request. The three good batches passed on both systems.

| Measurement | Run 1 | Run 2 | Run 3 | Mean |
| --- | ---: | ---: | ---: | ---: |
| [Host loop](../../host-integration.md#time-sys_info-requests), µs/request | 43.486 | 44.234 | 43.396 | 43.705 |
| [Board command](../../guest-tests.md#benchmark-sys_info), seconds/batch | 1.269787 | 1.269784 | 1.269700 | 1.269757 |

The host used an i5-8400 and GCC 16.2.1 at `-O1`. The board ran at 10 MHz
with UART0 at 115200 baud and card E94E-A264, version `86badc7a6698`.
The rehearsal and hardware smoke test passed all four CP/M copies,
readback and cleanup. The hardware command includes guest loading and
serial output. The installed firmware banner omitted the revision and
the HEX checksum is unknown. Use these results to check the procedure.
Use the [verified images](avr-compiler-flags.md#uninstrumented-comparison) for comparisons.

### Time hot-path operations on hardware

Run the [diagnostic batch](../../hardware-validation.md#time-bus-operations)
first. The [`bench` command](../../../../firmware/src/benchmark.c) checks
Timer1 against a 512-cycle delay before timing anything. Only calibration
masks interrupts. Keep the [SD timeout interrupt](../../../../firmware/lib/peripherals/mmc.c)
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
| Z80 memory | Time single-byte reads and writes. Test 128-byte records within a 256-byte page, across pages and across banks. Include a [banked transfer](../../../../firmware/lib/bus/memory.c) across a 64 KiB window boundary. | Compare every byte and check the bytes on either side. |
| IORQ dispatch | Time `iorq_dispatch` from the port lookup through bus handoff for selector writes and reads without DMA. | Read back each selector the guest writes. |
| DMA | Time the same interval for `SYS_INFO` and for sequential record reads and writes. | Check the mailbox reply and compare the records after close and reopen. |
| Debugger | Time stepping, counted breakpoint hits and opcode watches. Exclude the final UART drain. | Check each stop and listing, then the [GREET stops and disassembly](../../hardware-validation.md#breakpoints-and-watches). |

Calibrate the timer against a known cycle count. Measure loop and timer
overhead, account for counter wrap and print results after each batch.
Keep the board, clocks, disposable SD card and inputs fixed. Report the
operation count and AVR cycles per operation. For transfers, also report
bytes per second.

### Optional follow-up on guest wait times

Use [whole guest commands](avr-compiler-flags.md#uninstrumented-comparison) alongside AVR
dispatch timings for optimization decisions. Neither isolates time
waiting for the bus. Without DMA the [dispatcher](../../../../firmware/lib/bus/io.c)
can return before the Z80 regains the bus.

If investigating that interval later with a logic analyzer, measure
from /IORQ assertion to the rising edge of /BUSACK. Measuring /WAIT
alone misses the [DMA transfer](../../firmware-architecture.md#from-a-port-write-to-a-dma-reply)
because /BUSRQ releases /WAIT before the AVR takes the bus. This
investigation is independent of the optimization work.
