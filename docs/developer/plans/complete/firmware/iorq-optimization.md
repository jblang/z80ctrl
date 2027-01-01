# IORQ and bus transfer optimization

**Complete · 2026-12-19.** Z80 I/O polling, port dispatch and short memory
transfers are faster, and the firmware detects its memory card and J4 setting.
Phase 1 landed in `59975d0`, `2e7ef47` and `8631492`. Phases 2 and 3 landed
together in `d6fdab0`. The final stock Rev 6 image (HEX `8715b0bdab1a`) uses
85,822 bytes of flash and 3,871 bytes of static SRAM.

These sizes and times predate later firmware work. See [Firmware builds] and
[Custom firmware] for current commands and settings. The [full plan] has the
original trial log, build output and list of changed files.

## Outcome

- **Polling and dispatch.** The `/WAIT` poll loop fell from about 41 AVR cycles
  to 5–6, and external device lookup fell from 18 to 5–6.
- **Fixed ports.** Compile-time port numbers replaced the 256-byte `ports[256]`
  table and the `assign` command. `survey` now reports the board, memory, J4
  range and peripherals. `about features` lists build options.
- **Detection at startup.** The firmware probes for 512K banked RAM or ROM/RAM,
  a TMS9918A and the Rev 5/6 J4 range. Flash writes and erases require a
  detected ROM/RAM card. `mem_limit()` bounds monitor addresses.
- **Timer interrupts off by default.** `FEAT_TIMER_IRQ=0` stops the 50 Hz
  `/INT`. The tick and seconds counters still run.
- **Consistent names.** Feature switches are `FEAT_*` with values 0 or 1.
  Devices with several ports use `*_BASE` and single ports use `*_PORT`.

[Disk I/O] and [debugger] work landed between Phases 1 and 2, so each column
below has its own baseline.

| Metric | Phase 1 (`f115218` → `8631492`) | Phases 2–3 (`0230ec0` → `d6fdab0`) |
| --- | ---: | ---: |
| Regular flash | 83,260 → 83,094 B (−166) | 84,226 → 85,822 B (+1,596) |
| Static SRAM, without stack or heap | 4,103 → 4,099 B (−4) | 4,123 → 3,871 B (−252) |
| `/WAIT` poll loop | ~41 → 11 cycles | 11 → 5–6 cycles |
| `selector-in` | 132.2 → 98.1 cycles (−26%) | 99.1 → 69.1 cycles (−30%) |
| `selector-out` | 137.1 → 100.1 cycles (−27%) | 101.1 → 73.1 cycles (−28%) |
| `sys-info` | 4,580 → 4,503 cycles (−1.7%) | 3,181 → 3,084 cycles (−3.1%) |
| `read-window` | Added later | 3,316 → 3,099 cycles (−6.5%) |
| `write-window` | Added later | 3,568 → 3,352 cycles (−6.0%) |
| Altair `PIP` of `EX.SUB` | 3.311 → 3.076 s (−7.1%) | 1.807 → 1.771 s (−2.0%) |
| Altair `TYPE` | 1.072 → 1.004 s (−6.4%) | 0.554 → 0.545 s (−1.6%) |
| Altair boot | 2.473 → 2.348 s | 0.641 → 0.633 s (−1.3%) |
| `MD0:` copy, slice 0 | 2.919 → 2.907 s | 2.858 → 2.855 s |
| `MD0:` copy, slice 3 | 2.194 → 2.184 s | 2.185 → 2.182 s |

The Phase 1 `MD0:` baseline is `2e7ef47`. Against the original `f115218`, the
final image adds 2,562 bytes of flash and saves 232 bytes of static SRAM.

### Lessons

- **Test polling changes together.** Trial 1 returned 6 cycles sooner but
  slowed Altair `PIP` by 18 ms, because it reached the old 41-cycle poll loop
  just too early for the next `/WAIT`. With Trial 2's shorter loop it was a
  clear gain.
- **Keep rare work out of hot functions.** Inlining a slow path makes GCC save
  registers on every call. It also pushed a branch target out of range in Trial
  5b, adding a cycle to every dispatch. Mark such functions `NOINLINE` and
  check the disassembly.
