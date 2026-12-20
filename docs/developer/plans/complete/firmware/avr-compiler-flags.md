# AVR compiler and linker flags

**Complete · 2026-12-20.** Full retest on `2edb69e` (91 extended builds with
and without `FEAT_DISASM=0`, 10 extra Order 2–4 hot-module and FatFs builds,
6 cold-modules-only size-flag variants, 19 Rev 6 diagnostic `--benchmark`
batches, and 6 `--timed-smoke` suites) confirmed uniform `-Os`, LTO,
`-mcall-prologues`, `-mrelax`, and `-Wl,--relax`. No `firmware/avr.ini` or
inlining-directive changes were needed. Final stock Rev 6 firmware uses
**84,030 B flash** and **3,835 B static SRAM** (HEX `b8e808f05828`;
`+1,716 B` flash and `−32 B` static SRAM vs `016ca8e`).

See the [flag reference](#flag-reference) for option descriptions and links to
the compiler and linker manuals.

## Outcome

**Final decision.**

- **Keep the existing link flags.** `-mcall-prologues` and
  `-mrelax`/`-Wl,--relax` save **7,584 B flash** (`+6,670 B` and `+1,030 B`
  individually when disabled) with zero static SRAM cost and keep hot-path
  short calls intact.
- **No global size flag paid off.** `-fno-move-loop-invariants` (`−510 B`),
  `-mstrict-X` (`−236 B`), `-flto-partition=1to1` (`−210 B`, `+1 B` SRAM),
  `-fno-partial-inlining` (`−260 B`), and `-fno-tree-scev-cprop` (`−142 B`)
  each introduced repeatable hardware regressions in exchange for small flash
  savings with ~47 KiB free on ATmega1284P.
- **Cold-only flags aren't worth build complexity.** GCC 7.3.0 LTO propagates
  `-mstrict-X` globally (`cold-strict-x` matches global `strict-x`
  byte-for-byte, including the extra `uart_tx_next` pushes), while
  `-fno-move-loop-invariants` stays per-TU (`−258 B` across 28 cold symbols,
  0.3% flash) — not enough to justify per-file build rules.
- **No per-module `-O2`/`-O3` override improved end-to-end workloads.**
  `O2-bus-io` (`+238 B`) and `O3-bus-io` (`+708 B`) both added extra 2-cycle
  `rjmp` branches on ports `05h`/`07h` and floppy `08h–0Ah`;
  `O2-iox-mcp23s17` (`+68 B`) cut raw bus microbenchmarks but un-inlined
  `iox0_read16` out of `bus_status`, regressing `debug-break` `+2.02%*`; and
  `O2-fatfs-ff` (`+3,524 B`) left `md0` flat and regressed `altcopy.com`
  `+2.33%*`.

**Key Rev 6 results.** Both endpoints use the same uniform `-Os`, LTO,
`-mcall-prologues`, `-mrelax`, and `-Wl,--relax` settings (see
[Measurements](#measurements) for all 91 builds and per-candidate board
tables):

| Metric | Original stock (`016ca8e`) | Final stock (`2edb69e`, `b8e808f05828`) | Change |
| --- | ---: | ---: | ---: |
| Regular Rev 6 flash | 82,314 B | 84,030 B | **+1,716 B (+2.08%)** |
| Static SRAM (excl. stack/heap) | 3,867 B | 3,835 B | **−32 B (−0.83%)** |
| Link savings (prologues + relax) | −6,770 B | **−7,584 B** | −814 B more saved |
| Slice 0 K→A copy (regular, `n=3`) | 3.4622 s | 2.7539 s | **−0.7083 s (−20.5%)** |
| Slice 0 A→K copy (regular, `n=3`) | 2.7256 s | 2.3133 s | **−0.4123 s (−15.1%)** |
| Slice 3 K→A copy (regular, `n=3`) | 4.6131 s | 1.9666 s | **−2.6465 s (−57.4%)** |
| Slice 3 A→K copy (regular, `n=3`) | 2.1968 s | 1.4765 s† | **−0.7203 s (−32.8%)** |

†Retains one 2.0477 s SD write stall in Pass 3 run 2; clean runs were
`1.1999 s` and `1.1818 s` (mean `1.1909 s`, **−45.8%** vs `016ca8e`).

**Limitations and notes.**

- SD card wear-leveling slowed `slice-3` syncs during the stock diagnostic
  `--timed-smoke` batch (`461k cyc` vs `~55k cyc` on later batches), so
  finalist decisions used SD-free and low-jitter metrics (`md0`, `debug-*`,
  `slice-*-dma-read`, `mreq-pair`, `floppy-*`).
- Disassembly confirmed apparent `−27%` to `−35%` `selector-out`/`selector-in`
  drops on `cold-no-loop-invariants` and `O2-bus-io` were diagnostic-only
  artifacts from GCC inlining `bench_dispatch_start()` into `iorq_dispatch()`
  under `-DFEAT_BENCHMARK=1`.
- No firmware code or build files changed, so host tests, Doxygen audits, and
  a Rank 5 one-directive inlining re-sweep were skipped. If the
  `O2-iox-mcp23s17` bus speedup is ever desired without un-inlining
  `iox0_read16` or adding per-file `-O2`, it would be cleaner as a direct
  source change in [mcp23s17.c](../../../../../firmware/lib/iox/mcp23s17.c).

## Original plan

Assess compiler and linker settings before and after code changes. Measure
distinct finalists under the
[shared test procedure](../../firmware-optimization/firmware-optimization.md#schedule-the-comparisons).
Preserve correct behavior, hot-path speed, and readability. Prefer the
smaller linked image when performance is equivalent.

## Ranked experiments

| Rank | Experiment | Decision | Regular flash Δ (`2edb69e`) | Primary Rev 6 result |
| ---: | --- | --- | ---: | --- |
| 1 | Apply `-O2`/`-O3` to one changed hot module | **Rejected** | `+4` to `+2,248 B` | `O2-bus-io`/`O3-bus-io` hurt port `05h`/`07h`/floppy branching; `O2-iox-mcp23s17` regressed `debug-break` `+2.02%*`; others flat/slower. |
| 2 | Recheck shared prologues and relaxation | **Kept both** | `−7,584 B` combined | Disabling relaxation costs `+1,030 B` (turns all hot `rcall`s to `call`); disabling prologues costs `+6,670 B`; `0 B` SRAM. |
| 3 | Isolate size flags (global, cold-only, LTO partition) | **Rejected** | `−142` to `−968 B` | Each global flag regressed hot paths or ISR pushes; `cold-no-loop-invariants` (`−258 B`) not worth per-file rules. |
| 4 | Compile only FatFs `ff.c` at `-O2` | **Rejected** | `+3,524 B` | Sped up seeks (`−8%` to `−16%`) and `read128` (`−1.35%*`), but `md0` flat and `altcopy.com` `+2.33%*`. |
| 5 | Recheck explicit inlining on a new flag set | **Skipped (baseline checked)** | `+0 B` | Flags unchanged; stock frames (`execute` 21 B, `bdos_execute` 76 B, `record_io` 171 B) and `ALWAYS_INLINE` helpers verified intact. |

### Trial log and rejected approaches

**`2edb69e` final recheck (terse):**

- `O2-bus-io` (`+238 B`, 162 insns) & `O3-bus-io` (`+708 B`, 162 insns): both
  emit `brne .+2; rjmp` on ports `05h`/`07h` and `brcc .+2; rjmp` on floppy
  `08h–0Ah` (vs `-Os` 153 insns falling straight through). `O2-bus-io` board
  `sel-o/i` drop (`−27%/−29%`) was a diagnostic `bench_dispatch_start()`
  inlining artifact; `O3-bus-io` skipped on board (identical `iorq_dispatch`
  layout, `+470 B` in cold `iorq_survey`/`iorq_init`).
- `O2-iox-mcp23s17` (`+68 B`): eliminated `iox0_set`/`iox0_clear` tail-jump
  into `iox0_write` (`mreq-pair` `−6.91%*`, `port-in/out` `−6.95%/−6.56%`,
  `read/write-window` `−2.00%/−1.87%`, `slice-0/3-dma-read` `−0.27%*`), but
  un-inlined `iox0_read16` out of `bus_status` (`106→58 B`), regressing
  `debug-break` `+2.02%*`, `md0` s0/s3 `+0.05%*/+0.06%*`, and `open` `+0.09%*`.
- `O2-bus-memory` (`+178 B`): `read/write-page` `−0.58%/−0.43%`, but
  `read-byte` `+1.40%` and `write-byte` `+0.64%`.
- `O2-avr-spi` (`+4 B`), `O2-bus-z80` (`+400 B`), `O2-emulation-dma`
  (`+282 B`), `O2-emulation-cpmfs` (`+2,248 B`), `O2-emulation-diskimg`
  (`+220 B`), `O2-peripherals-mmc` (`+236 B`): flat on `--benchmark` with extra
  flash.
- `O2-fatfs-ff` (`+3,524 B`, 4.2% of image): `f_write` no longer inlined into
  `ffw_write_exact`; `back-0/3` `−13.8%/−16.1%*`, `forward-0/3` `−7.8%/−7.7%*`,
  `open` `−1.16%*`, `read128` `−1.35%*`, `seqread` `−0.62%*` (−1.2 ms), but
  `md0` flat (`+0.01%/+0.00%`) and `altcopy.com` `+2.33%*`.
- `strict-x` / `cold-strict-x` (`−236 B`): GCC 7.3.0 LTO propagates
  `-mstrict-X` globally; both produce `c0afa55336c4` and add
  `push r28; push r29` to `uart_tx_next` (`138→144 B`).
- `no-loop-invariants` (`−510 B`): regressed `open` `+1.02%*`, `stat`
  `+0.91%*`, `read128` `+1.54%*`, `slice-0/3-dma-read` `+0.77%*/+0.82%*`,
  `floppy-read` `+1.25%*`, `floppy-control` `+2.43%*`, `boot` `+0.98%*`,
  `seqread` `+0.84%*`, `loadbin` `+1.20%*`, `selector-in` `+5.73%`, and
  `md0` s0/s3 `+0.07%*/+0.08%*`.
- `cold-no-loop-invariants` (`−258 B`): per-TU under LTO (28 cold symbols
  only; 13 hot modules untouched); `sel-o/i` drop (`−32.9%/−34.8%`) was a
  diagnostic `bench_dispatch_start()` inlining artifact; `port-in/out` `+1 cyc`.
- `partition-1to1` (`−210 B`, `+1 B` SRAM): deterministic on `2edb69e` (3×
  relinks identical) and gained `rcall`s, but regressed `port-in/out`
  `+0.91%/+0.72%`, `read/write-page` `+0.18%/+0.16%`, `debug-watch`
  `+0.48%*`, `slice-3-dma-read` `+0.11%*`, `seqread` `+0.26%*`, and `md0` s3
  `+0.02%*`. Combined `partition-1to1+no-loop-invariants` (`−728 B`) and
  all-3 (`−968 B`) inherited `port-in/out` `+1.26%/+1.05%` and `+1 B` SRAM.
- `no-tree-scev-cprop` (`−142 B`): cleanest `--benchmark` (`read/write-page`
  `−1.07%/−0.97%`), but regressed `floppy-write` `+1.15%*`,
  `altcopy-bdos-read` `+3.03%*` (`altcopy.com` `+2.63%*`), `open` `+0.11%*`,
  and `seqread` `+0.10%*`.
- `no-partial-inlining` (`−260 B`): regressed `read-byte` `+0.33%`,
  `read-record` `+0.15%`, and `write-byte` `+0.12%`.

**Earlier `7e0fc5d` selection record (pre-fast-seek, 82,314 B / 3,867 B):**

| Finalist | Flash Δ | Evidence and decision |
| --- | ---: | --- |
| `-mstrict-X` + `-flto-partition=1to1` + `-fno-move-loop-invariants` + `-O2` on `bus/io.c` | −966 | Selector round trips −3.12%; PIP ranges overlapped; slower watches, counted hits and sequential reads ruled it out. |
| `-mstrict-X` + `-O2` on `bus/io.c` and `bus/z80.c` | −16 | Short trials looked promising; full test exposed repeatable watch slowdown (`uart_tx_next` +2 pushes). |
| `-O2` on `bus/io.c` and `bus/z80.c` alone | +322 | Step tests ~−3.4%; no clear gain in regular file copies. Kept uniform `-Os`. |

## Measurements

### Final recheck at `2edb69e`

Toolchain: `avr-gcc` 7.3.0. Regular stock: `b8e808f05828` (**84,030 B flash**
= `83,682 text + 348 data`, **3,835 B static SRAM** = `348 data + 3,487 bss`).
Diagnostic stock: `593e393df2ba` (`-DFEAT_BENCHMARK=1`, **97,610 B flash**,
**4,114 B static SRAM**). Replay matched `avr_flags.py` byte-for-byte
(`O2-bus-io`: `84,268 B`, `a4f141c7133f`).

| Supporting data (`2edb69e`) | Contents |
| --- | --- |
| [Final extended screen](avr-compiler-flags/final-extended.csv) | All 91 `avr_flags.py --extended` builds, regular and `-DFEAT_DISASM=0`, with SHA-256 hashes and duplicates. |
| [Extra modules and cold-only flags](avr-compiler-flags/final-extra.csv) | Order 2–4 hot modules at `-O2`/`-O3`, FatFs `ff.c` at `-O2`, and 6 cold-modules-only size-flag variants. |
| [Final Rev 6 board runs](avr-compiler-flags/final-board.csv) | Means and min–max ranges for all 19 `--benchmark` (`n=3`) and 6 `--timed-smoke` (`n=3`) diagnostic builds (1,032 rows). |

#### Build screen and link layout (Ranks 1–4)

The 91 extended builds produced **79 distinct regular HEX images**.
Disassembler cost ranged from **2,066 to 3,486 flash bytes** (stock:
**2,088 B**, `84,030 − 81,942`). Twelve settings matched stock
byte-for-byte: `Os`, the original ten no-ops, plus
`-fno-tree-switch-conversion` (matching Pass 3's removal of
`CSWTCH.49` in `dma.c`).

**Rank 2 (link layout).** Static SRAM stayed at 3,835 B in all four
images. Disabling relaxation turned every hot-path `rcall` into `call`
(`debug_loop` `4→0`, `z80_run` `1→0`, `iorq_dispatch` `2→0`,
`record_io` `1→0`). Keep both `-mcall-prologues` and
`-mrelax`/`-Wl,--relax`.

| Shared prologues | Relaxation | Flash bytes | Δ vs stock | Δ at `7e0fc5d` |
| --- | --- | ---: | ---: | ---: |
| On | On | 84,030 | +0 | +0 |
| On | Off | 85,060 | +1,030 | +928 |
| Off | On | 90,700 | +6,670 | +5,968 |
| Off | Off | 91,614 | +7,584 | +6,770 |

**Rank 3 (size flags, cold-only LTO behavior and relink determinism).**

- **Cold-modules-only test.** Excluding 13 hot modules (`io.c`,
  `memory.c`, `z80.c`, `avr_uart.c`, `avr_spi.c`, `mcp23s17.c`,
  `dma.c`, `cpmfs.c`, `bdos.c`, `diskimg.c`, `floppy.c`,
  `mmc.c`, `ff.c`), `cold-strict-x` and `cold-strict-x+link` both
  reproduced global `strict-x` byte-for-byte (`83,794 B`,
  `c0afa55336c4`) — GCC 7.3.0 LTO merges `-mstrict-X` globally, so
  it still adds `push r28; push r29` to `uart_tx_next` (`138→144 B`).
  By contrast, `-fno-move-loop-invariants` stayed per-TU:
  `cold-no-loop-invariants` (with or without the link flag) saved
  **−258 B** (`83,772 B`, `8186f7200fea`), changing only 28 cold
  symbols (e.g. `mem_stream_from_file` `−88 B`, `breakwatch`
  `−32 B`) and leaving all 13 hot modules untouched.
- **LTO partitioning determinism.** All three `-flto-partition=`
  options were deterministic across three relinks from identical objects
  on both regular and diagnostic builds:
  - `partition-1to1`: reg `11237bfcc34b` (83,820 / 3,836), diag `0584472c8ba7` (97,394 / 4,115) — gained `rcall`s in `debug_loop` (`4→12`), `z80_run` (`1→3`), `record_io` (`1→6`), and `__vector_21`/`__vector_29` (`0→1`).
  - `partition-one`: reg `7b0807502654` (83,942 / 3,835), diag `22abaf5545b1` (97,574 / 4,114).
  - `partition-none`: reg `db97b61855e8` (84,020 / 3,835), diag `5ff2b2916cb2` (97,660 / 4,114).
- **Extended size winners.** `no-partial-inlining` (`83,770 B`,
  `−260 B`) and `no-tree-scev-cprop` (`83,888 B`, `−142 B`, only
  6 symbols changed: `next_slot` `−86 B`, `mem_iterate` `−34 B`,
  `dump_mem` `+20 B`, `f_getcwd` `−18 B`, `disasm_mem` `−14 B`,
  `mmc_disk_read` `−10 B`).

**Ranks 1 & 4 (hot modules and FatFs `ff.c` at `-O2`/`-O3`).**
All module-scoped builds linked with `-Os` and kept static SRAM at
3,835 B. Notable flash deltas vs `84,030 B`: `O2-avr-spi` `+4 B`,
`O2-emulation-floppy` `+42 B`, `O2-iox-mcp23s17` `+68 B`
(`bus_status` `106→58 B`), `O2-bus-memory` `+178 B`,
`O2-emulation-diskimg` `+220 B`, `O2-peripherals-mmc` `+236 B`,
`O2-bus-io` `+238 B`, `O2-emulation-dma` `+282 B`,
`O2-util-disasm` `+336 B`, `O2-emulation-fat` `+374 B`,
`O3-avr-spi` `+382 B`, `O2-bus-z80` `+400 B`,
`O2-emulation-bdos` `+1,162 B`, `O2-emulation-cpmfs` `+2,248 B`,
`O2-fatfs-ff` `+3,524 B` (`f_write` no longer inlined into
`ffw_write_exact`).

**Rank 5 (baseline inlining and stack frames on stock `2edb69e`).**
Uniform `-Os` remained the winner, so no directive re-sweep was run.
Disassembly confirmed `execute` `21 B` frame, `bdos_execute`
`76 B`, `record_io` `171 B`, `open_record` `15 B`,
`open_record_slow` `58 B`, `diskimg_init` `26 B`, and
`spi_xfer` `0 B`; all `ALWAYS_INLINE` helpers in `mcp23s17.c`
(`iox_cs_low`, `iox_cs_high`, `iox_spi_xfer`, `iox_spi_tx`) and
`z80.c` (`debug_hit`, `debug_filter_init`, `debug_filter_miss`,
`debug_clock_edge`, `handle_opfetch`, `lo_filter_rejects`) remain
fully inlined.

#### Rev 6 diagnostic benchmarks (`--benchmark`, `n=3`, 19 builds)

All 57 runs passed on Rev 6 (`/dev/ttyUSB0`, card `E94E-A264`,
marker `11f053528bf1`, 20 MHz AVR / 10 MHz Z80). Stock baseline
(`593e393df2ba`, runs `20261220-095159-277612864`,
`20261220-095203-774557285`, `20261220-095208-273819726`):
`selector-out` **73.1**, `selector-in` **69.1**, `sys-info`
**3,088.9**, `port-in` **331.0**, `port-out` **357.5**,
`read-page` **1,849.4**, `write-page` **2,113.1** cycles/op.

| Candidate | Reg flash Δ | SRAM Δ | Diag HEX | `sel-o` / `sel-i` | `sys-info` | `port-in` / `out` | `read` / `write-page` |
| --- | ---: | ---: | --- | ---: | ---: | ---: | ---: |
| `strict-x` | −236 | +0 | `852a056925c6` | −0.01% / −0.09% | −0.01% | +0.00% / −0.08% | −0.03% / +0.01% |
| `no-loop-invariants` | −510 | +0 | `26fb808d114f` | −4.09% / +5.73% | +0.10% | +0.30% / +0.22% | −0.12% / −0.25% |
| `cold-no-loop-invariants`† | −258 | +0 | `d9919d819a18` | −32.86% / −34.80% | −0.75% | +0.30% / +0.16% | −0.10% / −0.24% |
| `partition-1to1` | −210 | +1 | `0584472c8ba7` | −1.39% / −1.54% | −0.12% | +0.91% / +0.72% | +0.18% / +0.16% |
| `partition-1to1+no-loop-invariants` | −728 | +1 | `71d5d8bc2dd0` | +4.11% / −5.85% | −0.02% | +1.26% / +1.05% | +0.08% / −0.10% |
| `strict-x+partition-1to1+no-loop-invariants` | −968 | +1 | `ea4aa249fd5e` | +4.06% / −5.91% | −0.02% | +1.26% / +0.98% | +0.09% / −0.13% |
| `no-partial-inlining` | −260 | +0 | `28a33a2afb36` | −0.02% / −0.05% | −0.01% | +0.00% / +0.00% | +0.01% / −0.12% |
| `no-tree-scev-cprop` | −142 | +0 | `1b91018db4ab` | −0.02% / −0.06% | −0.01% | +0.00% / +0.00% | −1.07% / −0.97% |
| `O2-bus-io`† | +238 | +0 | `6afb531e4c9d` | −27.35% / −29.05% | −0.65% | +0.00% / −0.07% | +0.00% / +0.02% |
| `O2-bus-z80` | +400 | +0 | `627b6d3a5a2a` | +0.05% / −0.07% | −0.01% | +0.00% / −0.08% | +0.00% / +0.00% |
| `O2-bus-memory` | +178 | +0 | `cf8bea4098c7` | −0.02% / −0.05% | +0.06% | +0.00% / −0.08% | −0.58% / −0.43% |
| `O2-avr-spi` | +4 | +0 | `8ffff543429d` | +0.00% / −0.06% | −0.01% | +0.00% / +0.00% | +0.04% / +0.01% |
| `O2-iox-mcp23s17` | +68 | +0 | `0ad1c8b3ed48` | −0.02% / −0.08% | −0.53% | −6.95% / −6.56% | −0.49% / −0.46% |
| `O2-emulation-dma` | +282 | +0 | `0bac60bf4a82` | +0.02% / −0.09% | −0.52% | +0.00% / +0.00% | −0.04% / +0.00% |
| `O2-emulation-cpmfs` | +2,248 | +0 | `92ab0ab0cd2d` | +0.06% / −0.01% | −0.01% | +0.00% / −0.08% | +0.05% / −0.02% |
| `O2-emulation-diskimg` | +220 | +0 | `7bebc5b38ca6` | +0.01% / −0.08% | +0.40% | +0.00% / −0.12% | −0.03% / +0.00% |
| `O2-peripherals-mmc` | +236 | +0 | `aab4e3022379` | −0.02% / −0.10% | −0.01% | +0.00% / −0.12% | +0.01% / −0.02% |
| `O2-fatfs-ff` | +3,524 | +0 | `29b09838f75f` | +0.04% / −0.01% | −0.01% | +0.00% / +0.03% | +0.03% / −0.03% |

†Diagnostic-only artifact: disassembly confirmed both `cold-no-loop-invariants`
and `O2-bus-io` inlined `bench_dispatch_start()` directly into
`iorq_dispatch()` under `-DFEAT_BENCHMARK=1`, saving the timer-call
overhead without changing the uninstrumented dispatch path.
`O2-bus-memory` also regressed `read-byte` `+1.40%` and
`write-byte` `+0.64%`.

#### Rev 6 timed smoke (`--timed-smoke`, `n=3`, 6 builds)

Stock baseline runs: `20261220-095228-491486256`,
`20261220-095444-452825615`, `20261220-095700-034609699`. During the
stock diagnostic batch, SD card wear-leveling slowed `slice-3` syncs
(`461k cyc` vs `~55k cyc` on later batches), so decisions rely on
SD-free and low-jitter metrics below. An asterisk (`*`) marks a
non-overlapping range vs stock.

| Metric | Stock (cyc or s) | `O2-iox-mcp23s17` | `no-tree-scev-cprop` | `O2-fatfs-ff` | `no-loop-invariants` | `partition-1to1` |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `open` | 122,776.0 | +0.09%\* | +0.11%\* | −1.16%\* | +1.02%\* | +0.13%\* |
| `read128` | 8,720.7 | −0.15% | +0.10% | −1.35%\* | +1.54%\* | −0.23% |
| `write512` | 15,960.0 | −0.02% | −0.20%\* | −0.43%\* | −0.16% | −0.34%\* |
| `back-0` / `back-3` | 185,060 / 3,893,483 | −0.02% / +0.01% | +0.00% / +0.01%\* | −13.76%\* / −16.13%\* | +0.78%\* / +0.65%\* | +0.02% / +0.00% |
| `forward-0` / `forward-3` | 2,474.7 / 2,481.8 | +0.00% / −0.29% | +0.29% / +0.29% | −7.76%\* / −7.74%\* | +0.57% / +0.57% | −0.57% / −0.29% |
| `debug-step` | 1,292.1 | −0.39% | −0.47% | −0.47% | −2.71%\* | −0.78%\* |
| `debug-break` | 481.0 | +2.02%\* | +0.09% | +0.03% | −0.63%\* | −0.01% |
| `debug-watch` | 5,398.0 | −0.41%\* | −0.16%\* | −0.12% | +0.17% | +0.48%\* |
| `mreq-pair` | 231.7 | −6.91%\* | +0.00% | +0.19% | +0.00% | +0.00% |
| `floppy-read` / `write` | 445.5 / 218.6 | −0.66% / −0.02% | −0.60% / +1.15%\* | −0.61% / −1.22% | +1.25%\* / −0.94% | −0.94%\* / −0.39% |
| `slice-0-dma-read` | 18,394.1 | −0.27%\* | −0.05% | −0.53%\* | +0.77%\* | +0.07% |
| `slice-3-dma-read` | 18,387.4 | −0.27%\* | +0.06% | −0.47%\* | +0.82%\* | +0.11%\* |
| `md0` s0 / s3 | 2.8843 / 2.2104 s | +0.05%\* / +0.06%\* | +0.00% / +0.01% | +0.01% / +0.00% | +0.07%\* / +0.08%\* | +0.02% / +0.02%\* |
| `seqread.com` | 0.1859 s | −0.07%\* | +0.10%\* | −0.62%\* | +0.84%\* | +0.26%\* |
| `altcopy.com` | 1.1774 s | +0.72% | +2.63%\* | +2.33%\* | +2.65%\* | +1.52% |
| `loadbin` | 0.0767 s | +0.04% | −0.07% | −0.02% | +1.20%\* | +0.15% |

### Historical screening at `7e0fc5d`

Pre-Order-1/2/3/4 builds and board screens retained below for historical
reference and anchor compatibility.

#### AVR compiler and linker settings

The first builds at `7e0fc5d` used separate output directories. The
compiler and linker commands confirmed the selected flags. All four
images differed and used 3,867 bytes of static SRAM (+0).

| Shared prologues | Relaxation | Flash bytes | Δ vs stock |
| --- | --- | ---: | ---: |
| On | On | 82,314 | +0 |
| On | Off | 83,242 | +928 |
| Off | On | 88,282 | +5,968 |
| Off | Off | 89,084 | +6,770 |

##### Screen compiler and linker options

The initial [flag comparison](../../../firmware-build.md#compare-avr-compiler-and-linker-options)
covered global flags, combinations and per-module overrides beyond
the original project settings.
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
[stock build](../../../../../firmware/avr.ini) enables shared call prologues
(`-mcall-prologues`) and relaxation (`-mrelax` and `-Wl,--relax`). Test
each option alone, both together and neither. Keep the toolchain, features and
other flags fixed.

Repeat the [disassembler size comparison](disassembler-size.md#measurement-method)
by running the same screen with `PLATFORMIO_BUILD_FLAGS=-DFEAT_DISASM=0`
in a new directory. Across all 85 configurations, enabling the decoder
cost 1,954 to 2,662 flash bytes. It cost 1,962 bytes on both stock and
the leading candidate. That cost rose to 2,270 bytes with `-O2` on
`util/disasm.c` and 2,320 with `-O2` on all five modules.

The AVR flags have no effect on the host executable. Reuse the host run
and the stock hardware baseline for the first comparison. Run the full
set of benchmarks and board checks for each promising configuration on the
same board, card and clock. Follow the [same schedule](../../firmware-optimization/firmware-optimization.md#schedule-the-comparisons)
for the final comparison.

Keep the original stock results for the final comparison. After reviewing
inlining, record which settings best meet the [priorities](../../firmware-optimization/firmware-optimization.md#original-plan)
and why. Use the selected settings for all code-level experiments.

On an earlier 101,316-byte baseline, linker relaxation saved 854 flash bytes,
shared call prologues saved 5,484 and the combined link saved 6,442. On
the 92,472-byte shared BDOS build, the combined link used 87,364 flash
bytes (−5,108) with static SRAM at 3,949 bytes in both builds.

##### How to read the archived screens

The [first build comparison](avr-compiler-flags/compiler-results.csv)
uses `stock` for uniform `-Os` (`cbeb0bb5e55d`). In the
[extended recheck](avr-compiler-flags/recheck-extended.csv) the
label `stock` instead identifies the two-module `-O2` control
(`b6c96243db0c`). Its `Os` row is the original reference. Compare
absolute sizes or match hashes before using the delta columns.
The expanded screen had 91 rows and 80 distinct images. The explicit
two-module entry duplicated the new control.

| Supporting data | How to compare the samples |
| --- | --- |
| [Additional builds](avr-compiler-flags/builds.csv) | Compare flash, SRAM and HEX hashes within a series. Each series has its own control. |
| [Initial board screen](avr-compiler-flags/hardware-results.csv) | Match the image and operation before comparing the three batches. Units vary by operation. |
| [Timed smoke tests](avr-compiler-flags/timed-results.csv) | Compare the first finalist with stock. Divide cycle totals by count. Preserve whole-copy times in seconds. |
| [Follow-up screen](avr-compiler-flags/follow-up.csv) | Five samples in cycles per operation for each of seven diagnostic builds. |
| [Finalist verification](avr-compiler-flags/verification.csv) | Compare `strict-x+O2-bus-io+O2-bus-z80` with the stock means. Only the candidate's individual runs appear here. |
| [Local optimization](avr-compiler-flags/local.csv) | Compare `stock` and `local` with and without diagnostics. The [step trials](debugger-optimization/stepping.csv) cover the separate debugger changes. |
| [Directive trials](avr-compiler-flags/inlining.csv) | Compare each removal with the baseline row for the same flag set. The source lines refer to the tested snapshot. |

The following ten individual settings reproduced the original stock
HEX. Check for identical images again after code changes.

- `-fipa-cp-clone`, `-fno-ipa-ra`, `-fno-caller-saves`
- `-fno-inline-atomics`, `-fno-inline-functions`
- `-fno-schedule-insns`, `-fno-schedule-insns2`
- `-fno-tree-loop-distribute-patterns`, `-fno-tree-loop-distribution`,
  `-fno-tree-loop-if-convert`

Other size results from the original screen help narrow the final pass.
Disabling LTO cost 2,942 flash and 4 static SRAM bytes. Global `-O1`
cost 11,174 flash bytes and saved 24 static SRAM bytes. The global
`-flto-partition=one` and `none` alternatives saved 174 and 100 flash
bytes respectively with no static SRAM change. These figures alone
give no timing result.

##### Diagnostic results

All 30 [board batches](../../../hardware-validation.md#time-bus-operations)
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

##### Uninstrumented comparison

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
and 1.11% for `SYS_INFO`. These times include the [guest wait](iorq-optimization.md#measuring-guest-wait-times).
The linked `mem_read_page` and `mem_write_page` instruction
sequences were unchanged. `iorq_dispatch` grew from 226 to 250 bytes,
`record_io` shrank from 1,128 to 1,096 and `breakwatch` shrank from
1,164 to 1,132. The debugger loop shrank from 504 to 498 bytes.

All ten smoke tests passed, including GREET stops, the 40 [PIP copies](../../../hardware-validation.md#time-a-cpm-file-copy),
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

##### Debugger and sequential records

Three [timed smoke rehearsals](../../../hardware-validation.md#time-debugger-operations-and-sequential-records)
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

##### Follow-up flag comparison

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

The [flag script](../../../firmware-build.md#compare-avr-compiler-and-linker-options)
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

##### Local optimization of the bus modules

The [extended record timer](../../../hardware-validation.md#time-debugger-operations-and-sequential-records)
originally counted Timer1 wraps during record tests only. It checked
a forced wrap before each slice. A host test checked all 16,711,680
valid tick values, a pending overflow and saturation. Three timed rehearsals
passed. Compare diagnostic results only between images with this timer.

The regular `O2-bus-io+O2-bus-z80` image `b6c96243db0c` uses
82,636 flash bytes (+322) and 3,867 static SRAM bytes (+0) against
the original `-Os` image `cbeb0bb5e55d`. The flag script reproduced
the original 85 regular images. The expanded screen produced 80
distinct images from 91 builds. The disassembler costs 2,012 flash
bytes with local `-O2`, up from 1,962 bytes.

Five runs per regular image gave these means. Each guest command
checks 4,096 results. Each [debugger run](debugger-optimization.md#debugger-trials) checks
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

##### Recheck inlining after flag changes

Whenever AVR optimization flags change, first measure the new build with
the existing directives to isolate the effect of the flags. Then hold the
new flags fixed and compare each explicit `inline`, `always_inline` and
`noinline` with GCC's default choice for that function. Include macros
such as `DISASM_INLINE`, `NOINLINE` and `MEMSTREAM_NOINLINE`. Preserve
linkage and unrelated attributes such as `noclone`.

Test one directive at a time against the same baseline for that flag set.
Group identical HEX files before scheduling board time. For different
images, inspect the [function and its callers](disassembler-size.md#disassembler-inlining)
even when the byte counts match.

Use the [code optimization checks](../../firmware-optimization/firmware-optimization.md#choose-and-verify-a-code-optimization)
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

All three have the same caller, [`execute`](../../../../../firmware/lib/emulation/dma.c).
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

#### Recheck the AVR settings on the final code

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

## Verification

- **Rev 6 `--benchmark` (`n=3` × 19 builds = 57 passing runs):** card
  `E94E-A264`, marker `11f053528bf1`, 20 MHz AVR / 10 MHz Z80. Stock
  `593e393df2ba` run IDs: `20261220-095159-277612864`,
  `20261220-095203-774557285`, `20261220-095208-273819726`.
- **Rev 6 `--timed-smoke` (`n=3` × 6 builds = 18 passing runs):** stock
  `593e393df2ba` run IDs: `20261220-095228-491486256`,
  `20261220-095444-452825615`, `20261220-095700-034609699`.
- **Installed board state:** regular stock `b8e808f05828` restored and
  verified on `/dev/ttyUSB0` (`avrdude`: `84030 bytes of flash verified`).
- **Skipped checks:** no firmware or build files changed, so host tests,
  Doxygen audits, and Rank 5 directive re-sweeps were not rerun.
- **Documentation checks:** `python3 docs/check_links.py` and
  `python3 -B .github/ci/edits.py --task` passed after reorganizing and
  archiving.

## Flag reference

The [comparison script](../../../../../firmware/scripts/avr_flags.py) tests
single options and combinations. Each flag below links to the GCC 7.3.0
manual, GCC option definitions or GNU ld documentation. The tables
describe what the option requests. A change in settings can still
produce an identical HEX. For the two links to `common.opt`, search
for `finline-atomics` or `ftree-scev-cprop`.

### Optimization levels and AVR instructions

| Flag | Effect |
| --- | --- |
| [`-Os`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-Os) | Favors small code. Starts with most of `-O2` and avoids several transformations that tend to increase size. |
| [`-O1`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-O1) | Enables a basic set of speed and size optimizations with less compiler work. |
| [`-O2`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-O2) | Adds more analysis and optimization for speed, including across functions. |
| [`-O3`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-O3) | Adds more aggressive inlining and loop transformations. These can duplicate code. |
| [`-mmcu=atmega1284p`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/AVR-Options.html#index-mmcu) | Selects the target chip, its instruction set and device-specific link settings. |
| [`-mcall-prologues`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/AVR-Options.html#index-mcall-prologues) | Shares register save and restore routines between functions to reduce repeated instructions. |
| [`-mrelax`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/AVR-Options.html#index-mrelax) | Tells the assembler and linker to allow shorter AVR calls and jumps when the destination is close enough. |
| [`-Wl,--relax`](https://sourceware.org/binutils/docs/ld/Options.html#index-_002d_002drelax) | Requests relaxation directly at link time. PlatformIO passes `-mrelax` only when compiling this project. |
| [`-mstrict-X`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/AVR-Options.html#index-mstrict-X) | Restricts the AVR X pointer to native addressing modes. This avoids extra instructions to emulate a constant offset. |
| [`-maccumulate-args`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/AVR-Options.html#index-maccumulate-args) | Reserves stack space for outgoing arguments once per function, reducing stack adjustments at calls. |
| [`-mbranch-cost=1`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/AVR-Options.html#index-mbranch-cost-1), [`-mbranch-cost=2`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/AVR-Options.html#index-mbranch-cost-1) | Sets the compiler’s estimate of branch cost to 1 or 2. A higher value favors alternatives to branching. |

### Link-time optimization and layout

Link-time optimization (LTO) lets GCC optimize across source files.
Partitioning controls how GCC divides the program for code generation.
Changing the layout can move a call outside the range of `rcall`.

| Flag | Effect |
| --- | --- |
| [`-flto`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-flto) | Saves GCC’s intermediate code in the objects and optimizes it together at link time. |
| [`-fno-lto`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-flto) | Disables LTO. The script also removes the plugin and LTO object options for this comparison. |
| [`-fuse-linker-plugin`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fuse-linker-plugin) | Lets the linker tell GCC which symbols it needs, including those in static libraries. |
| [`-fno-fat-lto-objects`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ffat-lto-objects) | Omits the extra copy of native code from LTO objects. Linking these objects requires LTO support. |
| [`-ffat-lto-objects`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ffat-lto-objects) | Keeps native code alongside the LTO representation. The [module report](code-size-optimization.md#linked-image) uses it to identify symbol owners. |
| [`-flto-partition=1to1`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-flto-partition) | Follows the original source file boundaries when dividing the program. |
| [`-flto-partition=one`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-flto-partition) | Sends the program through the partitioning machinery as one partition. |
| [`-flto-partition=none`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-flto-partition) | Skips partitioning and runs optimization and code generation in the link-time compiler process. |
| [`-ffunction-sections`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ffunction-sections) | Gives each function its own section so the linker can discard it independently. |
| [`-fdata-sections`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fdata-sections) | Places each data object in a separate section so unused data can be discarded. |
| [`-Wl,--gc-sections`](https://sourceware.org/binutils/docs/ld/Options.html#index-_002d_002dgc_002dsections) | Removes unreachable input sections from the linked image. |
| [`-Wl,--sort-section=name`](https://sourceware.org/binutils/docs/ld/Options.html#index-_002d_002dsort_002dsection_003dname) | Sorts matching input sections by name, which can change the distance between functions. |
| [`-frandom-seed`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Developer-Options.html#index-frandom-seed) | Supplies a seed for GCC-generated identifiers to help reproduce builds. A fixed seed alone did not stabilize the [diagnostic link](#follow-up-flag-comparison). |

### Inlining and analysis across functions

GCC uses `-fno-` to disable a particular optimization. Some links point
to the manual entry for the corresponding positive option. Other passes
can still produce similar code.

| Flag | Effect |
| --- | --- |
| [`-finline-limit=20`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-finline-limit), [`-finline-limit=60`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-finline-limit), [`-finline-limit=120`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-finline-limit) | Adjusts inlining thresholds in GCC’s estimated instruction units. Use these as estimates when comparing linked code. |
| [`-fno-inline`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fno-inline) | Suppresses inlining except for functions marked `always_inline`. |
| [`-fno-early-inlining`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fearly-inlining) | Skips early expansion of small wrappers before the main inlining decisions. |
| [`-fno-inline-functions`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-finline-functions) | Disables the general search for profitable functions to inline. |
| [`-fno-inline-functions-called-once`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-finline-functions-called-once) | Disables the special preference for inlining a static function with one call site. |
| [`-fno-inline-small-functions`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-finline-small-functions) | Disables the rule favoring expansion when a function body looks smaller than the call. |
| [`-fno-partial-inlining`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fpartial-inlining) | Disables copying just part of a function into its caller. |
| [`-fno-inline-atomics`](https://raw.githubusercontent.com/gcc-mirror/gcc/releases/gcc-7.3.0/gcc/common.opt) | Disables inline expansion of `__atomic` operations that could use lock-free instructions. |
| [`-fipa-cp-clone`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fipa-cp-clone) | Allows specialized copies of functions for known constant arguments. |
| [`-fipa-pta`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fipa-pta) | Analyzes what pointers can refer to across function calls. |
| [`-fno-ipa-cp`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fipa-cp) | Disables propagation of constant arguments between functions. |
| [`-fno-ipa-icf`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fipa-icf) | Disables merging equivalent functions and read-only objects. |
| [`-fno-ipa-ra`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fipa-ra) | Disables reusing caller-saved registers that GCC knows a callee leaves untouched. |
| [`-fno-ipa-sra`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fipa-sra) | Disables rewriting function parameters to drop unused arguments or pass individual values instead of aggregates. |

The [directive trials](#recheck-inlining-after-flag-changes) also vary
source annotations. [`inline`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Inline.html) suggests expanding a function at its calls.
[`always_inline`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Common-Function-Attributes.html#index-always_005finline-function-attribute) requires expansion of eligible direct calls.
[`noinline`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Common-Function-Attributes.html#index-noinline-function-attribute) blocks expansion and [`noclone`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Common-Function-Attributes.html#index-noclone-function-attribute) blocks specialized copies.

### Branches, registers and instruction ordering

| Flag | Effect |
| --- | --- |
| [`-fno-guess-branch-probability`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fno-guess-branch-probability) | Turns off heuristic estimates of which branch is more likely. |
| [`-fno-reorder-blocks`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-freorder-blocks) | Disables rearranging basic blocks to reduce branches along likely paths. |
| [`-fno-jump-tables`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Code-Gen-Options.html) | Avoids dispatching a `switch` through a table of jump targets. |
| [`-fno-tree-switch-conversion`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-switch-conversion) | Disables replacing simple `switch` assignments with data lookups. |
| [`-fno-code-hoisting`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fcode-hoisting) | Disables moving a computation shared by several paths ahead of the branch. |
| [`-fno-crossjumping`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fcrossjumping) | Disables sharing identical instruction sequences at the ends of control-flow paths. |
| [`-fno-tree-tail-merge`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-tail-merge) | Disables merging common endings earlier, while GCC still works with higher-level expressions. |
| [`-fno-caller-saves`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fcaller-saves) | Disables keeping values across calls by saving and restoring call-clobbered registers around each call. |
| [`-fno-split-wide-types`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fsplit-wide-types) | Keeps the register pieces of a wide value together during allocation. |
| [`-fno-schedule-insns`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fschedule-insns) | Disables instruction reordering before register allocation. |
| [`-fno-schedule-insns2`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fschedule-insns2) | Disables the second scheduling pass after register allocation. |

### Loops and expressions

The `tree` passes work on GCC’s higher-level program representation.
Later passes work on operations closer to the target instructions.

| Flag | Effect |
| --- | --- |
| [`-fno-move-loop-invariants`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fmove-loop-invariants) | Disables the later pass that moves calculations unchanged across iterations out of loops. |
| [`-fno-tree-loop-im`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-loop-im) | Disables the earlier pass that moves invariant expressions such as eligible calls out of loops. |
| [`-fno-tree-loop-optimize`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-loop-optimize) | Disables the main group of higher-level loop optimizations. |
| [`-fno-tree-loop-ivcanon`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-loop-ivcanon) | Disables creation of a standard loop counter to simplify iteration-count analysis. |
| [`-fno-tree-loop-if-convert`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-loop-if-convert) | Disables attempts to remove conditional branches from inner loops. |
| [`-fno-tree-loop-distribution`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-loop-distribution) | Disables splitting a loop into separate loops for independent operations. |
| [`-fno-tree-loop-distribute-patterns`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-loop-distribute-patterns) | Disables separating patterns such as array initialization for replacement with a library call. |
| [`-fno-tree-scev-cprop`](https://raw.githubusercontent.com/gcc-mirror/gcc/releases/gcc-7.3.0/gcc/common.opt) | Stops propagating values inferred from how variables change on successive iterations. |
| [`-fno-gcse`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fgcse) | Disables a low-level pass that reuses expressions computed in other basic blocks. |
| [`-fno-tree-fre`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-fre) | Disables eliminating expressions already computed on every incoming path. |
| [`-fno-tree-pre`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-pre) | Disables eliminating expressions already computed on some incoming paths. |
| [`-fno-tree-bit-ccp`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-bit-ccp) | Disables propagation of known individual bits and pointer alignment. |
| [`-fno-tree-copy-prop`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-copy-prop) | Disables replacing copies of values with their original sources. |
| [`-fno-tree-dominator-opts`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-dominator-opts) | Disables simplifications based on earlier blocks that every path to the current block must visit. |
| [`-fno-tree-forwprop`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-forwprop) | Disables substituting earlier expressions into later uses to simplify them. |
| [`-fno-tree-sra`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-sra) | Disables breaking local aggregates into separate scalar values. |
| [`-fno-tree-ter`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-ter) | Disables substituting a temporary’s defining expression at its single use before generating instructions. |
| [`-fno-tree-vrp`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-vrp) | Disables propagating known value ranges to simplify comparisons and bounds checks. |

### Build controls

The [AVR configuration](../../../../../firmware/avr.ini) and comparison script
also use these options to select inputs, diagnostics and link behavior.
Keep them fixed within a comparison unless testing that specific change.
[`-Werror=`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Warning-Options.html#index-Werror_003d) promotes the named warning to an error.

| Flag | Effect |
| --- | --- |
| [`-std=gnu11`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/C-Dialect-Options.html#index-std-1) | Compiles C11 with GNU extensions. |
| [`-D`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Preprocessor-Options.html#index-D) | Defines a preprocessor macro. `-DFEAT_BENCHMARK=1` adds diagnostics and `-DFEAT_DISASM=0` omits the disassembler. |
| [`-I`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Directory-Options.html#index-I), [`-L`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Directory-Options.html#index-L) | Adds a header search directory or a library search directory, respectively. |
| [`-Wall`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Warning-Options.html#index-Wall) | Enables a set of common warnings. |
| [`-Werror=return-type`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Warning-Options.html#index-Wreturn-type) | Treats missing or inappropriate function return values as errors. |
| [`-Werror=uninitialized`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Warning-Options.html#index-Wuninitialized) | Fails the build on uses GCC diagnoses as uninitialized. |
| [`-Werror=maybe-uninitialized`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Warning-Options.html#index-Wmaybe-uninitialized) | Also fails when GCC finds a path on which a value may be uninitialized. |
| [`-Werror=incompatible-pointer-types`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Warning-Options.html#index-Wincompatible-pointer-types) | Rejects pointer conversions GCC diagnoses as incompatible. |
| [`-Wl,`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Link-Options.html#index-Wl) | Passes the following comma-separated arguments to GNU ld through the GCC driver. |
| [`-Wl,--start-group`](https://sourceware.org/binutils/docs/ld/Options.html#index-groups-of-archives) and [`-Wl,--end-group`](https://sourceware.org/binutils/docs/ld/Options.html#index-groups-of-archives) | Mark a group of archives for repeated searches to resolve circular references. |
| [`-lm`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Link-Options.html#index-l) | Links the math library. |
