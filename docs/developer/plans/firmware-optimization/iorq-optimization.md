# IORQ and bus transfer optimization

**Open · 2026-12-19.** Core Order 1 work is complete: Trials 1–4
(`59975d0`, `FEAT_TIMER_IRQ=0` default; CI follow-up `2e7ef47`) and
external-port Trial 5b2 (`8631492`), using
[accepted flags](avr-compiler-flags.md#selection-record). Regular Rev 6
firmware dropped to `83,094 B` flash (`−166 B` vs `f115218`) and `4,099 B`
static SRAM (`−4 B`), cutting regular Altair `PIP` by `7.1%` (`3.076 s`),
`simh` by `5.8%` (`8.873 s`), `floppy-control` by `24.6%`,
`selector-in`/`out` by `25.8%`/`27.0%`, and external port dispatch on
All-IORQ setups to `5–6` AVR cycles. Reopened for follow-up experiments
against the current Rev 6 baseline (`e469503`, `24547a9e20ba`).

**Next.** Replace soft ports (`ports[256]` and runtime `assign`) with fixed
I/O port dispatch (reclaims `256 B` static SRAM, ~350–500 B flash and
~11–18 AVR cycles/dispatch), then evaluate `GPIOR0` poll/DMA bit flags and
`iorq_last_data`.

## Open follow-up experiments

Three follow-ups were identified during Order 1 disassembly inspection or
moved back from [Code size optimization](code-size-optimization.md). Rank 1
is committed; Ranks 2–3 are optional smaller tweaks.

| Rank | Experiment | Potential payoff | Effort |
| ---: | --- | --- | --- |
| 1 | Replace soft ports with fixed I/O port dispatch | Reclaims `256 B` static SRAM (`ports[256]`) and ~350–500 B flash (`device_read[]`, `device_write[]`, `block_width[]`, `device_name[]`, `iorq_assign`, `assign` CLI), plus ~11–18 AVR cycles/dispatch (~2.5–4% Altair `PIP`, ~3–5 cycles on external `78h` writes) | Moderate. Remove `assign` CLI, replace `ports[256]` with `switch (addr)`, gate ACIA via `acia_attached()`, update `BENCHMARK`/runner/docs/mocks. |
| 2 | `GPIOR0` bit flags (`watch_flag`, `dma_pending`) and `mask == 0` loop split | Cuts `/WAIT` polling from `11` to `~6–7` AVR cycles (`300–350 ns`), replaces `lds` + `cpse` with `sbic` on every `debug_loop()` falling edge, and trims `~3–4` cycles from non-DMA dispatch (~25–48 ms combined on Altair) | Low–Moderate. Portability macro for ATmega1284P `GPIOR0`, AVR128DB64 `GPR.GPR0`, and host fallback. |
| 3 | Replace `iorq_dispatch()` return value with `iorq_last_data` | Eliminates `push/pop r28` + `mov`×2 (`6` cyc) in favor of a `2`-cycle `sts` (`~4` cycles/dispatch net, ~20 ms on Altair `PIP`, `1 B` SRAM) | Low. Best evaluated alongside Rank 1. |

1. **Fixed I/O port dispatch.** In
   [lib/bus/io.c](../../../../firmware/lib/bus/io.c) and
   [src/io.c](../../../../firmware/src/io.c), `ports[256]` uses `256 B` of
   static SRAM (6.2% of the `8631492` total) and `device_read[]`,
   `device_write[]`, `block_width[]`, `device_name[]` and `iorq_assign`
   total `479 B` of flash before `iorq_list` and `cli_assign`. Dispatching
   internal ports through `ports[addr]` and PROGMEM pointers costs 25 AVR
   cycles per read or write (10 cycles on external ports).
   - **Dispatch replacement.** Remove `ports[256]`, `device_read[]`,
     `device_write[]`, `block_width[]`, `device_name[]`, `iorq_assign`,
     `iorq_list`, `iorq_find`, `iorq_deviceid` and the `io_devices.h` table
     machinery, replacing them with a fixed `switch (addr)` in
     `iorq_dispatch()`. This supersedes Trial 5b2's `device_write[]` split
     (preserving Trial 5b2's outcome in `## Outcome` below) while keeping
     `NOINLINE` on `tms_save_reg()` and
     `#if FEAT_TMS9918 && defined(TMS_BASE)`.
     Avoid inlining large handlers into `iorq_dispatch` (see the
     [Trial 5b branch-range finding](#rejected-trials-deviations-and-skipped-checks)).
   - **Remove `assign` completely.** Drop `cli_assign()` from
     [src/io.c](../../../../firmware/src/io.c) (keeping `cli_in`, `cli_out`
     and `cli_tmsreg`) and remove `assign` from
     [cli_commands.h](../../../../firmware/src/cli_commands.h). Update
     [cli_mock_test.c](../../../../firmware/test/cli_mock_test.c),
     [checks.py](../../../../firmware/test/rev6/checks.py) (`monitor()`
     preflight), [monitor-commands.md](../../../reference/monitor-commands.md)
     and [hardware-validation.md](../../hardware-validation.md). Document
     the breaking CLI change and upgrade path: users needing non-default
     port maps configure build-time port macros in `board_config.h` /
     `avr.ini` and remove `assign` lines from `AUTOEXEC.Z8C`.
   - **Dynamic hardware and `acia` handling.** Drop the boot-time 256-port
     read collision probe from `iorq_init()`, leaving `tms_detect()`
     (storing a 1-byte `tms_reg_port`, or `0xff` when absent) and
     `acia_init()`. In [acia.c](../../../../firmware/lib/emulation/acia.c),
     remove `iorq_find`/`iorq_assign` calls and gate `ACIA0..3` port cases
     in `iorq_dispatch()` with `acia_attached(unit)` (or a cached bitmask)
     so unattached ACIA ports fall through to the external/pull-up path
     without shadowing real hardware UARTs.
   - **`BENCHMARK` dispatch hooks.** Update `#ifdef BENCHMARK` in
     [io.c](../../../../firmware/lib/bus/io.c) and
     [benchmark.c](../../../../firmware/src/benchmark.c) so
     `bench_dispatch()` keys off `addr` (or maps `addr` only when
     `BENCHMARK` is enabled), keeping `--benchmark` and `--timed-smoke`
     (`selector-*`, `floppy-*`, `sys-info`) unchanged.
   - **Cross-plan note.**
     [SIMH pseudo-device](../firmware-features/simh-pseudo-device.md) has
     been updated to use compile-time flags (`FEAT_SIMH=0` on `FEh`,
     `FEAT_SIMH_HDSK=0` on `FDh`) instead of runtime `assign`.
2. **`GPIOR0` bit flags and `mask == 0` loop split.** In
   [z80.c](../../../../firmware/lib/bus/z80.c), checking SRAM `watch_flag`
   and `if (!mask)` takes `6` of the `11` idle `/WAIT` poll cycles. Moving
   `watch_flag` to a `GPIOR0` bit (`sbic` = `1–2` cycles) and splitting
   `mask == 0` from `mask != 0` drops polling toward `6–7` AVR cycles
   (`300–350 ns`, ~10–18 ms on Altair). Because
   [Debugger optimization](../complete/firmware/debugger-optimization.md#outcome)
   also polls `watch_flag` in `debug_loop()`, moving it to `GPIOR0`
   automatically replaces `lds` + `cpse` with `sbic` on every falling clock
   edge during software-clock debugging. Similarly, checking a 1-bit
   `GPIOR0` `dma_pending` flag instead of the 2-byte `dma_function` pointer
   in `iorq_dispatch()` (`lds`×2 + `or` + `brne` = `6` cycles) saves `~3–4`
   cycles per non-DMA dispatch (~15–30 ms on Altair). Wrap the flag access
   in a portability macro covering ATmega1284P `GPIOR0`, AVR128DB64
   `GPR.GPR0` and a plain `uint8_t` host fallback.
3. **Replace `iorq_dispatch()` return value with `iorq_last_data`.**
   [iorq_dispatch()](../../../../firmware/lib/bus/io.c) currently saves
   and restores `r28` (`push`/`pop` + `mov`×2, `6` cycles) solely to return
   `data` to `debug_loop()` in [z80.c](../../../../firmware/lib/bus/z80.c)
   (for `watch iord`/`iowr`; `bus_status()` already captures `IOWR` bytes
   before dispatch) and to host mocks. Writing `iorq_last_data = data;`
   (`sts`, `2` cycles) and making `iorq_dispatch()` return `void` saves
   `~4` cycles/dispatch (~20 ms on Altair `PIP`) for `1 B` SRAM. Update
   `debug_loop()` to read `iorq_last_data` on `IORD` and adjust the mocks
   in [io_mock_test.c](../../../../firmware/test/io_mock_test.c) and
   [control_mock_test.c](../../../../firmware/test/control_mock_test.c).
   Evaluating Rank 3 right on top of (or alongside) Rank 1 checks `r28`
   spills and 64-word `brne` branch distances once on the new
   `switch (addr)` layout.

**Verification.** Run host mocks (`cli_mock_test`, `acia_mock_test`,
`io_mock_test`, `control_mock_test`), `pio run -e host -t check`, and
`pio run -e host -t integration` (covering ACIA attach/detach, unassigned
`FFh` reads and external ports). Build Rev 6 defaults plus
`-DFEAT_TMS9918=0` and `-DFEAT_SIMH_FLOPPY=0`, keep cold helpers
`NOINLINE`, and run `docs/audit_doxygen.py` and `docs/check_links.py`.
Compare linked flash and static SRAM deltas plus 3-run regular Rev 6
`MD0:`, Altair `PIP`, `simh`, `benchio` and `bench` means against the
current baseline. Separately, see
[Optional follow-up on guest wait times](#optional-follow-up-on-guest-wait-times)
for checking the non-DMA `/IORQ` → `/BUSACK` handoff with a logic analyzer
before altering any clock or pin timing.

## Outcome

All four high-payoff internal IORQ/bus experiments (`FEAT_TIMER_IRQ=0` by
default) plus external-port Trial 5b2 landed across `59975d0`, `2e7ef47` and
`8631492` against the `f115218` Rev 6 baseline (`4ce8bc49d0f2` regular,
`3ff0defed5d2` diagnostic). Only Rank 4 (paired FCB writes in `bdos.c`) was
skipped, and the shared 512-byte `mem_write_page` loop later landed in
[Disk I/O optimization](disk-io-optimization.md#rank-3-results)
(`4f7bf1d`).

### Executive summary

Optimizations 1–5 target two distinct layers: tightening every AVR poll and
dispatch cycle on the Z80 bus, and cutting call overhead on common DMA and
external-port paths. Because the AVR checks `/WAIT` on every I/O cycle that
matches jumper J4, shaving single AVR cycles inside `z80_run` and
`iorq_dispatch` multiplies directly across busy byte-I/O workloads while
reclaiming `166 B` of Rev 6 flash (`83,260` to `83,094 B`) and `4 B` of
static SRAM (`4,103` to `4,099 B`).

- **Noticeable in normal usage (byte-I/O workloads: #4, #2 and #1).**
  Gating the 50 Hz DMA timer `/INT` signal behind `FEAT_TIMER_IRQ=0` (#4)
  removed `irq_sync_function` from `iorq_dispatch` and the pending-IRQ branch
  from `z80_run`, halving the `/WAIT` poll loop from `22` to `11` AVR cycles
  (`550 ns` at `20 MHz`) on top of Trial 2's initial drop from ~41 to `22`
  cycles (`static NOINLINE z80_apply_irq`, cached `halt_mask`). Pairing that
  tighter loop with Trial 1's constant `GPIO_ALL` direction specialization
  and cold `iorq_run_dma` extraction eliminated stack spills on every
  non-DMA port cycle and halved data-bus turnarounds (`4.58` to `2.58`
  cyc/op). On Altair 88-DSK emulation (~148,784 internal dispatches per
  boot and copy), these three changes compound into a perceptible speedup:
  regular Altair `PIP` dropped `7.1%` (`−235 ms`, `3.311` to `3.076 s`),
  `TYPE` dropped `6.4%` (`−68 ms`), `boot1+dir` dropped `5.1%` (`−126 ms`),
  and the full `simh` check dropped `5.8%` (`−542 ms`, `9.415` to `8.873 s`).
  More than half of the end-to-end Altair `PIP` gain (`−147 ms` of `−235 ms`)
  comes from `FEAT_TIMER_IRQ=0` alone.
- **Hidden on SD-backed RomWBW, clear on pure I/O and All-IORQ peripherals
  (#3b and #5b2).** SD-backed RomWBW copies spend over 95% of wall time in
  FatFs, SD SPI transfers and `f_sync` stalls (16–34 ms normal spread plus
  occasional multi-second spikes), so bus savings rarely stand out there.
  Even so, Trial 3b (`static NOINLINE mem_write_single_page`) bypassed
  `mem_iterate`'s indirect call and 11-register frame on short single-page
  writes, cutting ~52 AVR cycles (`−6.0%` `write-byte`, `−1.8%`
  `write-record`) and speeding up the 4,096-call `SYS_INFO` batch (`bench`)
  by `1.3%` (`−16.3 ms`). Trial 5b2 removed `device_observe[]`, narrowed
  `device_write[]` to internal devices, and kept `tms_save_reg()`
  `NOINLINE`, dropping external reads and writes from `18` to `5–6` AVR
  cycles (`3` cycles with `FEAT_TMS9918=0`) while saving another `−18 B`
  flash and keeping Altair internal dispatches unpenalized. On SD-free
  RomWBW `MD0:` (`B:→B:`) RAM-disk copies—where 38,000+ bank-register writes
  to port `78h` reach `iorq_dispatch` under J4 set to *All I/O
  addresses*—Trial 5b2 delivers a steady `0.41%–0.46%` speedup (`−10` to
  `−12 ms`), and on high-rate TMS9918 VRAM or SN76489 audio writes it saves
  ~12 AVR cycles (`0.6 µs`) per port access.

### What changed (`59975d0`, `2e7ef47`, `8631492`)

1. **Trial 1 ([avr_gpio.h](../../../../firmware/lib/avr/avr_gpio.h), [io.c](../../../../firmware/lib/bus/io.c)).**
   Specialized ATmega1284P `GPIO_OUTPUT` and `GPIO_INPUT` for constant
   `GPIO_ALL` (`0xff`) to write `DDRx` directly instead of read-modify-write,
   halving `data-turn` from `4.58` to `2.58` cycles/op. Extracted the cold
   DMA handoff in `iorq_dispatch` into
   `static NOINLINE void iorq_run_dma(void)` and deferred
   `DATA_WRITE(UNASSIGNED_PORT_VALUE)` out of the internal-read fast path,
   removing `push/pop r16,r17` on every non-DMA dispatch.
2. **Trial 2 ([z80.c](../../../../firmware/lib/bus/z80.c)).** Split
   the cold expander update out of `z80_sync_irq` into
   `static NOINLINE void z80_apply_irq(uint8_t)` and added
   `static inline __attribute__((always_inline)) void`
   `z80_sync_irq_inline(void)`.
   Cached `const uint8_t mask = halt_mask;` in `z80_run` and unified the
   `report_signals()` exit, cutting the `/WAIT` poll loop from ~41 to
   `22` AVR cycles.
3. **Trial 3b ([memory.c](../../../../firmware/lib/bus/memory.c)).**
   Extracted `static NOINLINE void mem_write_single_page(uint16_t addr,`
   `const void* buf, uint8_t endlo)` so single-page writes in `mem_write16`
   tail-jump around `mem_iterate`'s 11-register frame and indirect call
   while multi-page writes tail-jump straight to `mem_iterate`.
4. **Trial 4 (`FEAT_TIMER_IRQ=0`, [emulation_config.h](../../../../firmware/lib/emulation/emulation_config.h), [avr.ini](../../../../firmware/avr.ini), [dma.c](../../../../firmware/lib/emulation/dma.c), [io.h](../../../../firmware/lib/bus/io.h), [io.c](../../../../firmware/lib/bus/io.c), [z80.c](../../../../firmware/lib/bus/z80.c)).**
   Disabled 50 Hz DMA timer `/INT` delivery by default while keeping the
   50 Hz free-running `ticks`, `secs`, and `subtick` counters active
   (`SYS_GET_TIMER` and `SYS_SET_TIMER` return `flags = 0` when disabled).
   Eliminating `irq_sync_function` from `iorq_dispatch` and the IRQ check
   from `z80_run` cut the `/WAIT` poll loop from `22` to `11` AVR cycles
   (`550 ns` at `20 MHz`), saved `204 B` flash and `4 B` SRAM over Trial
   3b, and enabled dual-mode host tests (`io-timer-irq`, `dma-timer-irq`)
   plus updated documentation. Follow-up `2e7ef47` added missing Doxygen
   `@param` tags on `mem_write_single_page` and `z80_apply_irq` and set
   `FEAT_TIMER_IRQ=1` in host integration builds without changing the linked
   Rev 6 HEX (`c8941eb3023f`).
5. **Trial 5b2 (`8631492`, [io.c](../../../../firmware/lib/bus/io.c), [tms9918.c](../../../../firmware/lib/peripherals/tms9918.c)).**
   Removed `device_observe[]` and narrowed `device_write[]` to internal
   devices (`< EXT_UNKNOWN`). In `iorq_dispatch`, external reads sample the
   bus in `5–6` cycles after `DATA_WRITE(UNASSIGNED_PORT_VALUE); _NOP();`,
   external writes branch around the PROGMEM table on `devid < EXT_UNKNOWN`,
   and `EXT_TMS_REG` hooks (`tms_save_status`, `tms_save_reg`) dispatch
   directly under `#if FEAT_TMS9918 && defined(TMS_BASE)`. Marked
   `tms_save_reg()` `NOINLINE` so `iorq_dispatch` stays compact and keeps
   `iorq_run_dma` within 64-word `brne` branch range.

### Linked sizes and Rev 6 hardware results

| Build | Regular flash | Δ vs `f115218` | Static SRAM | Δ | Regular HEX |
| --- | ---: | ---: | ---: | ---: | --- |
| Baseline (`f115218`) | 83,260 | 0 | 4,103 | 0 | `4ce8bc49d0f2` |
| Trial 1 (`avr_gpio.h` + `io.c`) | 83,234 | −26 | 4,103 | 0 | `bbfeee1a8576` |
| Trial 1 + 2 (`+ z80.c`) | 83,240 | −20 | 4,103 | 0 | `455f8680fe7c` |
| Trial 2 alone (`z80.c` only) | 83,266 | +6 | 4,103 | 0 | `a831672e1eb0` |
| Trial 3b (`FEAT_TIMER_IRQ=1`) | 83,316 | +56 | 4,103 | 0 | `f070174f6264` |
| Trials 1–4 (`59975d0`, `IRQ=0`) | 83,112 | −148 | 4,099 | −4 | `c8941eb3023f` |
| Trial 5a (rejected) | 83,116 | −144 | 4,099 | −4 | `420ee220891f` |
| Trial 5b inlined (rejected) | 83,114 | −146 | 4,099 | −4 | `084722522eaf` |
| **Accepted (`8631492`, `+ Trial 5b2`)** | **83,094** | **−166** | **4,099** | **−4** | **`9dc7de36025a`** |

The `8631492` diagnostic image (`52c89a3ed40d`) uses `96,318 B` flash
(`−192 B` vs `f115218` at `96,510 B`, `−12 B` vs `59975d0`/`2e7ef47` at
`96,330 B`) and `4,282 B` static SRAM (`−4 B` vs `4,286 B`). Building
Rev 6 with `-DFEAT_TMS9918=0` drops regular size to `80,692 B` flash and
`4,069 B` static SRAM and folds the external write path to `3` AVR cycles.
Hardware figures below first compare 3-run `f115218` and `Trial 1+2+3b`
means against `59975d0` (`3×` diagnostic `--benchmark` and `--timed-smoke`,
`5×` regular `run` on `/dev/ttyUSB0`):

| Metric | `f115218` baseline | `Trial 1+2+3b` (`IRQ=1`) | `59975d0` (`IRQ=0`) | Change vs `f115218` |
| --- | ---: | ---: | ---: | ---: |
| `selector-in` (cyc/op) | 132.15 | 119.09 | **97.08** | −35.1 (−26.5%) |
| `selector-out` (cyc/op) | 137.13 | 121.09 | **99.03** | −38.1 (−27.8%) |
| `benchio` cmd (s) | 0.2125 | 0.1997 | **0.1857** | −26.8 ms (−12.6%) |
| `sys-info` (cyc/op) | 4,580.1 | 4,523.9 | **4,501.9** | −78.2 (−1.7%) |
| `bench` 4,096× `SYS_INFO` (s) | 1.2750 | 1.2673 | **1.2587** | −16.3 ms (−1.3%) |
| `write-byte` (cyc/op) | 873.6 | 821.4 | **821.6** | −52.0 (−6.0%) |
| `write-record` (cyc/op) | 2,907.2 | 2,855.6 | **2,854.4** | −52.8 (−1.8%) |
| `write-page` (cyc/op) | 3,168.8 | 3,170.6 | **3,170.4** | +1.6 (+0.05%) |
| `data-turn` (cyc/op) | 4.58 | 2.58 | **2.58** | −2.00 (−43.7%) |
| `floppy-control` (cyc/op) | 154.5 | 138.40 | **116.43** | −38.1 (−24.6%) |
| `floppy-read` (cyc/op) | 903.3 | 887.46 | **867.28** | −36.0 (−4.0%) |
| `floppy-write` (cyc/op) | 606.6 | 594.24 | **570.13** | −36.5 (−6.0%) |
| Regular Altair `PIP` (s) | 3.3110 | 3.2230 | **3.0760** | −235 ms (−7.1%) |
| Regular Altair `simh` (s) | 9.4153 | 9.1987 | **8.8824** | −533 ms (−5.7%) |
| Regular `boot1+dir` / `TYPE` (s) | 2.4733 / 1.0720 | 2.4217 / 1.0440 | **2.3500 / 1.0048** | −123 ms / −67 ms |

Across five regular `59975d0` runs, Altair `PIP` stayed within
`3.075–3.077 s` and `simh` within `8.878–8.894 s`. RomWBW K→A copies
averaged `3.2215 s` (`3.2047–3.2595 s`) on slice 0 and `2.6528 s` on
slice 3 (four clean runs `2.3085–2.3460 s`; run 4 hit a `3.9538 s` SD
stall); A→K averaged `2.7253 s` (`2.5410–2.5879 s` clean; run 3 hit
`3.3741 s`) and `1.7295 s` (`1.3396–1.5285 s` clean; run 3 hit
`3.0474 s`). On diagnostic `--timed-smoke`, `slice-0-dma-read` dropped
from `27,779.8` (`Trial 1+2`) to `27,623.4` cyc/op and `slice-3-dma-read`
from `28,090.4` to `27,921.9` cyc/op.

### External port follow-up (All-IORQ J4 and MD0:)

On Rev 6 boards with J4 selecting *All I/O addresses* (or `40h–7Fh`),
RomWBW bank writes to port `78h` (`EXT_UNKNOWN`, ~38,037 dispatches across
all four smoke copies) and external chips such as TMS9918 (`EXT_TMS_RAM`,
`EXT_TMS_REG`) and SN76489 (`EXT_SN76489`) enter `iorq_dispatch`.
Before `8631492`, every unassigned external read or write paid two `lpm`
loads plus a `NULL` branch from `device_observe[]` or `device_write[]`
(`18` AVR cycles).

To measure external dispatch and bank-switching gains without SD card write
variance (`16–34 ms` normal spread), we added an SD-free RomWBW `MD0:`
(`B:→B:`) RAM-disk copy benchmark (initially prototyped in
`scratch/iorq-opt/bench_md0.py` and promoted into permanent Rev 6 runner
checks in `db8121c`): boot slices 0 and 3, clear `B:` (`B:CLRDIR B:`),
copy `PIP.COM` from `A:` once, assemble a 464-record (~58 KiB) `SRC.BIN`
inside `B:`, run one warmup `PIP COPY.BIN=SRC.BIN[O]`, then time three
copies purely inside `B:` (`ERA` between runs; `0.1–3 ms` spread across
runs). Three trials compared against `2e7ef47` (`c8941eb3023f`) on
`/dev/ttyUSB0`:

- **Trial 5a (`devid != EXT_UNKNOWN` guard on `device_write` only).** Cut
  `EXT_UNKNOWN` (`78h`) writes to `3` AVR cycles (`MD0:` `−15.3` / `−12.8 ms`),
  but left external reads and non-`EXT_UNKNOWN` peripherals (`EXT_TMS_RAM`,
  `EXT_SN76489`) at `18` cycles and kept `device_observe[]` (`+4 B` flash).
- **Trial 5b inlined.** Removed `device_observe[]` and narrowed
  `device_write[]` to internal devices, cutting external reads to `5–6`
  cycles and external writes (`78h`, `EXT_TMS_RAM`, `EXT_SN76489`) to `6`
  cycles (`3` with `FEAT_TMS9918=0`). However, GCC inlined `tms_save_reg`'s
  240-byte switch into `iorq_dispatch`, pushing `iorq_run_dma` out of
  64-word `brne` range (`breq +2; rjmp +336`) and slowing regular Altair
  `PIP` by `+5.3 ms` (`3.0813 s`).
- **Trial 5b2 (`8631492`, accepted).** Kept `NOINLINE` on `tms_save_reg` in
  `tms9918.c`, restoring `brne .+100 <iorq_run_dma>`, reclaiming `−18 B`
  flash vs `2e7ef47`, preserving `MD0:` gains, and restoring Altair `PIP`
  (`3.0763 s`, runs 1–2 `3.071–3.072 s`).

| Metric (3-run Rev 6 means) | `2e7ef47` | Trial 5a | Trial 5b inlined | **`8631492` (`5b2`)** |
| --- | ---: | ---: | ---: | ---: |
| Regular flash (B) | 83,112 | 83,116 (+4) | 83,114 (+2) | **83,094 (−18)** |
| External read / write (`78h`, cyc) | 18 / 18 | 18 / 3 | 5–6 / 6 | **5–6 / 6** (`3` if `!TMS`) |
| `MD0:` slice 0 `B:→B:` (s) | 2.9190 | 2.9037 (−15.3 ms) | 2.9085 (−10.5 ms) | **2.9069 (−12.1 ms, −0.41%)** |
| `MD0:` slice 3 `B:→B:` (s) | 2.1938 | 2.1810 (−12.8 ms) | 2.1838 (−10.0 ms) | **2.1838 (−10.0 ms, −0.46%)** |
| `selector-in` / `out` (cyc/op) | 97.08 / 99.03 | 97.28 / 102.32 | 97.09 / 101.16 | **98.06 / 100.07** |
| `benchio` cmd (s) | 0.1857 | 0.1864 | 0.1829 | **0.1860** |
| `sys-info` (cyc/op) / `bench` (s) | 4,501.9 / 1.2587 | 4,506.1 / 1.2595 | 4,504.0 / 1.2597 | **4,503.2 / 1.2588** |
| Regular Altair `PIP` (s) | 3.0760 | — | 3.0813 | **3.0763** (`3.071–3.086`) |
| Regular `simh` (s) | 8.8824 | — | — | **8.8733** (`8.868–8.882`) |

Across the three regular Rev 6 runs at `8631492` (all stall-free and passing
readback and cleanup), `boot1+dir` averaged `2.3477 s`, `TYPE` `1.0037 s`,
`BDOSTEST` `0.5940 s`, RomWBW slice 0 `3.1993 s` (K→A) and `2.5514 s` (A→K),
and slice 3 `2.3205 s` (K→A) and `1.3293 s` (A→K). On `--benchmark`,
`write-byte` averaged `821.88`, `write-record` `2,855.23`, and `write-page`
`3,170.82` cyc/op.

### Rejected trials, deviations and skipped checks

- **Trial 1 phase-alignment effect.** Trial 1 alone improved diagnostic
  `floppy-control` and `floppy-read` by ~8 cycles/op and `selector-in`/`out`
  by 5–8 cycles/op, yet slowed regular Altair `PIP` from `3.311` to
  `3.329 s` (`+18 ms`) because returning 6 AVR cycles earlier into the
  41-cycle baseline poll loop missed the Z80's next `/WAIT`. Isolating
  Trial 2 alone (`3.260 s` regular `PIP`, `126.12` cyc `selector-in`) vs
  Trial 1+2 (`3.217 s`, `119.08` cyc) proved Trial 1 is a clear win once
  paired with Trial 2's tighter poll loop.
- **Trial 3 inline register spills.** Placing the single-page fast path
  inline inside `mem_write16` forced GCC to push six callee-saved
  registers before tail-branching to `mem_iterate`, regressing `write-page`
  by `+54.7` cyc/op (`3,219.7` cyc/op). Trial 3b's
  `static NOINLINE mem_write_single_page` kept `mem_write16` free of spills
  and restored `write-page`.
- **Inlined Trial 5b (`tms_save_reg` branch-range regression).** Without
  `NOINLINE`, GCC inlined `tms_save_reg`'s 240-byte switch into
  `iorq_dispatch`, pushing `iorq_run_dma` past 64-word `brne` range into a
  `breq +2; rjmp +336` trampoline (+1 AVR cycle on every one of the 148,784
  Altair non-DMA dispatches, slowing regular `PIP` by `+5.3 ms` to
  `3.0813 s`). Marking `tms_save_reg` `NOINLINE` in `8631492` (`5b2`)
  restored the single-instruction `brne`.
- **Skipped Rank 4.** Paired FCB writes in `bdos.c` cap at ~4.3 ms per
  130-record copy inside 16–34 ms SD card variation.
- **Verification and skips.** Passed: `pio run -e host -t check`
  (including `io-no-video`, `io-timer-irq`, `dma-timer-irq`, `tms-multicolor`,
  and 62 Python tests), `pio run -e host -t integration` (with
  `Z80CTRL_SUITE=benchmark` at `59975d0` and default suite at `8631492`),
  `avr-gcc -Wall -Wextra -Werror` on [gpio_probe.c](../../../../firmware/test/avr/gpio_probe.c),
  Rev 6 `FEAT_TIMER_IRQ=0`, `FEAT_TIMER_IRQ=1`, and `-DFEAT_TMS9918=0`
  builds, all Rev 6 hardware runs (`5×` regular and `3×` `--timed-smoke`
  at `59975d0`; `3×` regular, `3×` `--benchmark`, and `3×` `MD0:` per slice at
  `8631492`, all passing cleanup and readback), `python3 docs/check_links.py`,
  and `edits.py --task`. Skipped: `pio run -e host -t avr-headers` (Clang not
  installed), `docs/audit_doxygen.py` (Doxygen not installed), and host
  board rehearsals (`cpm2.dsk` not staged on this host).

## Workload profile and supporting evidence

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

### Supporting datasets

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

## Original plan and baseline measurements

Measure the operations used most often by the monitor and guests.
Distinguish bus setup, byte loops and time in the service itself. Use
the [shared acceptance checks](firmware-optimization.md#choose-and-verify-a-code-optimization)
and the [disk workload](disk-io-optimization.md#current-baseline).
Preserve correctness across board configurations.

### Original Order 1 ranked experiments (historical)

| Rank | Experiment | Potential payoff | Effort | Status |
| ---: | --- | --- | --- | --- |
| 1 | Streamline internal port dispatch and non-DMA handoff | High on Altair byte I/O (~148,784 dispatches per boot and copy; ~74 ms per 10 AVR cycles saved) | Low. Localized to `iorq_dispatch` in `lib/bus/io.c`. | **Landed: Trial 1** |
| 2 | Cache `halt_mask` and tighten `/WAIT` polling in `z80_run` | Moderate to high across all 148,784 Altair `/WAIT` stops and `benchio` | Low. Inspect register allocation and polling instructions first. | **Landed: Trial 2 + Trial 4** |
| 3 | Call `mem_write_page` directly for short single-page writes | Small to moderate on `SYS_INFO` and mailbox replies if LTO still emits an indirect call | Low. Check disassembly and the 4,096-request `SYS_INFO` batch. | **Landed: Trial 3b** |
| 4 | Share bus setup for paired same-page FCB writes | Small (~4.3 ms ceiling per 130-record return copy) | Moderate. Verify field addresses, overlap and crossing cases. | **Skipped** |
| 5 | Skip the null `EXT_UNKNOWN` write handler lookup | Conditional (~19 ms across four RomWBW copies only if J4 intercepts `78h`; zero on Altair or `00h–3Fh`) | Low, but drop immediately if an extra branch slows internal dispatches. | **Landed: Trial 5b2** |

1. **Internal port dispatch (Landed: Trial 1).** On every read cycle,
   [iorq_dispatch](../../../../firmware/lib/bus/io.c) originally wrote
   `DATA_WRITE(UNASSIGNED_PORT_VALUE)` before testing `devid < EXT_UNKNOWN`
   and calling `read_func`, which immediately overwrote the data port and
   switched direction (~148,000 internal reads per Altair run). Inspect the
   linked instructions for internal read and write lookup, pull-up setup
   and the non-DMA `irq_sync_function` / `/BUSRQ` clock-toggle release.
   Apply pull-ups only when no internal read handler drives the bus.
   Preserve unassigned port FFh reads, external device observers, DMA
   requests, interrupt synchronization and bus handoff timing. Measure
   `floppy-control`, `floppy-read` and regular Altair `PIP` elapsed time
   alongside `benchio`. Coordinate with the buffered `floppy_read` split
   in [Disk I/O](disk-io-optimization.md#ranked-experiments) so device and
   dispatcher gains are measured cleanly.
2. **Normal execution (Landed: Trial 2 + Trial 4).** Check whether
   [z80_run](../../../../firmware/lib/bus/z80.c) reloaded `halt_mask`
   after each `iorq_dispatch` call or incurred register spills around the
   polling loop. Because the mask stays fixed throughout a run, compare a
   local copy taken at entry and count instructions per `/WAIT` poll so
   the AVR enters `iorq_dispatch` sooner on every waited port cycle. Keep
   interrupt synchronization and stop priority intact. Time regular Altair
   `PIP`, `benchio` and a complete guest boot. Drop the change if polling
   or guest times do not improve. Check the halt key, reset, external I/O
   and interrupt delivery with each stop mask, including zero.
3. **Short transfers (Landed: Trial 3b).**
   [mem_iterate](../../../../firmware/lib/bus/memory.c) already handled
   single pages separately. If the AVR still called through a pointer, try
   a direct call to `mem_write_page` for one-page writes from
   `mem_write16`. Measure one-byte status writes, three-byte replies and
   the [4,096-request batch](#sys_info-pilot). Leave the 512-byte
   `mem_write_page` inner loop trial to
   [Disk I/O](disk-io-optimization.md#ranked-experiments). Stop if the
   extra branch costs as much as the call saves. Retain bus ownership
   checks, pin order, zero-length behavior, wraparound and the banked path.
   Verify guard bytes and memory across boundaries.
4. **Sequential DMA writes (Skipped).** Trace the
   [single-byte writes](#individual-file-and-bus-operations) from
   [write_record_fcb](../../../../firmware/lib/emulation/bdos.c). Count
   how often the record count (RC) and current record (CR) both change on
   one page. Each eligible pair could save about 681 cycles of
   [bus setup](#integrated-signal-probe-f115218) before overhead. Try two
   separate /WR pulses under one /MREQ, leaving intervening bytes
   untouched. Keep the existing path for overlap, extent changes and page
   crossings. Compare cycles per successful record and PIP write times.
   Drop it if too few pairs qualify or the gain disappears in the full
   request. Verify the entire FCB and file.
5. **External writes (Landed: Trial 5b2).** With the packed mapper,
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

### Integrated signal probe (`f115218`)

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

In `59975d0`, specializing ATmega1284P `GPIO_ALL` direction writes halved
`data-turn` from `4.58` to `2.58` cycles.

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