- **`__builtin_expect` is not enough.** GCC still put the common case behind a
  jump. Moving the rare check to a label after `return` fixed it.
- **GCC hoists loads.** Reading `current_selector` as `volatile` keeps the load
  on the path that needs it.
- **Benchmark without the SD card.** Card stalls hid changes of a few
  milliseconds. The `MD0:` RAM disk copy repeats within 0.1–3 ms.

### Upgrade notes

`assign`, `BANK_PORT`, `BANK_BASE` and `TMS_BASE` are gone. Remove `assign`
from `AUTOEXEC.Z8C`. For other ports or features, set `CTRL_BASE`, `DISK_BASE`,
`ACIA_BASE`, `MSX_KEY_BASE`, `SN76489_PORT`, `MEM_BANK_BASE`, `IOWAIT_RANGE` or
the `FEAT_*` options in [avr.ini].

### Limits

- Narrow J4 ranges (`00-3F`, `80-BF`, `none`) and the nonstandard `0x03` mask
  were tested only in host mocks. J4 was not moved on the board.
- The `sbic` flag test in `debug_loop()` was checked in the disassembly, not
  with another debugger benchmark.
- Clang was missing, so its AVR header check was skipped. AVR GCC checked the
  syntax of `gpio_probe.c` and `avr_uart.c` with warnings as errors.
- Guest wait time from `/IORQ` to `/BUSACK` was not measured. See [Measuring
  guest wait times](#measuring-guest-wait-times).

## Original plan

Measure the operations that the monitor and guests use most. Separate bus
setup, byte loops and the service itself, then speed up the busiest internal
and external I/O paths without breaking any board configuration. The [shared
acceptance checks] and [disk workload] applied.

The shared 512-byte `mem_write_page` loop was moved to the disk work and landed
there in `4f7bf1d`. See its [Rank 3 results].

## Workload

Altair 88-DSK emulation on ports 08h–0Ah was the main benchmark. Every sector
poll, control write and data byte enters `iorq_dispatch` separately, and those
ports are inside the `00h–3Fh` [J4 range] recommended for Rev 6. Three runs at
`f115218` counted these calls while booting and copying `EX.SUB` with `PIP`.

| Operation | Ports | Calls | Total (ms) | Cycles per call |
| --- | --- | ---: | ---: | ---: |
| Control, status and sector polls | `08h`, `09h` | 80,143 | 619.08 | 154.5 |
| Data reads | `0Ah` | 68,089 | 3,075.08 | 903.3 |
| Data writes | `0Ah` | 552 | 16.74 | 606.6 |
| **Total** | `08h–0Ah` | **148,784** | **3,710.90** | **498.8** |

Only about 497 reads, or 1 in 137, load a sector from the card. They take about
0.682 ms each, or 339 ms in total. The other 90% or so of the handler time is
polling, dispatch, buffered bytes and bus handoff. Saving 10 cycles per call
saves about 74.4 ms.

The regular `PIP` copy varied by only 5 ms (3.306–3.311 s). Timing each
dispatch with `BENCHMARK` raised it to 4.484 s (+35.5%), so use regular builds
for whole-command times. The samples are in the disk plan's [diagnostics][disk
diagnostics] and [stock timings].

RomWBW moves blocks by DMA instead. Three host traces agreed on these counts.
Reads and writes are from the AVR's side, and a short transfer is at most 12
bytes.

| Slice, copy | Guest I/O cycles | Bank writes | DMA requests | Transfers | Short | Page spans | Bytes read | Bytes written |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0, K to A | 11,503 | 10,911 | 413 | 1,497 | 957 | 2,051 | 27,148 | 140,372 |
| 0, A to K | 9,363 | 8,832–8,833 | 362 | 1,473 | 985 | 2,045 | 24,591 | 114,104 |
| 3, K to A | 10,420 | 9,928 | 287 | 1,124 | 707 | 1,426 | 26,242 | 75,740 |
| 3, A to K | 8,787 | 8,366 | 216 | 1,040 | 694 | 1,324 | 23,484 | 40,229 |

