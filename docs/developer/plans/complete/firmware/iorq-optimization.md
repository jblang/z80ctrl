# IORQ and bus transfer optimization

**Complete · 2026-12-19.** All three phases of Z80 I/O polling, port
dispatch, bus transfer, hardware autodetection, and monitor command work are
complete and verified on Rev 6 hardware. Final stock Rev 6 firmware uses
**85,822 B flash** and **3,871 B static SRAM** (HEX `8715b0bdab1a`; `−252 B`
SRAM and `+1,596 B` flash vs `0230ec0`, or `−232 B` SRAM and `+2,562 B` flash
vs original `f115218`).

## Outcome

**What changed.**

- **Faster polling and bus dispatch.** Tightened the Z80 `/WAIT` poll loop from
  ~41 to `5–6` AVR cycles via `GPIOR0` flags, loop splitting, and
  `FEAT_TIMER_IRQ=0`; cut external port dispatch from `18` to `5–6` cycles;
  halved `data-turn` (`4.58 → 2.58` cycles); and sped up single-page and
  banked-window transfers.
- **Fixed port map, `survey`, and `about features`.** Replaced `ports[256]`
  (reclaiming `256 B` static SRAM) and `assign` with fixed dispatch, added
  `survey` to report board, memory, J4 wait range, and software/hardware
  peripherals, and moved the compile-time feature list to alphabetical,
  parent-gated `about features`.
- **Runtime hardware autodetection and safety guards.** Added startup probing
  for 512K banked RAM / ROM-RAM, TMS9918A, and Rev 5/6 J4 I/O wait range (with
  automatic software peripheral and `SYS_INFO` gating), plus `MEM_512K_ROM_RAM`
  flash/erase and `mem_limit()` bounds checks.
- **Normalized build flags.** Renamed feature toggles to `FEAT_*` and separated
  multi-port `*_BASE` macros from single-port `*_PORT` macros.