The earlier traces without seek tracing counted 9,386–9,387 I/O cycles for
slice 0, A to K.

- About 95% of these I/O cycles, 38,037 in all, are bank writes to 78h. They
  reach the AVR only when J4 covers `40h–7Fh` or all ports. Saving 10 cycles on
  each saves at most 19 ms over four copies, close to the 16–34 ms spread of a
  normal copy.
- Short transfers are 63–67% of the total, so setup cost matters even for one
  status byte. Block transfers account for 62–85% of the bytes moved inside
  page transfers.
- Each K to A copy made 131 sequential reads. Each request read a 12-byte
  mailbox and 33 FCB bytes and wrote a 3-byte reply. The 130 successful ones
  also moved a 128-byte record.
- Each return copy made 130 sequential writes with 256 single-byte writes to
  guest RAM. In 126 requests both FCB fields were on the same page. Pairing
  them would save at most 4.3 ms.

The emulator jumps straight to the next event, so polling and bus handoff must
be timed on hardware.

## Trials

Each flash change is from the previous kept build, except Trial A, which starts
from `0230ec0`. [Build sizes] lists every image, including rejected ones.

| Trial | Change | Decision | Flash | Static SRAM |
| --- | --- | --- | ---: | ---: |
| 1 | Direct `DDRx` writes for whole ports; separate `iorq_run_dma` | Kept with 2 | 83,234 (−26) | 4,103 (0) |
| 2 | Cache `halt_mask`; inline the common IRQ check | Kept | 83,240 (+6) | 4,103 (0) |
| 3b | `NOINLINE mem_write_single_page` | Kept | 83,316 (+76) | 4,103 (0) |
| 4 | `FEAT_TIMER_IRQ=0` | Kept (`59975d0`) | 83,112 (−204) | 4,099 (−4) |
| Rank 4 | Pair FCB writes on the same page in `bdos.c` | Skipped | — | — |
| 5a | Skip `device_write` for unknown external ports | Replaced by 5b2 | 83,116 (+4) | 4,099 (0) |
| 5b | Drop `device_observe[]`; shrink `device_write[]` | Rejected | 83,114 (+2) | 4,099 (0) |
| 5b2 | 5b with `NOINLINE tms_save_reg` | Kept (`8631492`) | 83,094 (−18) | 4,099 (0) |
| A | Fixed dispatch, `survey`, detected banking | Kept | 84,980 (+754) | 3,871 (−252) |
| B | `INTERNAL_PORT_MAX`, `GPIOR0` flags, split poll loop | Kept | 84,974 (−6) | 3,870 (−1) |
| Phase 3 | `FEAT_*` names, J4 detection, guards, dispatch cleanup | Kept (`d6fdab0`) | 85,822 (+848) | 3,871 (+1) |

### Phase 1: Polling, short transfers and external ports

**Trial 1.** Writing `DDRx` directly for `GPIO_ALL`, instead of reading it
first, cut `data-turn` from 4.58 to 2.58 cycles. Moving the DMA handoff to
`iorq_run_dma` removed two register pushes and pops from every other dispatch.

Alone, it saved about 8 cycles on Altair control and read calls and 5–8 on
selectors, yet regular `PIP` rose from 3.311 to 3.329 s for the reason given in
[Lessons](#lessons). Trial 2 alone gave 3.260 s and 126.12 cycles for
`selector-in`. Together they gave 3.217 s and 119.08 cycles.

**Trial 2.** Splitting the rare expander update out of `z80_sync_irq`, caching
`halt_mask` and sharing one exit cut the poll loop from about 41 to 22 cycles.

**Trial 3b.** Single-page writes now skip the 11-register frame and indirect
call in `mem_iterate`, saving 52 cycles per `write-byte` (−6.0%). The first
version placed the fast path inside `mem_write16`. GCC then pushed six
registers before every branch to `mem_iterate`, and `write-page` rose 54.7
cycles to 3,219.7.

**Trial 4.** Without timer interrupts, `iorq_dispatch` loses a function-pointer
call and `z80_run` loses a check. The poll loop fell from 22 to 11 cycles (550
ns), and `PIP` fell another 147 ms. `SYS_GET_TIMER` and `SYS_SET_TIMER` return
`flags = 0` when the option is off. Host tests cover both settings. `2e7ef47`
fixed comments and host builds without changing the HEX.

**Rank 4.** Pairing the RC and CR writes was skipped. Its 4.3 ms ceiling for
130 records is lost in the 16–34 ms SD card spread.

**Trial 5.** Unassigned external ports cost 18 cycles for two flash reads and a
null check. This matters for RomWBW bank writes and external chips when J4
covers them. The `MD0:` benchmark was written for this trial and became a
permanent Rev 6 check in `db8121c`.

- 5a cut 78h writes to 3 cycles but left external reads, TMS9918A and SN76489
  at 18.
- 5b cut all external reads and writes to 5–6 cycles, or writes to 3 with
  `FEAT_TMS9918=0`. But GCC inlined the 240-byte switch in `tms_save_reg`,
  which put `iorq_run_dma` beyond the 64-word range of `brne`. The longer
  branch added a cycle to all 148,784 Altair calls, and `PIP` slowed by 5.3 ms.
- 5b2 marked `tms_save_reg` `NOINLINE`. That kept the gain and restored `PIP`.

### Phase 1 linked sizes and Rev 6 results (f115218 baseline)

These are means of three diagnostic runs. The regular `59975d0` times are means
of five runs. [Phase 1 means] adds the Trial 5 builds and the remaining
`8631492` results. The individual Trial 5 samples were not saved in the
repository.

| Metric | `f115218` | Trials 1–3b | `59975d0` | Change from `f115218` |
| --- | ---: | ---: | ---: | ---: |
| `selector-in` (cycles) | 132.15 | 119.09 | 97.08 | −26.5% |
| `selector-out` (cycles) | 137.13 | 121.09 | 99.03 | −27.8% |
| `benchio` command (s) | 0.2125 | 0.1997 | 0.1857 | −12.6% |
| `sys-info` (cycles) | 4,580.1 | 4,523.9 | 4,501.9 | −1.7% |
| 4,096 `SYS_INFO` calls (s) | 1.2750 | 1.2673 | 1.2587 | −1.3% |
| `write-byte` (cycles) | 873.6 | 821.4 | 821.6 | −6.0% |
| `write-record` (cycles) | 2,907.2 | 2,855.6 | 2,854.4 | −1.8% |
| `write-page` (cycles) | 3,168.8 | 3,170.6 | 3,170.4 | +0.05% |
| `floppy-control` (cycles) | 154.5 | 138.40 | 116.43 | −24.6% |
| `floppy-read` (cycles) | 903.3 | 887.46 | 867.28 | −4.0% |
| `floppy-write` (cycles) | 606.6 | 594.24 | 570.13 | −6.0% |
| Altair `PIP` (s) | 3.3110 | 3.2230 | 3.0760 | −7.1% |
| Altair `simh` check (s) | 9.4153 | 9.1987 | 8.8824 | −5.7% |

At `59975d0`, `PIP` stayed within 3.075–3.077 s and `simh` within 8.878–8.894
s. RomWBW copies included three SD card stalls, which raise these means.

| Copy at `59975d0` | Mean (s) | Other runs (s) | Stall (s) |
| --- | ---: | ---: | ---: |
| Slice 0, K to A | 3.2215 | 3.2047–3.2595 | None |
| Slice 0, A to K | 2.7253 | 2.5410–2.5879 | 3.3741, run 3 |
| Slice 3, K to A | 2.6528 | 2.3085–2.3460 | 3.9538, run 4 |
| Slice 3, A to K | 1.7295 | 1.3396–1.5285 | 3.0474, run 3 |

Trial 4 also cut `slice-0-dma-read` from 27,779.8 to 27,623.4 cycles and
`slice-3-dma-read` from 28,090.4 to 27,921.9.

The Trial 5 images compare as follows. `2e7ef47` has the same HEX as `59975d0`,
whose results fill its other columns.

| Metric | `2e7ef47` | 5a | 5b | `8631492` (5b2) |
| --- | ---: | ---: | ---: | ---: |
| External read / write (cycles) | 18 / 18 | 18 / 3 | 5–6 / 6 | 5–6 / 6 |
| `MD0:` slice 0 (s) | 2.9190 | 2.9037 | 2.9085 | 2.9069 (−0.41%) |
| `MD0:` slice 3 (s) | 2.1938 | 2.1810 | 2.1838 | 2.1838 (−0.46%) |
| Altair `PIP` (s) | 3.0760 | — | 3.0813 | 3.0763 (3.071–3.086) |

5a was faster on `MD0:`, whose only external port traffic is writes to 78h. 5b2
was kept because it also speeds up external reads and sound and video ports,
and is smaller.

### Phase 2: Fixed port dispatch, survey, autodetection, and GPIOR0 flags

Before this phase, `ports[256]` took 256 bytes of static SRAM and its tables
and `assign` took 479 bytes of flash. Table lookup cost 25 cycles for an
internal port and 10 for an external one. Returning the data byte cost 6
cycles, only for the debugger and mocks. Testing `watch_flag` and `mask` used 6
of the 11 polling cycles, and testing `dma_function` cost 6 cycles per
dispatch.

**Trial A** made these changes.

- Fixed port numbers, checked at compile time for wraparound, replaced the
  tables, `io_devices.h` and `assign`.
- `mem_detect()` probes for two-window RAM at 78h first, then four-window
  ROM/RAM at 78h–7Ch, then 64K. `mem_limit()` replaced `IHEX_LIMIT`.
- `survey` marks detached serial ports `(unattached)` and lists unknown ports
  that answer reads as `extern`.
- The last data byte moved to `iorq_last_data`, and larger handlers moved to
  `NOINLINE` helpers. `iorq_dispatch()` was 234 bytes with no stack spills.

It cut both selectors to about 72 cycles, but writes to 78h now ran through
every internal port check. `MD0:` copies slowed from 2.8576 to 2.8642 s and
from 2.1845 to 2.1899 s.

**Trial B** fixed that regression. Writes above `INTERNAL_PORT_MAX` (`0x17` on
stock) skip the internal checks, cutting 78h decoding from 18–21 cycles to 10.
The original record doesn't say how these counts relate to the 5–6 cycles in
Trial 5.

[avr_flags.h] moved `watch_flag` and `dma_pending` into `GPIOR0`, or `GPR.GPR0`
on the AVR128DB64, where one instruction tests or changes a bit. Testing `mask`
once, outside the loop, left 5 polling cycles with no mask and 6 with one
(250–300 ns). `PIP` was 43.9 ms faster than `0230ec0` (−2.43%).

The [SIMH pseudo-device] changed from `assign` to a compile-time option at the
same time. That `FEAT_SIMH` option was later renamed `FEAT_SIMH_PSEUDO` and
turned on by default.

### Phase 3: Flag normalization, J4 autodetection, and dispatch codegen

**J4 detection.** Rev 5 and 6 boards probe J4 only when `IOWAIT_RANGE` is
`IOWAIT_ALL`. An unknown pattern counts as all ports, so `survey` and dispatch
always agree. Rev 3 and 4 boards and narrower settings use a compile-time
range. `survey` marks software peripherals outside the range `(disabled)`, and
`SYS_INFO` stops advertising them.

**Feature list.** Four versions were built. Printing one sorted option per line
from `about features` avoided the code to wrap lines.

| Version | Flash | HEX |
| --- | ---: | --- |
| Wrapped list inside `survey` | 85,964 | `7c57634527d7` |
| Separate `feature` command (−228) | 85,736 | `50269e6d1d82` |
| `about features`, sorted, with subfeatures under their parents | 85,824 | `4e1fd4254ceb` |
| Final, with `Memory:` before `I/O wait:` in `survey` | 85,822 | `8715b0bdab1a` |

The original record doesn't say why `about features` replaced the smaller
`feature` command.

**Dispatch.** `iorq_dispatch()` no longer contains `#if`. Macros and inline
helpers select the features. The volatile read of `current_selector` saves 2
cycles on reads of other ports. Moving narrow J4 checks after `return` saves 1
cycle on reads and writes when J4 covers all ports. The final function is 348
bytes with no stack spills.

### Phases 2–3 Rev 6 results

These are means of three runs. [Phase 2 and 3 samples] has every run and every
operation, including RomWBW copies.

| Metric | `0230ec0` | Trial A | Trial B | Final | Change |
| --- | ---: | ---: | ---: | ---: | ---: |
| `selector-in` (cycles) | 99.07 | 72.05 | 67.31 | 69.05 | −30.3% |
| `selector-out` (cycles) | 101.07 | 72.04 | 69.81 | 73.05 | −27.7% |
| `sys-info` (cycles) | 3,181.18 | 3,109.05 | 3,112.31 | 3,084.16 | −3.1% |
| `port-in` (cycles) | 334.22 | 334.74 | 334.61 | 331.44 | −0.8% |
| `port-out` (cycles) | 361.18 | 360.00 | 360.24 | 357.20 | −1.1% |
| `read-window` (cycles) | 3,315.53 | 3,315.63 | 3,315.76 | 3,099.41 | −6.5% |
| `write-window` (cycles) | 3,567.51 | 3,567.26 | 3,568.61 | 3,351.76 | −6.0% |
| Altair `PIP` (s) | 1.8065 | 1.7909 | 1.7626 | 1.7706 | −1.99% |
| Altair `TYPE` (s) | 0.5540 | 0.5508 | 0.5416 | 0.5451 | −1.61% |
| Altair boot (s) | 0.6406 | 0.6378 | 0.6312 | 0.6325 | −1.26% |
| `MD0:` slice 0 (s) | 2.8576 | 2.8642 | 2.8494 | 2.8546 | −0.10% |
| `MD0:` slice 3 (s) | 2.1845 | 2.1899 | 2.1786 | 2.1820 | −0.11% |
| `savebin` (s) | 0.2009 | 0.1937 | 0.1906 | 0.1908 | −5.0% |
| `savehex` (s) | 1.8248 | 2.2046 | 1.8386 | 1.8209 | −0.2% |

- The final J4 test adds 1.74 and 3.24 cycles to the selectors compared with
  Trial B. It also costs 8.0 ms on `PIP` and 5.2 and 3.4 ms on `MD0:`. All
  remain faster than `0230ec0`.
- The window gain comes from computing the bank address without shifts in
  `mem_bank_addr()`.
- The Trial A `savehex` mean includes one 2.9800 s SD card stall.
- The ranges for `savebin` and `bdostest` overlap between builds, so don't read
  their differences as gains. Other bank, page, record and block tests stayed
  within about 5 cycles of `0230ec0`.

## Bus signal timings

Three board runs at `f115218` timed each operation 128 times. One cycle is 50
ns at 20 MHz. Loop and timer overhead is included, and an empty interval
averaged 0.19 cycles.

| Operation | Cycles |
| --- | ---: |
| Read / write low address or data | 1.57 / 1.58 |
| Read / write high address | 209.92 / 220.57 |
| Read / write full address | 212.57 / 221.58 |
| Read `/WAIT`, `/BUSRQ`, `/BUSACK`, `/RD`, `/WR` or IOX interrupt | 2.57 |
| Read `/MREQ` / `/IORQ` | 210.94 / 210.57 |
| Assert and release `/MREQ` | 460.15 |
| Pulse `/RD` or `/WR` | 4.57 |
| Change data direction twice (2.58 from `59975d0`) | 4.58 |

The high address, `/MREQ` and `/IORQ` go through the SPI expander, so they cost
more than 200 cycles. The [integrated samples] include later builds.

An [earlier probe][early samples] gave similar results after subtracting the
empty interval. Discard its 13.99-cycle `/BUSRQ` result. The test itself
spilled registers to the stack. The integrated test uses a byte operand
instead.

A pilot at `7e0fc5d` checked the `SYS_INFO` loop with 4,096 requests per batch.

| Where | Three runs | Mean |
| --- | ---: | ---: |
| Host, i5-8400, GCC 16.2.1 `-O1` | 43.396–44.234 µs per request | 43.705 µs |
| Rev 6, 10 MHz Z80, UART0 at 115,200 baud | 1.269700–1.269787 s per batch | 1.269757 s |

Host dispatch took 159.7 ns for a selector write, 168.3 ns for a read and 588.0
ns for `SYS_INFO`. The diagnostic code added 3,034 bytes of flash and 19 of
static SRAM to that build. Without `BENCHMARK`, the HEX was unchanged
(`cbeb0bb5e55d`).

## Verification

- **Host.** The host checks and integration suites passed for each phase, with
  62 Python tests in Phase 1 and 71 host tests at the end. They cover both
  timer settings, J4 detection, `SYS_INFO` reporting and address limits.
- **Builds.** Rev 6 built with the options listed in [Build sizes], and Rev 4
  passed syntax checks. The Doxygen audit passed for all seven profiles.
- **Disassembly.** `iorq_dispatch()` had no stack spills, and rare J4 checks
  came after `ret`. Every shared flag used a single bit instruction.
- **Board, Phase 1.** Five regular and three `--timed-smoke` runs passed at
  `59975d0`. At `8631492`, three regular, three `--benchmark` and three `MD0:`
  runs per slice passed.
- **Board, Phases 2–3.** Three regular and three diagnostic runs passed for
  each of Trials A and B and the final build. The regular final runs took 127.8
  s, or 150.588 s with upload. `survey` reported 512K banked RAM and
  `I/O wait: 00-FF`, and `about features` listed 20 options.

The original Trial B record used `-DSST_FLASH=1`. Phase 3 renamed that option
`FEAT_SST_FLASH`.

### Measuring guest wait times

Without DMA, [`iorq_dispatch`][io.c] can return before the Z80 regains the bus.
Neither whole-command times nor AVR dispatch times isolate the guest's wait.

Use a logic analyzer to capture from `/IORQ` assertion to the rising edge of
`/BUSACK`. Measuring `/WAIT` alone misses the [DMA transfer], because `/BUSRQ`
releases `/WAIT` before the AVR takes the bus.

### Data files

- [Build sizes], [Phase 1 means] and [Phase 2 and 3 samples]
- [Port counts] by port, direction, DMA opcode and BDOS function
- [Transfer sizes] by request, direction, low address byte and length
- [Workload totals] from both sets of host traces
- [Early samples] and [integrated samples] of bus signals. The [shared run log]
  describes the runs.
- [Seek traces][seek traces] from the disk work

[avr_flags.h]: ../../../../../firmware/lib/avr/avr_flags.h
[avr.ini]: ../../../../../firmware/avr.ini
[Build sizes]: iorq-optimization/builds.csv
[Custom firmware]: ../../../../guides/custom-firmware.md
[debugger]: debugger-optimization.md
[disk diagnostics]: disk-io-optimization/diagnostics.csv
[Disk I/O]: disk-io-optimization.md
[disk workload]: disk-io-optimization.md#current-baseline
[DMA transfer]: ../../../firmware-architecture.md#guest-io-dispatch-and-dma-handoff
[Early samples]: iorq-optimization/primitives.csv
[Firmware builds]: ../../../firmware-build.md
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/firmware/iorq-optimization.md
[integrated samples]: iorq-optimization/diagnostics.csv
[io.c]: ../../../../../firmware/lib/bus/io.c
[J4 range]: ../../../../reference/classic-jumpers.md#j4-io-wait-address
[Phase 1 means]: iorq-optimization/phase-1-means.csv
[Phase 2 and 3 samples]: iorq-optimization/phase-2-3-samples.csv
[Port counts]: iorq-optimization/dispatch.csv
[Rank 3 results]: disk-io-optimization.md#rank-3-results
[seek traces]: disk-io-optimization/host-seeks.csv
[shared acceptance checks]: firmware-optimization.md#choose-and-verify-a-code-optimization
[shared run log]: firmware-optimization.md#supporting-evidence
[SIMH pseudo-device]: simh-pseudo-device.md
[stock timings]: disk-io-optimization/stock.csv
[Transfer sizes]: iorq-optimization/transfers.csv
[Workload totals]: iorq-optimization/workload.csv