**Key Rev 6 results.** Disk I/O and Debugger optimizations landed between Phase 1
(`8631492`) and Phase 2 (`0230ec0`), so each column compares against its own
starting baseline (see [Measurements](#measurements) for intermediate builds):

| Metric | Phase 1 (`f115218` → `8631492`) | Phases 2–3 (`0230ec0` → Final) |
| --- | ---: | ---: |
| Regular Rev 6 flash | 83,260 → 83,094 B (−166 B) | 84,226 → 85,822 B (+1,596 B) |
| Static SRAM (excl. stack/heap) | 4,103 → 4,099 B (−4 B) | 4,123 → 3,871 B (**−252 B**) |
| `/WAIT` poll loop | ~41 → 11 cyc | 11 → **5–6 cyc** |
| `selector-in` / `selector-out` | 132.2 / 137.1 → 98.1 / 100.1 cyc (−26% / −27%) | 99.1 / 101.1 → **69.1 / 73.1 cyc (−30% / −28%)** |
| `sys-info` (cyc/op) | 4,580 → 4,503 (−1.7%) | 3,181 → **3,084 (−3.1%)** |
| `read-window` / `write-window` (cyc/op) | — (added after Phase 1) | 3,316 / 3,568 → **3,099 / 3,352 (−6.5% / −6.0%)** |
| Altair `PIP` (`EX.SUB`) | 3.311 → 3.076 s (**−7.1%**) | 1.807 → **1.771 s (−2.0%)** |
| Altair `TYPE` / `boot` | 1.072 → 1.004 s (−6.4%) / 2.473 → 2.348 s | 0.554 → 0.545 s (−1.6%) / 0.641 → 0.633 s (−1.3%) |
| `MD0:` slice 0 / 3 (`B:→B:`) | 2.919 → 2.907 s / 2.194 → 2.184 s | 2.858 → 2.855 s / 2.185 → 2.182 s |

**Breaking changes and upgrade notes.** `assign`, `BANK_PORT`, `BANK_BASE`, and
`TMS_BASE` are removed. Remove `assign` commands from `AUTOEXEC.Z8C`, use
`survey` and `about features` to inspect configuration and detected hardware,
and override `CTRL_BASE`, `DISK_BASE`, `ACIA_BASE`, `MSX_KEY_BASE`,
`SN76489_PORT`, `MEM_BANK_BASE`, `IOWAIT_RANGE`, or `FEAT_*` in
`firmware/avr.ini` when non-default settings are needed.

**Limitations.**

- Clang is not installed on this host, so `pio run -e host -t avr-headers` was
  skipped (covered by `avr-gcc -mmcu=atmega1284p -O1 -Wall -Wextra -Werror
  -fsyntax-only` on `gpio_probe.c` and `avr_uart.c`).
- Narrow J4 jumper positions (`00-3F`, `80-BF`, `none`) and non-standard
  `0x03` mask normalization were verified in host mocks rather than by
  physically moving J4.
- `debug_loop()` `sbic` behavior was verified in disassembly without a
  separate `bench_debug.py` rerun.
- Rank 4 (paired same-page FCB writes in `bdos.c`, ~4.3 ms ceiling) was
  skipped; optional logic-analyzer capture of `/IORQ` → `/BUSACK` remains
  independent (see [Measuring guest wait times](#measuring-guest-wait-times)).

## Original plan

Measure the operations used most often by the monitor and guests, distinguish
bus setup, byte loops, and time in the service itself, and optimize the
hottest internal and external IORQ paths while preserving correctness across
board configurations. Use the
[shared acceptance checks](../../firmware-optimization/firmware-optimization.md#choose-and-verify-a-code-optimization)
and the [disk workload](../../firmware-optimization/disk-io-optimization.md#current-baseline).
The shared 512-byte `mem_write_page` loop later landed separately in
[Disk I/O optimization](../../firmware-optimization/disk-io-optimization.md#rank-3-results)
(`4f7bf1d`).

## Ranked experiments

Rows appear in execution order across Phase 1 (`f115218` → `8631492`), Phase 2
(`0230ec0` → Trial B), and Phase 3 (Trial B → final `8715b0bdab1a`).

| Phase / Rank | Experiment | Decision | Regular flash (Δ vs prev) | Static SRAM (Δ) | Primary Rev 6 result |
| --- | --- | --- | ---: | ---: | --- |
| Ph 1 / 1 | Specialize `GPIO_ALL` direction & extract `iorq_run_dma` | **Kept (`59975d0`)** | 83,234 (−26) | 4,103 (0) | Halved `data-turn` (`4.58 → 2.58` cyc/op), removed `push/pop r16,r17` on non-DMA dispatches. |
| Ph 1 / 2 | Cache `halt_mask` & `always_inline z80_sync_irq` | **Kept (`59975d0`)** | 83,240 (+6) | 4,103 (0) | Cut `/WAIT` poll loop from ~41 to `22` AVR cycles; paired with Trial 1 dropped Altair `PIP` to `3.223 s`. |
| Ph 1 / 3b | `NOINLINE mem_write_single_page` for 1-page writes | **Kept (`59975d0`)** | 83,316 (+76) | 4,103 (0) | Cut `write-byte` `−6.0%` (−52 cyc), `write-record` `−1.8%`, `bench` 4,096× `SYS_INFO` `−1.3%`. |
| Ph 1 / 4 | Gate 50 Hz timer `/INT` behind `FEAT_TIMER_IRQ=0` | **Kept (`59975d0`)** | 83,112 (−204) | 4,099 (−4) | Cut `/WAIT` poll loop `22 → 11` cyc (`550 ns`), Altair `PIP` `−7.1%` vs base (`3.076 s`), `simh` `−5.7%`. |
| Ph 1 / Rank 4 | Paired same-page FCB writes in `bdos.c` | **Skipped** | — | — | ~4.3 ms ceiling per 130-record copy inside 16–34 ms SD variance. |
| Ph 1 / 5a | Guard `device_write` on `devid != EXT_UNKNOWN` | **Superseded by 5b2** | 83,116 (+4) | 4,099 (0) | Cut `78h` writes to `3` cyc but left external reads/`TMS`/`SN76489` at `18` cyc. |
| Ph 1 / 5b | Drop `device_observe[]`, narrow `device_write[]` (inlined) | **Rejected** | 83,114 (−2) | 4,099 (0) | Inlining `tms_save_reg` pushed `iorq_run_dma` past 64-word `brne` (+5.3 ms Altair `PIP`). |
| Ph 1 / 5b2 | Same as 5b with `NOINLINE tms_save_reg` | **Kept (`8631492`)** | 83,094 (−20) | 4,099 (0) | External read/write `18 → 5–6` cyc (`3` if `!TMS`), `MD0:` `−12.1/−10.0 ms`, `PIP` `3.0763 s`. |
| Ph 2 / A | Fixed dispatch, `survey`, `mem_detect()`, `iorq_last_data` | **Kept; extended by B** | 84,980 (+754 vs `0230ec0`) | 3,871 (−252) | Reclaimed `ports[256]`, dropped `assign`/tables/spills; `selector-in`/`out` `72.05`/`72.04` cyc. |
| Ph 2 / B | `INTERNAL_PORT_MAX`, `GPIOR0`/`GPR.GPR0` flags, loop split | **Kept (`b9e0bd23c903`)** | 84,974 (−6) | 3,870 (−1) | Poll loop `5/6` cyc, `78h` write `10` cyc, `selector-in`/`out` `−32.1%`/`−30.9%`, `PIP` `−2.43%`, `MD0:` `−8.2/−5.9 ms`. |
| Ph 3 | `FEAT_*`/`BASE`/`PORT`, J4 autodetect, guards, `#if`-free dispatch, `about features` | **Kept (`8715b0bdab1a`)** | 85,822 (+848) | 3,871 (+1) | `read-window`/`write-window` `−6.5%`/`−6.0%`, `sys-info` `−3.1%` vs `0230ec0`, `selector-in`/`out` `−30.3%`/`−27.7%`, `PIP` `−1.99%`; `about features` saved `−142 B` vs wrapped `survey`. |

### Trial log and rejected approaches

#### Phase 1: Core IORQ, polling, short transfers, and external ports (`59975d0`, `2e7ef47`, `8631492`)

1. **Trial 1 (`avr_gpio.h`, `io.c`).** Specialized ATmega1284P
   `GPIO_OUTPUT` and `GPIO_INPUT` for constant `GPIO_ALL` (`0xff`) to write
   `DDRx` directly instead of read-modify-write, halving `data-turn` from
   `4.58` to `2.58` cycles/op. Extracted the cold DMA handoff in
   `iorq_dispatch` into `static NOINLINE void iorq_run_dma(void)` and deferred
   `DATA_WRITE(UNASSIGNED_PORT_VALUE)` out of the internal-read fast path,
   removing `push/pop r16,r17` on every non-DMA dispatch.
   - *Rejected standalone:* Trial 1 alone improved diagnostic `floppy-control`
     and `floppy-read` by ~8 cyc/op and `selector-in`/`out` by 5–8 cyc/op,
     yet slowed regular Altair `PIP` from `3.311` to `3.329 s` (`+18 ms`)
     because returning 6 AVR cycles earlier into the 41-cycle baseline poll
     loop missed the Z80's next `/WAIT`. Isolating Trial 2 alone (`3.260 s`
     regular `PIP`, `126.12` cyc `selector-in`) vs Trial 1+2 (`3.217 s`,
     `119.08` cyc) proved Trial 1 is a clear win once paired with Trial 2's
     tighter poll loop.
2. **Trial 2 (`z80.c`).** Split the cold expander update out of `z80_sync_irq`
   into `static NOINLINE void z80_apply_irq(uint8_t)` and added
   `static inline __attribute__((always_inline)) void z80_sync_irq_inline(void)`.
   Cached `const uint8_t mask = halt_mask;` in `z80_run` and unified the
   `report_signals()` exit, cutting the `/WAIT` poll loop from ~41 to `22`
   AVR cycles.
3. **Trial 3b (`memory.c`).** Extracted `static NOINLINE void`
   `mem_write_single_page(uint16_t addr, const void* buf, uint8_t endlo)` so
   single-page writes in `mem_write16` tail-jump around `mem_iterate`'s
   11-register frame and indirect call while multi-page writes tail-jump
   straight to `mem_iterate`.
   - *Rejected Trial 3 inline:* Placing the single-page fast path inline
     inside `mem_write16` forced GCC to push six callee-saved registers before
     tail-branching to `mem_iterate`, regressing `write-page` by `+54.7`
     cyc/op (`3,219.7` cyc/op).
4. **Trial 4 (`FEAT_TIMER_IRQ=0`, `emulation_config.h`, `avr.ini`, `dma.c`,
   `io.h`, `io.c`, `z80.c`).** Disabled 50 Hz DMA timer `/INT` delivery by
   default while keeping the 50 Hz free-running `ticks`, `secs`, and `subtick`
   counters active (`SYS_GET_TIMER` and `SYS_SET_TIMER` return `flags = 0` when
   disabled). Eliminating `irq_sync_function` from `iorq_dispatch` and the IRQ
   check from `z80_run` cut the `/WAIT` poll loop from `22` to `11` AVR cycles
   (`550 ns` at 20 MHz), saved `204 B` flash and `4 B` SRAM over Trial 3b,
   cut Altair `PIP` by `−147 ms` on its own (`3.223 → 3.076 s`, `−235 ms`
   total vs `f115218`), and enabled dual-mode host tests (`io-timer-irq`,
   `dma-timer-irq`). Commit
   `2e7ef47` added missing Doxygen `@param` tags on `mem_write_single_page`
   and `z80_apply_irq` and set `FEAT_TIMER_IRQ=1` in host integration builds
   without changing the linked Rev 6 HEX (`c8941eb3023f`).
5. **Rank 4 (skipped).** Pairing same-page RC and CR writes in
   `write_record_fcb` (`bdos.c`, up to 126 pairs per copy) capped at
   `~4.3 ms` per 130-record copy inside a `16–34 ms` SD-card spread.
6. **Trials 5a, 5b, and 5b2 (`8631492`, `io.c`, `tms9918.c`).** On Rev 6
   boards with J4 selecting *All I/O addresses* (or `40h–7Fh`), RomWBW bank
   writes to `78h` (`EXT_UNKNOWN`, ~38,037 dispatches across all four smoke
   copies) and external chips such as TMS9918 and SN76489 enter
   `iorq_dispatch`. Before `8631492`, unassigned external reads/writes paid
   two `lpm` loads plus a `NULL` branch (`18` AVR cycles). To measure without
   SD-card variance, we added an SD-free RomWBW `MD0:` (`B:→B:`) copy
   benchmark (prototyped in `scratch/iorq-opt/bench_md0.py` and promoted into
   permanent Rev 6 runner checks in `db8121c`: boot slices 0 and 3, clear
   `B:`, copy `PIP.COM`, assemble 464-record `SRC.BIN`, warm up, time three
   copies; `0.1–3 ms` spread).
   - *Trial 5a (superseded):* Guarding `device_write` on `devid != EXT_UNKNOWN`
     cut `78h` writes to `3` cycles (`MD0:` `−15.3`/`−12.8 ms`), but left
     external reads, `EXT_TMS_RAM`, and `EXT_SN76489` at `18` cycles and kept
     `device_observe[]` (`+4 B` flash).
   - *Trial 5b inlined (rejected):* Dropping `device_observe[]` and narrowing
     `device_write[]` cut external reads/writes to `5–6` cycles (`3` with
     `FEAT_TMS9918=0`), but GCC inlined `tms_save_reg`'s 240-byte switch into
     `iorq_dispatch`, pushing `iorq_run_dma` out of 64-word `brne` range into
     `breq +2; rjmp +336` (+1 AVR cycle on all 148,784 Altair non-DMA
     dispatches, slowing regular `PIP` by `+5.3 ms` to `3.0813 s`).
   - *Trial 5b2 (`8631492`, kept):* Marked `tms_save_reg()` `NOINLINE` in
     `tms9918.c`, restoring `brne .+100 <iorq_run_dma>`, reclaiming `−18 B`
     flash vs `2e7ef47`, preserving `MD0:` gains, and restoring Altair `PIP`
     (`3.0763 s`, runs 1–2 `3.071–3.072 s`).

#### Phase 2: Fixed port dispatch, survey, autodetection, and GPIOR0 flags

Before Phase 2, `ports[256]` used `256 B` of static SRAM (6.2% of `8631492`),
`device_read[]`/`device_write[]`/`block_width[]`/`device_name[]`/`iorq_assign`
used `479 B` of flash, and dispatching through `ports[addr]` + PROGMEM
pointers cost `25` AVR cycles per internal read/write (`10` on external).
Returning `data` from `iorq_dispatch()` also saved/restored `r28`
(`push`/`pop` + `mov` × 2, `6` cycles) solely for `debug_loop()` and mocks,
while checking SRAM `watch_flag` and `if (!mask)` used `6` of the `11` idle
`/WAIT` poll cycles and checking the 2-byte `dma_function` pointer cost `6`
cycles per non-DMA dispatch.

1. **Trial A (fixed dispatch, `survey`, `mem_detect()`, autodetected banking
   & TMS9918A, `iorq_last_data`).**
   - Removed `firmware/lib/bus/io_devices.h`, `ports[256]`, `assign` /
     `cli_assign`, `BANK_PORT`, `BANK_BASE`, and `TMS_BASE`.
   - Added fixed compile-time port bases (`CTRL_PORT=0x05`, `DISK_PORT=0x08`,
     `ACIA_BASE=0x10`, `ACIA_PORT(n)`) with wrap `_Static_assert` guards,
     `FEAT_BANKING` (default `1`), `mem_detect()` (probing 2-window `78h` RAM
     first, then 4-window `78h–7Ch` ROM/RAM, else `MEM_64K` or `MEM_NONE`),
     and `mem_limit()` replacing `IHEX_LIMIT`.
   - Replaced `assign` with `survey` / `iorq_survey()`, printing detected
     memory, numerically ordered software peripherals (marking detached ACIAs
     `(unattached)`), and probed/configured hardware peripherals (`512k ram`,
     `512k rom/ram`, `tms9918`, `sn76489`, and unknown read-responding ports
     as `extern`).
   - Replaced `iorq_dispatch()`'s return value with `uint8_t iorq_last_data`,
     gated ACIA ports via shift-loop-free `acia_attached()`, and split
     medium/large handlers into `static NOINLINE` helpers
     (`iorq_read_floppy()`, `iorq_read_slow()`, `iorq_write_dev()`), keeping
     `iorq_dispatch()` spill-free at `234 B` with a direct 64-word `brne` to
     `iorq_run_dma()`.
   - Cross-plan note:
     [SIMH pseudo-device](../../firmware-features/simh-pseudo-device.md) was
     updated to use compile-time flags (`FEAT_SIMH=0` on `FEh`) instead of
     runtime `assign`.
2. **Trial B (`INTERNAL_PORT_MAX`, `GPIOR0`/`GPR.GPR0` flags, loop split).**
   - Added compile-time `INTERNAL_PORT_MAX` (`0x17` on stock) in
     [io.c](../../../../../firmware/lib/bus/io.c) so writes above
     `INTERNAL_PORT_MAX` skip internal port checks (fixing Trial A's `MD0:`
     regression on port `78h` writes).
   - Added [avr_flags.h](../../../../../firmware/lib/avr/avr_flags.h) backing
     `watch_flag` (bit 0) and `dma_pending` (bit 1) in `GPIOR0` on
     ATmega1284P and `GPR.GPR0` on AVR128DB64, with plain globals on non-AVR
     hosts.
   - Split `if (!mask)` outside the `for (;;)` loop in `z80_run()`.
   - Disassembly (`trialB.dis`) confirmed atomic `sbi`/`cbi`/`sbic`/`sbis 0x1e`
     on every flag site (`__vector_20` bit 0, `z80_run` bit 0, `debug_loop`
     bit 0, `iorq_dispatch`/`iorq_run_dma`/`dma_command` bit 1),
     `iorq_dispatch()` at `230 B` (0 spills, direct `rjmp` to
     `iorq_run_dma()`), `z80_run()` `/WAIT` polling at **5 cycles**
     (`mask == 0`: `sbis` + `sbis` + `rjmp`) and **6 cycles** (`mask != 0`:
     `sbis` + `sbic` + `sbic` + `rjmp`; `250–300 ns` at 20 MHz), and external
     `78h` write decode down from ~18–21 cycles in Trial A to **10 cycles**.
     Compared with `0230ec0`, Phase 2 trimmed another `−43.9 ms` (`−2.43%`) from
     regular Altair `PIP` (`1.8065 → 1.7626 s`).

#### Phase 3: Flag normalization, J4 autodetection, and dispatch codegen

1. **Flag and macro normalization.** Normalized all compile-time feature
   switches to `FEAT_*` (0/1 integer switches matching stock
   [avr.ini](../../../../../firmware/avr.ini), including `FEAT_SST_FLASH` and
   `FEAT_BENCHMARK`), and split port macros consistently into `*_BASE`
   (multi-port: `CTRL_BASE`, `DISK_BASE`, `ACIA_BASE`, `MSX_KEY_BASE`,
   `MEM_BANK_BASE`) vs `*_PORT` (single-port: `SN76489_PORT`).
2. **J4 I/O wait autodetection and `survey`/`feature` output.** Added Rev 5/6
   startup J4 probing (only when `IOWAIT_RANGE == IOWAIT_ALL`, tracked in
   `GPIOR0` bit 2; non-standard detected masks normalize to `IOWAIT_ALL` so
   `survey` and dispatch never disagree), compile-time `IOWAIT_RANGE` constants
   for Rev 3/4 and narrower Rev 5/6 builds, `survey` output ordered as
   `Board:`, optional `IOX SPI masks:`, `Memory:`, `I/O wait:`,
   `Software peripherals:` (marking out-of-range devices `(disabled)` and
   detached ACIAs `(unattached)`), and `Hardware peripherals:`, plus
   `iorq_port_enabled()` gating in `SYS_INFO` (`DMA_SYS_FEAT_SIMH_FLOPPY` and
   `acia_routes`). Initially `survey` also printed an 80-column wrapped
   `Features:` list (`85,964 B` flash, `7c57634527d7`); removing the wrapping
   code and moving the list to a separate `feature` command (`85,736 B`,
   `50269e6d1d82`) saved **`−228 B` flash**; folding it into `about features`
   (with `about` printing credits plus a hint to run `about features`,
   [cli.c](../../../../../firmware/src/cli.c)), sorting it alphabetically,
   and gating subfeatures behind their parent features landed at **`85,824 B`**
   (`4e1fd4254ceb`, `−140 B` vs wrapped `survey`, `0 B` SRAM). Reordering
   `Memory:` before `I/O wait:` in `survey` landed at **`85,822 B`**
   (`8715b0bdab1a`, **`−142 B`** vs wrapped `survey`, `0 B` SRAM).
3. **Safety guards.** `sst_write()`/`sst_erase()` and `cli_flash()`/
   `cli_erase()` now require an autodetected `MEM_512K_ROM_RAM` card, and
   `cli_base()` bounds addresses with `mem_limit() - 1`.
4. **`iorq_dispatch()` readability and hot-path codegen.** Refactored
   `iorq_dispatch()` to have zero `#if` directives using predicate macros and
   `static inline` helpers/stubs. Read `current_selector` through
   `*(const volatile uint8_t*)&current_selector` in `ctrl_sel_read()` to stop
   GCC from hoisting `lds` ahead of `cpi r25, 0x05` (−2 AVR cycles on
   non-`05h` reads). Moved runtime narrow-J4 checks to cold labels after
   `return;` via `IOWAIT_NARROW_BRANCH`/`IOWAIT_DISPATCH_LABEL`/
   `IOWAIT_COLD_CHECKS` (`__builtin_expect` alone still emitted
   `sbis 0x1e, 2; rjmp`), yielding `sbic 0x1e, 2; rjmp` on both read and write
   paths (−1 AVR cycle on `IOWAIT_ALL`). Combined, these eliminated
   `−3 AVR cycles` (`−150 ns`) on non-`05h` reads and `−1 AVR cycle` (`−50 ns`)
   on `05h` reads and all writes under `IOWAIT_ALL`. Final `iorq_dispatch()` is
   `348 B` with 0 stack spills.

## Measurements

### Phase 1 linked sizes and Rev 6 results (f115218 baseline)

| Build | Regular flash | Δ vs `f115218` | Static SRAM | Δ | Regular HEX |
| --- | ---: | ---: | ---: | ---: | --- |
| Baseline (`f115218`) | 83,260 | 0 | 4,103 | 0 | `4ce8bc49d0f2` |
| Trial 1 (`avr_gpio.h` + `io.c`) | 83,234 | −26 | 4,103 | 0 | `bbfeee1a8576` |
| Trial 1 + 2 (`+ z80.c`) | 83,240 | −20 | 4,103 | 0 | `455f8680fe7c` |
| Trial 2 alone (`z80.c` only) | 83,266 | +6 | 4,103 | 0 | `a831672e1eb0` |
| Trial 3b (`FEAT_TIMER_IRQ=1`) | 83,316 | +56 | 4,103 | 0 | `f070174f6264` |
| Trials 1–4 (`59975d0`, `IRQ=0`) | 83,112 | −148 | 4,099 | −4 | `c8941eb3023f` |
| Trial 5a (superseded) | 83,116 | −144 | 4,099 | −4 | `420ee220891f` |
| Trial 5b inlined (rejected) | 83,114 | −146 | 4,099 | −4 | `084722522eaf` |
| **Accepted (`8631492`, `+ Trial 5b2`)** | **83,094** | **−166** | **4,099** | **−4** | **`9dc7de36025a`** |

The `8631492` diagnostic image (`52c89a3ed40d`) used `96,318 B` flash
(`−192 B` vs `f115218` at `96,510 B`, `−12 B` vs `59975d0`/`2e7ef47` at
`96,330 B`) and `4,282 B` static SRAM (`−4 B` vs `4,286 B`). Building Rev 6
with `-DFEAT_TMS9918=0` dropped regular size to `80,692 B` flash and `4,069 B`
static SRAM and folded the external write path to `3` AVR cycles.

Hardware figures below compare 3-run `f115218` and `Trial 1+2+3b` means
against `59975d0` (`3×` diagnostic `--benchmark` and `--timed-smoke`, `5×`
regular `run` on `/dev/ttyUSB0`):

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
averaged `3.2215 s` (`3.2047–3.2595 s`) on slice 0 and `2.6528 s` on slice 3
(four clean runs `2.3085–2.3460 s`; run 4 hit a `3.9538 s` SD stall); A→K
averaged `2.7253 s` (`2.5410–2.5879 s` clean; run 3 hit `3.3741 s`) and
`1.7295 s` (`1.3396–1.5285 s` clean; run 3 hit `3.0474 s`). On diagnostic
`--timed-smoke`, `slice-0-dma-read` dropped from `27,779.8` (`Trial 1+2`) to
`27,623.4` cyc/op and `slice-3-dma-read` from `28,090.4` to `27,921.9` cyc/op.

External port Trial 5 comparison against `2e7ef47` (`c8941eb3023f`) on
`/dev/ttyUSB0`:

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

### Phases 2–3 linked sizes, feature builds, and Rev 6 results (0230ec0 baseline)

| Build | Regular flash | Δ vs `0230ec0` | Static SRAM | Δ | Regular HEX |
| --- | ---: | ---: | ---: | ---: | --- |
| Baseline (`0230ec0`) | 84,226 | 0 | 4,123 | 0 | `4a9d1ec0cd44` |
| Phase 2 Trial A (fixed dispatch, `survey`, autodetect) | 84,980 | +754 | 3,871 | −252 | `4ea4c2052006` |
| Phase 2 Trial B (`+ INTERNAL_PORT_MAX`, `GPIOR0`, loop split) | 84,974 | +748 | 3,870 | −253 | `b9e0bd23c903` |
| Phase 3 (`FEAT_*`, J4 autodetect, `sbic` + `ctrl_sel_read`, wrapped `Features:`) | 85,964 | +1,738 | 3,871 | −252 | `7c57634527d7` |
| Phase 3 (standalone `feature` command, no wrapping) | 85,736 | +1,510 | 3,871 | −252 | `50269e6d1d82` |
| Phase 3 (`about features`, sorted & gated) | 85,824 | +1,598 | 3,871 | −252 | `4e1fd4254ceb` |
| **Phase 3 Final (`Memory:` before `I/O wait:`)** | **85,822** | **+1,596** | **3,871** | **−252** | **`8715b0bdab1a`** |

Diagnostic (`-DFEAT_BENCHMARK=1`) builds: baseline `97,754 B` flash /
`4,402 B` SRAM (`2ab27a276b8f`), Trial A `98,604 B` / `4,152 B`
(`9d6862cd5662`), Trial B `98,600 B` / `4,151 B` (`3f92f4fc4b77`), Final
`99,414 B` / `4,152 B` (`1b73574ce342`).

Feature-flag Rev 6 builds:

- Phase 2 Trial B: `-DFEAT_TMS9918=0` `82,458 B` / `3,840 B`;
  `-DFEAT_SIMH_FLOPPY=0` `82,440 B` / `3,721 B`; `-DFEAT_BANKING=0` `83,886 B`
  / `3,869 B`; `-DFEAT_TIMER_IRQ=1` `85,198 B` / `3,874 B`; `-DSST_FLASH=1`
  `85,652 B` / `3,870 B`.
- Phase 3 Final: `-DIOWAIT_RANGE=IOWAIT_NONE` `65,462 B` / `3,802 B`
  (0 warnings); `-DFEAT_SST_FLASH=1` `86,784 B` / `3,871 B` (0 warnings).

Phases 2–3 3-run Rev 6 means:

| Metric | `0230ec0` baseline | Trial A | Trial B | **Final (`8715b0bdab1a`)** | **Δ Final vs `0230ec0`** |
| --- | ---: | ---: | ---: | ---: | ---: |
| `selector-in` (cyc/op) | 99.07 | 72.05 | 67.31 | **69.05** | −30.02 (−30.3%) |
| `selector-out` (cyc/op) | 101.07 | 72.04 | 69.81 | **73.05** | −28.02 (−27.7%) |
| `sys-info` (cyc/op) | 3,181.18 | 3,109.05 | 3,112.31 | **3,084.16** | −97.02 (−3.1%) |
| `port-in` (cyc/op) | 334.22 | 334.74 | 334.61 | **331.44** | −2.78 (−0.8%) |
| `port-out` (cyc/op) | 361.18 | 360.00 | 360.24 | **357.20** | −3.98 (−1.1%) |
| `read-window` (cyc/op) | 3,315.53 | — | 3,315.76 | **3,099.41** | −216.12 (−6.5%) |
| `write-window` (cyc/op) | 3,567.51 | — | 3,568.61 | **3,351.76** | −215.75 (−6.0%) |
| Altair `PIP B:CHECK.TXT=A:EX.SUB` (s) | 1.8065 | 1.7909 | 1.7626 | **1.7706** | −35.9 ms (−1.99%) |
| Altair `TYPE B:CHECK.TXT` (s) | 0.5540 | 0.5508 | 0.5416 | **0.5451** | −8.9 ms (−1.61%) |
| Altair `boot CPMTEST.DSK` (s) | 0.6406 | 0.6378 | 0.6312 | **0.6325** | −8.1 ms (−1.26%) |
| `MD0:` slice 0 `PIP COPY.BIN=SRC.BIN[O]` (s) | 2.8576 | 2.8642 | 2.8494 | **2.8546** | −3.0 ms (−0.10%) |
| `MD0:` slice 3 `PIP COPY.BIN=SRC.BIN[O]` (s) | 2.1845 | 2.1899 | 2.1786 | **2.1820** | −2.5 ms (−0.11%) |
| `savebin 2000 60ff RAM.BIN` (s) | 0.2009 | 0.1937 | 0.1906 | **0.1908** | −10.1 ms (−5.0%) |
| `loadbin 2000 DATA.BIN` (s) | 0.0762 | 0.0761 | 0.0762 | **0.0761** | −0.1 ms |
| `savehex 2000 60ff RAM.HEX` (s) | 1.8248 | 2.2046 | 1.8386 | **1.8209** | −3.9 ms |
| `loadhex RAM.HEX` (s) | 1.7003 | — | 1.7026 | **1.6985** | −1.8 ms |
| `bdostest` (s) | 0.4779 | — | 0.4956 | **0.4699** | −8.0 ms |
| `seqread.com DATA.BIN` (s) | 0.1911 | 0.1914 | 0.1913 | **0.1910** | −0.1 ms |

Compared with Trial B, the final build adds `+1.74`/`+3.24` cyc/op on
`selector-in`/`out` (and `+8.0 ms` on Altair `PIP`, `+5.2`/`+3.4 ms` on
`MD0:`) from the runtime 2-cycle `sbic 0x1e, 2` J4 gate, while cutting
`read-window`/`write-window` by **`−216.35`/`−216.85` cyc/op (`−6.5%`/`−6.0%`)**
from shift-free `mem_bank_addr()` and `sys-info` by **`−28.15` cyc/op**.
All other benchmark metrics (`read-bank`, `read-byte`, `read-page`,
`read-record`, `write-bank`, `write-byte`, `write-page`, `write-record`,
`write-block-4064/406c`) stayed within ~`1–5` cycles of `0230ec0`.

SD-jitter notes on Phase 2 runs: Trial A showed one SD-card stall in `savehex`
(`2.9800 s`, mean `2.2046 s`); Trial B `savehex` mean was `1.8386 s`
(`1.8271–1.8498 s`).

### Workload profile and pre-optimization baselines

#### Altair floppy byte I/O (primary benchmark)

Altair 88-DSK emulation (`08h–0Ah`) is the most demanding IORQ workload in
the suite. Unlike RomWBW block DMA, every sector poll, control write, and byte
transfer enters `iorq_dispatch` individually, and ports `08h–0Ah` remain inside
the `00h–3Fh`
[J4 wait window](../../../../reference/classic-jumpers.md#j4-io-wait-address)
recommended on Rev 6.

Three diagnostic board runs on `f115218`
([diagnostics.csv](../../firmware-optimization/disk-io-optimization/diagnostics.csv))
recorded **148,784 internal port dispatches** across the first Altair boot and
`PIP B:CHECK.TXT=A:EX.SUB`:

| Operation | Ports | Dispatches | Mean total (ms) | Mean AVR cycles / call |
| --- | --- | ---: | ---: | ---: |
| Control, status and sector polls | `08h`, `09h` | 80,143 | 619.08 | 154.5 |
| Data reads | `0Ah` | 68,089 | 3,075.08 | 903.3 |
| Data writes | `0Ah` | 552 | 16.74 | 606.6 |
| **Total** | `08h–0Ah` | **148,784** | **3,710.90** | **498.8** |

Clean status and sector polls perform no SD card I/O. Only 1 in 137
`floppy_read` calls (~497 sector loads at ~0.682 ms each, or ~339 ms total)
calls FatFs; roughly **90% of the 3.71 s spent in Altair port handlers** is
pure AVR `/WAIT` detection, `iorq_dispatch`, RAM-buffered byte or status
return, and `/BUSRQ` clock-toggle handoff.

Regular uninstrumented Altair `PIP` averaged 3.311 s on `f115218` and 3.308 s
on stock with a **5 ms range** (`3.306–3.311 s` in
[stock.csv](../../firmware-optimization/disk-io-optimization/stock.csv)),
free of the multi-hundred-millisecond `f_sync` spikes seen on RomWBW image
writes. Adding `BENCHMARK` dispatch timing alone increased that command to
4.484 s (+1.176 s, +35.5%). At 20 MHz, saving 10 AVR cycles per dispatch
across 148,784 calls saves about **74.4 ms**.

#### RomWBW bank writes and DMA requests

Three original [host traces](iorq-optimization/workload.csv) show how often
RomWBW `PIP` wrote the packed bank register at `78h` versus the DMA port at
`07h`. Counts include loading `PIP`.

| Slice, copy | Guest I/O cycles | Bank writes | DMA commands |
| --- | ---: | ---: | ---: |
| 0, K to A | 11,503 | 10,911 | 413 |
| 0, A to K | 9,386–9,387 | 8,832–8,833 | 362 |
| 3, K to A | 10,420 | 9,928 | 287 |
| 3, A to K | 8,787 | 8,366 | 216 |

All four RomWBW copies issue only 1,278 DMA port writes combined. About 95% of
their guest I/O cycles (~38,037 writes) target port `78h`, which reaches
`iorq_dispatch` only when J4 selects `40h–7Fh` or *All I/O addresses* (zero
dispatches when J4 selects `00h–3Fh`). Even if every bank write reaches the
AVR, saving 10 cycles per write saves at most 19 ms across all four copies
against a 16–34 ms normal copy spread.

#### Supporting datasets

- [Port counts](iorq-optimization/dispatch.csv) group the original guest
  events by port, direction, DMA opcode, and BDOS function.
- [Seek traces](../../firmware-optimization/disk-io-optimization/host-seeks.csv)
  counted 9,363 I/O cycles and 8,833 bank writes on the slice 0 return copy.
- [Workload totals](iorq-optimization/workload.csv) retain both sets of
  counts; DMA requests and memory transfer totals agreed across both.
- [Transfer distribution](iorq-optimization/transfers.csv) groups guest
  memory accesses by request, direction from the AVR, low address byte, and
  length.
- [Early signal tests](iorq-optimization/primitives.csv) include all three raw
  samples and adjusted estimates (discard the original `/BUSRQ` result as
  explained below).
- [Integrated signal samples](iorq-optimization/diagnostics.csv) pair with the
  [shared run log](../../firmware-optimization/firmware-optimization.md#supporting-evidence).

#### Individual file and bus operations

Three host runs with seek tracing agreed on these counts (guest memory reads
and writes are from the AVR's perspective; a short transfer moves at most
12 bytes):

| Slice, copy | Guest I/O cycles | DMA requests | Transfers | Short | Page spans | Bytes read | Bytes written |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0, K to A | 11,503 | 413 | 1,497 | 957 | 2,051 | 27,148 | 140,372 |
| 0, A to K | 9,363 | 362 | 1,473 | 985 | 2,045 | 24,591 | 114,104 |
| 3, K to A | 10,420 | 287 | 1,124 | 707 | 1,426 | 26,242 | 75,740 |
| 3, A to K | 8,787 | 216 | 1,040 | 694 | 1,324 | 23,484 | 40,229 |

1. Use the [file timings](../../firmware-optimization/disk-io-optimization.md#where-the-current-copies-spend-time)
   to distinguish storage work from memory transfers.
2. Short calls make up 63–67% of transfers; setup costs matter even for a
   single status byte.
3. Block transfers account for 62–85% of bytes inside
   [page transfers](../../../../../firmware/lib/bus/memory.c).
4. Polling and bus handoff must be measured on hardware because the emulator
   advances directly to the next event.

The original K to A traces on each slice show 131 sequential requests (each
reading a 12-byte mailbox and 33 FCB bytes and writing a 3-byte reply; the 130
successful reads also transferred a 128-byte record). On each return copy, 130
sequential write requests included 256 single-byte writes to guest RAM. The
[transfer counts](iorq-optimization/transfers.csv) show low address bytes 63
and 80 on slice 0 and 85 and 102 on slice 3 (decimal); in each copy,
[126 requests](iorq-optimization/workload.csv) wrote both fields on the same
page (at most 4.3 ms ceiling at 20 MHz if paired, hence Rank 4 was skipped).

#### Bus signal timings

With the AVR holding the bus, each run repeated each operation 128 times with
eight operations per loop iteration (subtracting the empty timer interval and
retaining ~0.37 cycles/op loop overhead; 1 cycle = 50 ns at 20 MHz):

| Operation | AVR cycles | µs |
| --- | ---: | ---: |
| Read / write low address or data | 1.37 / 1.38 | 0.068 / 0.069 |
| Read / write high address | 209.87 / 220.50 | 10.49 / 11.03 |
| Read / write full address | 212.50 / 221.52 | 10.63 / 11.08 |
| Read /WAIT, /BUSACK, /RD, /WR or IOX interrupt | 3.36–3.37 | 0.168 |
| Read /MREQ or /IORQ | 211.64–211.87 | 10.58–10.59 |
| Assert and release /MREQ | 459.95 | 23.00 |
| Pulse /RD or /WR, or change data direction twice | 4.37–4.38 | 0.218–0.219 |

Linked instructions confirmed one `in` or `out` for direct byte access. The
first `/BUSRQ` probe introduced stack spills and took `13.99` cycles and was
discarded; the integrated test uses a byte operand.

#### Integrated signal probe (`f115218`)

Three board runs on `f115218` measured each operation 128 times (mean AVR
cycles including loop and timer overhead; empty interval averaged `0.19`
cycles/iteration):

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

#### Benchmark procedure (`SYS_INFO` pilot at `7e0fc5d`)

At `7e0fc5d` with local benchmark changes, Z8CTEST issued 4,096 `SYS_INFO`
requests per batch (clearing the feature bits in reply 2,048 stopped the guest
at exactly that request):

| Measurement | Run 1 | Run 2 | Run 3 | Mean |
| --- | ---: | ---: | ---: | ---: |
| [Host loop](../../../host-integration.md#time-sys_info-requests), µs/request | 43.486 | 44.234 | 43.396 | 43.705 |
| [Board command](../../../guest-tests.md#benchmark-sys_info), seconds/batch | 1.269787 | 1.269784 | 1.269700 | 1.269757 |

The host used an i5-8400 and GCC 16.2.1 at `-O1`. The board ran at 10 MHz with
UART0 at 115200 baud and card E94E-A264, version `86badc7a6698`. Mean host
dispatch times were 159.7 ns (selector write), 168.3 ns (read), and 588.0 ns
(`SYS_INFO`); the emulated loop averaged 44.131 µs/request. On the board, the
first stock diagnostic image used `85,348` flash bytes (`+3,034`) and `3,886`
static SRAM bytes (`+19`, plus `390` stack bytes during the memory test);
without `BENCHMARK`, the HEX still matched `cbeb0bb5e55d` (`82,314` flash,
`3,867` static SRAM).

The [`bench` command](../../../../../firmware/src/benchmark.c) checks Timer1
against a 512-cycle delay before timing, keeps the
[SD timeout interrupt](../../../../../firmware/lib/peripherals/mmc.c) running,
and covers:

| Path | What to time | Check the result |
| --- | --- | --- |
| AVR port I/O | Enable data pull-ups for `io_in` on an unused port; time `io_out` to the bank register separately. | Expect `FFh` on the idle bus and distinct test patterns in selected banks. |
| Z80 memory | Single bytes, 128-byte records within/across pages and banks, and a 64 KiB [banked transfer](../../../../../firmware/lib/bus/memory.c). | Compare every byte and guard bytes on either side. |
| IORQ dispatch | `iorq_dispatch` from port lookup through bus handoff for non-DMA selector reads/writes. | Read back each selector the guest writes. |
| DMA | Same interval for `SYS_INFO` and sequential record reads/writes. | Check mailbox reply and compare records after close and reopen. |
| Debugger | Stepping, counted breakpoint hits, and opcode watches (excluding final UART drain). | Check each stop, listing, and [GREET stops/disassembly](../../../hardware-validation.md#breakpoints-and-watches). |

## Verification

### Host, cross-revision, and documentation checks

- **Phase 1:** Passed `pio run -e host -t check` (including `io-no-video`,
  `io-timer-irq`, `dma-timer-irq`, `tms-multicolor`, and 62 Python tests),
  `pio run -e host -t integration` (`Z80CTRL_SUITE=benchmark` at `59975d0` and
  default suite at `8631492`), `avr-gcc -Wall -Wextra -Werror` on
  [gpio_probe.c](../../../../../firmware/test/avr/gpio_probe.c), Rev 6
  `FEAT_TIMER_IRQ=0`/`1` and `-DFEAT_TMS9918=0` builds,
  `python3 docs/check_links.py`, and `edits.py --task`.
- **Phases 2–3:** Passed `pio run -e host -t check` (71 host tests including
  `io_mock_test.c` J4 autodetect and `0x03` mask normalization,
  `dma_mock_test.c` `SYS_INFO` gating, and `cli_mock_test.c` `cli_base()`
  bounds), `pio run -e host -t integration`, `BOARD_REV=4` syntax checks,
  `avr-objdump -d` verification of `iorq_dispatch()` (`sbic 0x1e, 2; rjmp` at
  `0x54d2` and `0x5554`, `lds current_selector` at `0x54da` after
  `cpi r25, 0x05`, cold checks after `ret` at `0x55d2`/`0x560a`, 0 stack
  spills, `348 B`), `-DIOWAIT_RANGE=IOWAIT_NONE` and `-DFEAT_SST_FLASH=1`
  zero-warning Rev 6 builds, `docs/audit_doxygen.py` (all 7 profiles,
  0 warnings), `docs/check_links.py`, and `edits.py --task`.

### Rev 6 hardware runs

- **Phase 1:** `5×` regular and `3×` `--timed-smoke` at `59975d0`; `3×`
  regular, `3×` `--benchmark`, and `3×` `MD0:` per slice at `8631492` (all
  passing cleanup and readback).
- **Phase 2:** `3×` regular and `3×` `--benchmark` on Trial A and Trial B
  (`b9e0bd23c903`, `3f92f4fc4b77`). Live `survey` printed
  `Memory: 512K RAM (banked)`, `05-07 z80ctrl`, `08-0A floppy`,
  `10-11 acia0`, `12-13 acia1`, `14-15 acia2 (unattached)`,
  `16-17 acia3 (unattached)`, `A9-AA msxkey`, `78 512k ram`, and `FF sn76489`.
- **Phase 3 (final):** Earlier `7c57634527d7` passed single run
  `20261219-165720-848274594` (`UART0 passed in 150.766 s`). Final
  `8715b0bdab1a` passed `3×` regular runs (`20261219-180236-330165141`
  `150.588 s` incl. upload, `20261219-180506-931259646` `127.765 s`,
  `20261219-180714-714712499` `127.817 s`) and `3×` diagnostic `--benchmark`
  runs on `1b73574ce342` (`20261219-181028-686195171` `4.459 s`,
  `20261219-181033-158470390` `4.457 s`, `20261219-181037-647608082`
  `4.458 s`). Live `uart.log` confirmed `about` prints the `about features`
  hint, `survey` prints `Memory: 512K RAM (banked)` before `I/O wait: 00-FF`,
  and `about features` prints 20 sorted, parent-gated entries (omitting
  `xmodem_1k`).

### Installed board state

The final Phase 3 regular image (`8715b0bdab1a`, `85,822 B` flash, `3,871 B`
static SRAM) is installed and verified on `/dev/ttyUSB0`, matches
`firmware/.pio/build/rev6/firmware.hex`, and passed all 3 regular runs plus
the 3 diagnostic runs on `1b73574ce342`.

### Modified files

- **Firmware:** [io.h](../../../../../firmware/lib/bus/io.h),
  [io.c](../../../../../firmware/lib/bus/io.c) (removed `io_devices.h`),
  [memory.h](../../../../../firmware/lib/bus/memory.h),
  [memory.c](../../../../../firmware/lib/bus/memory.c),
  [z80.c](../../../../../firmware/lib/bus/z80.c),
  [avr_flags.h](../../../../../firmware/lib/avr/avr_flags.h),
  [avr_gpio.h](../../../../../firmware/lib/avr/avr_gpio.h),
  [avr_uart.h](../../../../../firmware/lib/avr/avr_uart.h),
  [avr_uart.c](../../../../../firmware/lib/avr/avr_uart.c),
  [acia.h](../../../../../firmware/lib/emulation/acia.h),
  [acia.c](../../../../../firmware/lib/emulation/acia.c),
  [control.c](../../../../../firmware/lib/emulation/control.c),
  [dma.c](../../../../../firmware/lib/emulation/dma.c),
  [emulation_config.h](../../../../../firmware/lib/emulation/emulation_config.h),
  [msxkey.h](../../../../../firmware/lib/emulation/msxkey.h),
  [msxkey.c](../../../../../firmware/lib/emulation/msxkey.c),
  [sn76489.h](../../../../../firmware/lib/peripherals/sn76489.h),
  [sn76489.c](../../../../../firmware/lib/peripherals/sn76489.c),
  [sst39sf0x0.h](../../../../../firmware/lib/peripherals/sst39sf0x0.h),
  [sst39sf0x0.c](../../../../../firmware/lib/peripherals/sst39sf0x0.c),
  [tms9918.c](../../../../../firmware/lib/peripherals/tms9918.c),
  [ihex.c](../../../../../firmware/lib/util/ihex.c),
  [src/io.c](../../../../../firmware/src/io.c),
  [src/memory.c](../../../../../firmware/src/memory.c),
  [src/file.c](../../../../../firmware/src/file.c),
  [cli.c](../../../../../firmware/src/cli.c),
  [cli_commands.h](../../../../../firmware/src/cli_commands.h),
  [benchmark.h](../../../../../firmware/include/benchmark.h), and
  [src/benchmark.c](../../../../../firmware/src/benchmark.c).
- **Config and build:** [avr.ini](../../../../../firmware/avr.ini),
  [Doxyfile](../../../../../firmware/Doxyfile),
  [doxygen-main.dox](../../../../../firmware/doxygen-main.dox),
  [avr_flags.py](../../../../../firmware/scripts/avr_flags.py),
  [host_checks.py](../../../../../firmware/scripts/host_checks.py),
  [targets.py](../../../../../firmware/scripts/targets.py), and
  [audit_doxygen.py](../../../../audit_doxygen.py).
- **Documentation:**
  [firmware-installation.md](../../../../guides/firmware-installation.md),
  [monitor.md](../../../../guides/monitor.md),
  [task-index.md](../../../../guides/task-index.md),
  [monitor-commands.md](../../../../reference/monitor-commands.md),
  [classic-jumpers.md](../../../../reference/classic-jumpers.md),
  [dma-and-byte-io.md](../../../../reference/dma-and-byte-io.md),
  [guest-assembly.md](../../../../reference/guest-assembly.md),
  [build-docs.md](../../../build-docs.md),
  [firmware-build.md](../../../firmware-build.md),
  [hardware-validation.md](../../../hardware-validation.md),
  [host-integration.md](../../../host-integration.md), and
  [romwbw-port.md](../../../romwbw-port.md).
- **Host mocks, integration, and Rev 6 checks:**
  [io_mock_test.c](../../../../../firmware/test/io_mock_test.c),
  [cli_mock_test.c](../../../../../firmware/test/cli_mock_test.c),
  [control_mock_test.c](../../../../../firmware/test/control_mock_test.c),
  [acia_mock_test.c](../../../../../firmware/test/acia_mock_test.c),
  [dma_mock_test.c](../../../../../firmware/test/dma_mock_test.c),
  [ihex_mock_test.c](../../../../../firmware/test/ihex_mock_test.c),
  [memory_transfer_mock_test.c](../../../../../firmware/test/memory_transfer_mock_test.c),
  [tms_multicolor_mock_test.c](../../../../../firmware/test/tms_multicolor_mock_test.c),
  [host_cases.py](../../../../../firmware/test/host_cases.py),
  [test_avr_flags.py](../../../../../firmware/test/test_avr_flags.py),
  [board.c](../../../../../firmware/test/integration/board.c),
  [guests.py](../../../../../firmware/test/integration/guests.py), and
  [checks.py](../../../../../firmware/test/rev6/checks.py).

### Measuring guest wait times

Without DMA, [iorq_dispatch](../../../../../firmware/lib/bus/io.c) can return
before the Z80 regains the bus, so neither whole-command timings nor AVR
dispatch timings isolate guest wait time. To measure that interval with a
logic analyzer, capture from `/IORQ` assertion to the rising edge of
`/BUSACK`. Measuring `/WAIT` alone misses the
[DMA transfer](../../../firmware-architecture.md#from-a-port-write-to-a-dma-reply)
because `/BUSRQ` releases `/WAIT` before the AVR takes the bus.
