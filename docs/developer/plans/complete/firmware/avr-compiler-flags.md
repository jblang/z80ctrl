# AVR compiler and linker flags

**Complete · 2026-12-20.** A full retest on `2edb69e` kept uniform `-Os`, LTO,
`-mcall-prologues`, `-mrelax` and `-Wl,--relax`. No setting in
`firmware/avr.ini` or inlining directive changed. Commit `75b559f` records the
result. Stock Rev 6 uses 84,030 bytes of flash and 3,835 of static SRAM
(`b8e808f05828`).

See [Compare AVR compiler and linker options] to run the screen again and the
[flag reference](#flag-reference) for what each option does. The [overview]
compares the first and last builds of the series. The [full plan] has the
original tables and narrative.

## Outcome

- **Keep the link flags.** Shared prologues and relaxation together save 7,584
  flash bytes and no static SRAM. Without relaxation every hot `rcall` turns
  into a `call`.
- **Keep `-Os` everywhere.** No `-O2` or `-O3` override for a single module
  improved a complete workload.
- **Add no size flag.** The five best global flags save 142 to 510 bytes each.
  All five made some code path worse, and about 46 KiB of flash is free.
- **Don't build cold modules separately.** The one flag that stayed within its
  source files saved 258 bytes (0.3%), too little to justify per-file build
  rules.
- **Leave the inlining directives alone.** The flags didn't change, so the
  directive screen was not repeated on the final code.

### Rejected on the final code

Deltas are against stock at `2edb69e`. An asterisk marks a range that doesn't
overlap stock over three runs.

| Candidate | Flash | Why it was dropped |
| --- | ---: | --- |
| `-fno-move-loop-invariants` | −510 | `open` +1.02%\*, `stat` +0.91%\*, `read128` +1.54%\*, slice reads +0.77%\* and +0.82%\*, `floppy-read` +1.25%\*, `floppy-control` +2.43%\*, `boot` +0.98%\*, `loadbin` +1.2%\*, `selector-in` +5.7%\*, `MD0:` +0.07%\* and +0.08%\*. |
| `-fno-partial-inlining` | −260 | `read-byte` +0.33%\* and `read-record` +0.15%\*. |
| `-mstrict-X` | −236 | Adds `push r28; push r29` to `uart_tx_next` in the UART interrupt (138 → 144 bytes). Bus benchmarks were flat. |
| `-flto-partition=1to1` | −210 | One more SRAM byte. `port-in` +0.91%\*, `port-out` +0.72%\*, page reads and writes +0.18%\* and +0.16%\*, `debug-watch` +0.48%\*, `seqread` +0.26%\*, `MD0:` slice 3 +0.02%\*. |
| `-fno-tree-scev-cprop` | −142 | Best bus results (page reads −1.07%\*, writes −0.97%\*), but `floppy-write` +1.15%\*, `altcopy` +2.6%\*, `open` +0.11%\*, `seqread` +0.10%\*. |
| `1to1` + no loop invariants | −728 | One more SRAM byte. Ports +1.26%\* and +1.05%\*. |
| All three size flags | −968 | One more SRAM byte. Ports +1.26%\* and +0.98%\*. |
| `-mstrict-X`, cold modules only | −236 | Same HEX as the global flag. |
| `-fno-move-loop-invariants`, cold modules only | −258 | Changed 28 cold symbols and no hot module. Ports one cycle slower. |
| `-O2` on `bus/io.c` | +238 | Extra two-cycle `rjmp` on ports `05h`, `07h` and `08h–0Ah`. `iorq_dispatch` 153 → 162 instructions. |
| `-O3` on `bus/io.c` | +708 | Same dispatch code, 470 more bytes in cold `iorq_survey` and `iorq_init`. Not run on the board. |
| `-O2` on `iox/mcp23s17.c` | +68 | Ports −6.95%\* and −6.56%\*, `mreq-pair` −6.91%\*, window copies −2.00%\* and −1.87%\*, slice reads −0.27%\*. It moved `iox0_read16` out of line from `bus_status` (106 → 58 bytes), so `debug-break` +2.02%\*, `MD0:` +0.05%\* and +0.06%\*, `open` +0.09%\*. |
| `-O2` on `bus/memory.c` | +178 | Pages −0.58%\* and −0.43%\*, single bytes +1.40%\* and +0.64%\*. |
| `-O2` on `fatfs/ff.c` | +3,524 | Seeks −8% to −16%\*, `open` −1.16%\*, `read128` −1.35%\*, `seqread` −0.62%\* (1.2 ms), but `MD0:` flat and `altcopy` +2.33%\*. `f_write` no longer inlined into `ffw_write_exact`. |
| `-O2` on `avr_spi.c`, `bus/z80.c`, `dma.c`, `cpmfs.c`, `diskimg.c` or `mmc.c` | +4 to +2,248 | Bus benchmarks flat except `SYS_INFO`, −0.52%\* with `dma.c` and +0.40%\* with `diskimg.c`. |

### Lessons

- **Link-time optimization can spread a compile flag.** GCC 7.3.0 applied
  `-mstrict-X` to the whole program even when 13 hot modules were compiled
  without it. `-fno-move-loop-invariants` stayed with its source files. The hot
  modules were `io.c`, `memory.c`, `z80.c`, `avr_uart.c`, `avr_spi.c`,
  `mcp23s17.c`, `dma.c`, `cpmfs.c`, `bdos.c`, `diskimg.c`, `floppy.c`, `mmc.c`
  and `ff.c`.
- **Diagnostic builds can invent a speedup.** The 27–35% selector gains from
  `-O2` on `bus/io.c` and from the cold-only loop flag came from GCC inlining
  `bench_dispatch_start()` into `iorq_dispatch()`. Regular firmware has no such
  call. Read the disassembly before believing a large gain.
- **Savings don't carry over between revisions.** `-fno-partial-inlining` cost
  534 bytes at `7e0fc5d` and saved 260 at `2edb69e`. Screen again after large
  code changes.
- **Short tests miss regressions.** `-mstrict-X` with local `-O2` won the bus
  benchmarks at `7e0fc5d`. Only the longer timed test showed slower watches.
- **More aggressive settings are costly.** Global `-O2` adds 12,742 bytes and
  `-O3` 46,094.

### Limitations

- Many builds were compared by size only: `-O2` on `floppy.c`, `disasm.c`,
  `fat.c` and `bdos.c`, and every `-O3` build in the final screen.
- Only five candidates ran the timed smoke test: `-O2` on `mcp23s17.c` and
  `ff.c`, and the scalar evolution, loop invariant and `1to1` flags. The case
  against `-mstrict-X` rests on its disassembly and the watch results at
  `7e0fc5d`. The case against `-fno-partial-inlining` rests on the short tests.
- Slice 3 syncs took 461,000 cycles in the stock timed runs against about
  55,000 later. The slowdown was attributed to the card's wear leveling.
  Decisions relied mainly on measurements that avoid the card or vary little:
  `MD0:`, the debugger, slice DMA reads, `mreq-pair` and floppy I/O.
- `altcopy` writes to the SD card. Three runs of one regular image ranged from
  1.1667 to 1.2347 s in the [code size tests], wider than the 2.3–2.7%
  slowdowns above. Don't rely on that command alone.
- With `1to1` partitioning, `pip.com` averaged 1.105 s against 0.502 on stock,
  with one run at 2.272. Slower record writes account for about 0.36 s of the
  0.60 s mean increase and closing the file for 0.20. No cause was recorded and
  the decision didn't use it.
- Smaller savings, such as 124 bytes from `-fno-guess-branch-probability`, were
  not run on the board.
- Time from /IORQ to /BUSACK was not measured. No logic analyzer was connected.

To get the faster port I/O without `-O2`, change `iox0_set` and `iox0_clear`
directly in [mcp23s17.c] and keep `iox0_read16` inline. `-O2` helped by
removing their tail jump into `iox0_write`. Revisit the size flags if flash
runs short or the toolchain changes.

## Original plan

Assess compiler and linker settings before and after the code changes. Follow
the shared [priorities] and [test schedule]. Preserve correct behavior, hot
path speed and readability. Prefer the smaller linked image when performance
is equivalent.

| Rank | Experiment | Result |
| ---: | --- | --- |
| 1 | `-O2` or `-O3` on one hot module | Rejected |
| 2 | Recheck shared prologues and relaxation | Kept both |
| 3 | Isolate size flags globally, on cold modules and by LTO partition | Rejected |
| 4 | `-O2` on FatFs `ff.c` only | Rejected |
| 5 | Recheck explicit inlining on a new flag set | Skipped. The flags stayed the same and the stock stack frames and inline helpers were as expected. |

## Measurements

All builds used AVR GCC 7.3.0. Board runs used a 20 MHz AVR, a 10 MHz Z80 and
card `E94E-A264` with version `11f053528bf1`.

### Final screen at `2edb69e`

The 91 extended builds gave 79 distinct images. Twelve settings reproduced
stock: `-Os`, the ten [no-op options](#screen-at-7e0fc5d) found earlier and
`-fno-tree-switch-conversion`, which had nothing left to change once the code
size work removed the switch table from `dma.c`. The disassembler cost 2,066 to
3,486 bytes, 2,088 in stock.

| Shared prologues | Relaxation | Flash at `2edb69e` | Flash at `7e0fc5d` |
| --- | --- | ---: | ---: |
| On | On | 84,030 | 82,314 |
| On | Off | 85,060 (+1,030) | 83,242 (+928) |
| Off | On | 90,700 (+6,670) | 88,282 (+5,968) |
| Off | Off | 91,614 (+7,584) | 89,084 (+6,770) |

Static SRAM was the same in all four builds of each revision.

All three `-flto-partition` settings gave identical images over three relinks,
regular and diagnostic. The diagnostic images for `one` and `none` were
`22abaf5545b1` (97,574 bytes) and `5ff2b2916cb2` (97,660). `1to1` gained short
calls in `debug_loop` (4 → 12), `z80_run` (1 → 3) and `record_io` (1 → 6), yet
still ran slower.
`-fno-tree-scev-cprop` changed only six symbols, led by `next_slot` (−86).

In the stock image `execute` reserves 21 bytes of stack, `bdos_execute` 76,
`record_io` 171, `open_record` 15, `open_record_slow` 58, `diskimg_init` 26 and
`spi_xfer` none. Every `ALWAYS_INLINE` helper in `mcp23s17.c` and `z80.c`
remained inline.

### Screen at `7e0fc5d`

The first screen used the original 82,314-byte image (`cbeb0bb5e55d`). Its 85
builds gave 75 distinct images.

| Change from stock | Flash | Static SRAM |
| --- | ---: | ---: |
| `-mstrict-X` | −338 | +0 |
| `-flto-partition=1to1` | −252 | +0 |
| `-fno-move-loop-invariants` | −706 | +0 |
| All three | −1,174 | +0 |
| All three with `-O2` on `bus/io.c` | −966 | +0 |
| `-O2` on `bus/io.c` | +214 | +0 |
| `-O2` on five hot modules | +1,022 | +0 |
| `-O3` on five hot modules | +6,022 | +0 |
| `-O2` throughout | +11,480 | −4 |
| `-O3` throughout | +44,030 | −23 |
| `-O1` throughout | +11,174 | −24 |
| No LTO | +2,942 | +4 |

These ten options reproduced the stock HEX: `-fipa-cp-clone`, `-fno-ipa-ra`,
`-fno-caller-saves`, `-fno-inline-atomics`, `-fno-inline-functions`,
`-fno-schedule-insns`, `-fno-schedule-insns2`,
`-fno-tree-loop-distribute-patterns`, `-fno-tree-loop-distribution` and
`-fno-tree-loop-if-convert`. The disassembler cost 1,954 to 2,662 bytes, 1,962
in stock.

Relaxation and shared prologues had also paid off earlier. They saved 6,442
bytes on a 101,316-byte build and 5,108 on the 92,472-byte shared BDOS build.

**First finalist: all three size flags with `-O2` on `bus/io.c`.** The smallest
build slowed selector writes from 109.1 to 115.1 cycles. Local `-O2` brought
them to 99.1. `-O2` on all five hot modules made single bytes and records
within a page slower. The regular finalist (`bf7fa9311415`, 81,348 bytes) cut
4,096 selector round trips by 3.12% and `SYS_INFO` calls by 1.11%. Its 20 PIP
copies overlapped stock in both directions on both slices.

Three timed runs ruled it out. The write ranges overlapped.

| Operation (cycles) | Stock | Finalist | Change |
| --- | ---: | ---: | ---: |
| Step | 1,834.0 | 1,817.0 | −0.93%\* |
| Counted hit | 796.6 | 798.5 | +0.24%\* |
| Watch | 9,499.0 | 9,546.7 | +0.50%\* |
| Slice 0 read | 27,749.7 | 27,796.3 | +0.17%\* |
| Slice 3 read | 28,052.5 | 28,108.3 | +0.20%\* |

### Follow-up flag comparison

The finalist used `call` in five places where stock used `rcall`: once from
`debug_loop` to `bus_status` and four times from `bus_status` to
`spi_exchange`. Restoring the default LTO partitioning recovered all five.
Its diagnostic HEX also changed on every link, even with a fixed
`-frandom-seed`. The regular images were repeatable.

Seven builds with default partitioning then ran five short batches each. Times
are in cycles.

| Size flags | `-O2` modules | Flash | Selector write / read | `SYS_INFO` | Step | Counted hit | Watch |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| None | None | +0 | 112.2 / 112.1 | 4,558.3 | 1,835.3 | 796.1 | 9,538.9 |
| None | io | +214 | 101.1 / 106.1 | 4,550.7 | 1,834.0 | 795.9 | 9,532.6 |
| None | io, z80 | +322 | 101.1 / 106.1 | 4,550.7 | 1,823.8 | 774.4 | 9,537.9 |
| `-mstrict-X` | io | −124 | 101.1 / 106.1 | 4,519.2 | 1,835.4 | 796.1 | 9,565.7 |
| `-mstrict-X` | io, z80 | −16 | 101.1 / 106.1 | 4,519.2 | 1,821.3 | 774.6 | 9,557.6 |
| Both | io | −726 | 102.1 / 107.1 | 4,510.0 | 1,828.7 | 795.1 | 9,581.4 |
| Both | io, z80 | −624 | 102.1 / 107.1 | 4,510.2 | 1,816.7 | 772.8 | 9,574.5 |

“Both” adds `-fno-move-loop-invariants`. Those two builds took longer on port
reads, 763.5 and 763.7 cycles against 762.5. Of the rest, `-mstrict-X` with
`-O2` on `io.c` and `z80.c` had the best average gain over 18 operations
(`a70796c9f337`).

The timed test exposed a repeatable watch slowdown on that second finalist,
9,536.7 cycles against 9,499.0 (+0.40%). `-mstrict-X` made `uart_tx_next` save
two more registers. Omitting the flag for the UART source and the link gave the
same HEX, so the flag was dropped.

Two slow events belong in the record:

- Two of the finalist's five copies from K on slice 3 took 6.260 and 6.267 s
  against about 4.62 for the others. A slice 0 copy took 5.131. Stock was
  measured again before any further comparison.
- A stock run failed with an incomplete batch after a 4.427 s write on slice 0.
  A single SD wait over 210 ms could overflow the record timer. The run is
  excluded, and the timer now counts Timer1 wraps during record tests.

### Local optimization of the bus modules

The last candidate at `7e0fc5d` was `-O2` on `io.c` and `z80.c` alone
(`b6c96243db0c`, 82,636 bytes, +322). It made the disassembler 50 bytes larger.

| Regular firmware | Original | Local `-O2` | Change |
| --- | ---: | ---: | ---: |
| 4,096 selector round trips | 112.861 ms | 111.800 ms | −0.94% |
| 4,096 `SYS_INFO` calls | 1,268.918 ms | 1,268.955 ms | <0.01% |
| `step 4096`, opcode fetch | 139.526 ms | 134.823 ms | −3.37% |
| `step 4096`, memory read | 143.392 ms | 138.501 ms | −3.41% |
| `step 4096`, unmatched read watch | 139.602 ms | 134.854 ms | −3.40% |
| Slice 0 K→A / A→K | 3.4622 / 2.7256 s | 3.4640 / 2.7116 s | Ranges overlap |
| Slice 3 K→A / A→K | 4.6131 / 2.1968 s | 4.6025 / 2.1975 s | Ranges overlap |

Diagnostic builds showed 18.0% faster selector writes and 14.1% faster reads,
far more than the regular build delivered. Record reads changed by at most
0.05%. Writes went opposite ways on the two slices, by no more than 37 ms over
130 records. **Uniform `-Os` stayed.** The bytes and per-file build settings
brought no clear gain in whole copies.

The [step samples] are filed with the debugger work, which continues in
[debugger trials].

### Recheck inlining after flag changes

When the flags change, first measure the new build with the existing
directives. Then hold the flags fixed and let GCC decide for one `inline`,
`always_inline` or `noinline` at a time, including macros such as `NOINLINE`.
Keep linkage and attributes such as `noclone`. Skip identical images, inspect
the [function and its callers], and verify the final combination. Inlining
choices interact.

The screen tried 58 directive sites on nine flag sets at `7e0fc5d`. On stock,
27 trials reproduced the HEX and 31 changed it. Static SRAM never changed.

| Let GCC decide for | Stock flash | First finalist flash | Stack on entry to `execute` | Decision |
| --- | ---: | ---: | ---: | --- |
| Baseline | +0 | +0 | 21 bytes | |
| `record_io` | +124 | +156 | | Keep `NOINLINE` |
| `append_operand` | +70 | +46 | | Keep `NOINLINE` |
| `bdos_execute` | −76 | −62 | 188 bytes | Keep `NOINLINE` |
| `diskimg_init` | −16 | −32 | 39 (stock), 37 (finalist) | Keep `NOINLINE` |
| `spi_xfer` | −12 | −10 | 21 bytes | Left alone |

Inlining `bdos_execute` or `diskimg_init` saves a few bytes but reserves the
larger frame on every DMA request, even `SYS_INFO`. The `spi_xfer` saving
applies only with SPI headers disabled. With `IOX_SPI_MASKS=0x10,0,0,0,0,0,0`,
GCC kept it separate either way.

### Recheck the AVR settings on the final code

New code changes how many calls the linker can shorten and how much shared
prologues save. That is why this comparison ran twice. After another large
change, repeat the screen on the final revision, [recheck
inlining](#recheck-inlining-after-flag-changes) if the flags change, and run
the full smoke test on the chosen build. Compare the starting and final code
with the same flags to isolate the effect of the code.

## Verification

- All 57 short batches (three on each of 19 builds) and 18 timed smoke runs
  (three on each of six) passed on Rev 6. Stock diagnostic runs are
  `20261220-095159`, `095203` and `095208` for `--benchmark`, and `095228`,
  `095444` and `095700` for `--timed-smoke`.
- A replay of `-O2` on `bus/io.c` matched `avr_flags.py` byte for byte.
- AVRDUDE verified regular stock on the board afterward.
- Host tests, the Doxygen audit and the directive screen were not rerun because
  no firmware or build file changed.

### Evidence

Each series has its own control. Match hashes or absolute sizes before using a
delta column.

| Data | Contents |
| --- | --- |
| [Final screen] | 91 regular builds at `2edb69e` with the disassembler's cost |
| [Extra modules] | Ten hot module or FatFs builds and six cold-only variants |
| [Final board runs] | Means and ranges for 19 short and six timed builds |
| [First screen] | 85 builds at `7e0fc5d`. `stock` is uniform `-Os`. |
| [Extended recheck] | 91 builds, 80 distinct. `stock` is the two-module `-O2` build and `Os` the original. |
| [Additional builds] | Regular, diagnostic, relinked and no-disassembler series |
| [First board screen] | Ten diagnostic builds, including the first finalist, with three batches each. The regular stock and finalist rows hold three of their five runs. |
| [Timed runs] | First finalist and stock. Divide cycle totals by count. `release` rows are the five regular runs, in seconds. |
| [Follow-up runs] | Five samples for each of the seven builds |
| [Second finalist] | Its individual runs and the stock means |
| [Local optimization runs] | `stock` and `local`, regular and diagnostic |
| [Directive trials] | 58 sites on nine flag sets. Line numbers refer to the tested snapshot. |

## Flag reference

These tables say what each option requests. A change in settings can still
produce an identical HEX. Flash deltas are for a uniform `-Os` build at
`2edb69e`. For full descriptions see the GCC 7.3.0 pages on
[optimization][GCC optimize], [the AVR][GCC AVR] and [other options][GCC
options], and the [GNU ld manual]. For `-finline-atomics` and
`-ftree-scev-cprop`, search GCC's [common.opt].

### Optimization levels and AVR instructions

| Flag | Effect | Flash |
| --- | --- | ---: |
| `-Os` | Most of `-O2`, minus transformations that tend to grow code | +0 |
| `-O1` | Basic speed and size optimizations | +12,502 |
| `-O2` | More analysis for speed, including across functions | +12,742 |
| `-O3` | More inlining and loop transformations, which can duplicate code | +46,094 |
| `-mmcu=atmega1284p` | Selects the chip, instruction set and link settings | |
| `-mcall-prologues` | Shares register save and restore routines between functions | +6,670 without |
| `-mrelax` | Lets the assembler and linker shorten nearby calls and jumps | +1,030 without |
| `-Wl,--relax` | Asks the linker directly. PlatformIO passes `-mrelax` only when compiling. | |
| `-mstrict-X` | Limits the X pointer to its native addressing modes | −236 |
| `-maccumulate-args` | Reserves space for outgoing arguments once per function | +62 |
| `-mbranch-cost=1`, `=2` | Sets the assumed cost of a branch. Higher favors avoiding branches. | +468, +1,748 |

### Link-time optimization and layout

Link-time optimization (LTO) lets GCC optimize across source files.
Partitioning controls how it divides the program for code generation. A new
layout can move a call out of `rcall` range.

| Flag | Effect | Flash |
| --- | --- | ---: |
| `-flto` | Optimizes the objects' intermediate code together at link time | |
| `-fno-lto` | Disables LTO. The script also drops the plugin and LTO object options. | +3,658 |
| `-fuse-linker-plugin` | Tells GCC which symbols the linker needs, including from libraries | |
| `-fno-fat-lto-objects` | Leaves native code out of LTO objects | |
| `-ffat-lto-objects` | Keeps native code too. The [module report] uses it to find symbol owners. | |
| `-flto-partition=1to1` | Follows source file boundaries | −210 |
| `-flto-partition=one` | Uses one partition | −88 |
| `-flto-partition=none` | Skips partitioning | −10 |
| `-ffunction-sections`, `-fdata-sections` | Give each function or object its own section | |
| `-Wl,--gc-sections` | Removes unreachable sections | |
| `-Wl,--sort-section=name` | Sorts sections by name, which changes call distances | −6 |
| `-frandom-seed` | Seeds generated names. It did not stabilize the [diagnostic link](#follow-up-flag-comparison). | |

### Inlining and analysis across functions

GCC uses `-fno-` to disable an optimization. Other passes can still produce
similar code. For source annotations, `inline` suggests expansion,
`always_inline` requires it for eligible direct calls, `noinline` blocks it and
`noclone` blocks specialized copies.

| Flag | Effect | Flash |
| --- | --- | ---: |
| `-finline-limit=20`, `60`, `120` | Adjusts inlining thresholds in GCC's estimated units | −8, +0, +0 |
| `-fno-inline` | Inlines only `always_inline` functions | +4,588 |
| `-fno-early-inlining` | Skips early expansion of small wrappers | +22 |
| `-fno-inline-functions` | Stops the general search for functions worth inlining | +0 |
| `-fno-inline-functions-called-once` | Stops favoring static functions with one call | +26 |
| `-fno-inline-small-functions` | Stops favoring bodies smaller than the call | +688 |
| `-fno-partial-inlining` | Stops copying part of a function into its caller | −260 |
| `-fno-inline-atomics` | Stops inline expansion of `__atomic` operations | +0 |
| `-fipa-cp-clone` | Allows copies specialized for constant arguments | +0 |
| `-fipa-pta` | Analyzes what pointers refer to across calls | −18 |
| `-fno-ipa-cp` | Stops propagating constant arguments | +2,084 |
| `-fno-ipa-icf` | Stops merging identical functions and read-only data | −22 |
| `-fno-ipa-ra` | Stops reusing registers a callee leaves untouched | +0 |
| `-fno-ipa-sra` | Stops dropping unused parameters or splitting aggregates | −68 |

### Branches, registers and instruction ordering

| Flag | Effect | Flash |
| --- | --- | ---: |
| `-fno-guess-branch-probability` | Turns off guesses about likely branches | −124 |
| `-fno-reorder-blocks` | Stops rearranging blocks along likely paths | +392 |
| `-fno-jump-tables` | Avoids jump tables for `switch` | −18 |
| `-fno-tree-switch-conversion` | Stops replacing simple `switch` assignments with tables | +0 |
| `-fno-code-hoisting` | Stops moving shared computations ahead of a branch | +126 |
| `-fno-crossjumping` | Stops sharing identical endings of code paths | +2,022 |
| `-fno-tree-tail-merge` | Stops merging common endings at the expression level | +46 |
| `-fno-caller-saves` | Stops saving call-clobbered registers around calls | +0 |
| `-fno-split-wide-types` | Keeps the registers of a wide value together | +442 |
| `-fno-schedule-insns`, `-fno-schedule-insns2` | Stop reordering before or after register allocation | +0 |

### Loops and expressions

The `tree` passes work on GCC's higher-level representation. Later passes work
closer to the target instructions.

| Flag | Effect | Flash |
| --- | --- | ---: |
| `-fno-move-loop-invariants` | Skips the later pass that moves fixed calculations out of loops | −510 |
| `-fno-tree-loop-im` | Skips the earlier pass that does so | +22 |
| `-fno-tree-loop-optimize` | Disables the main higher-level loop optimizations | +286 |
| `-fno-tree-loop-ivcanon` | Skips creating a standard loop counter | −30 |
| `-fno-tree-loop-if-convert` | Keeps conditional branches in inner loops | +0 |
| `-fno-tree-loop-distribution` | Stops splitting independent work into separate loops | +0 |
| `-fno-tree-loop-distribute-patterns` | Stops replacing patterns such as array clearing with library calls | +0 |
| `-fno-tree-scev-cprop` | Stops propagating values inferred from loop progress | −142 |
| `-fno-gcse` | Disables low-level reuse of expressions between blocks | +592 |
| `-fno-tree-fre` | Keeps expressions already computed on every path | +178 |
| `-fno-tree-pre` | Keeps expressions already computed on some paths | +4 |
| `-fno-tree-bit-ccp` | Stops propagating known bits and pointer alignment | +26 |
| `-fno-tree-copy-prop` | Stops replacing copies with their source | −20 |
| `-fno-tree-dominator-opts` | Stops simplifying from blocks every path visits | +158 |
| `-fno-tree-forwprop` | Stops substituting expressions into later uses | +262 |
| `-fno-tree-sra` | Keeps local aggregates whole | +112 |
| `-fno-tree-ter` | Stops folding a temporary into its single use | +22 |
| `-fno-tree-vrp` | Stops using known value ranges to simplify comparisons | +356 |

### Build controls

The [AVR configuration] and [comparison script] also use these. Keep them fixed
within a comparison unless testing that change.

| Flag | Effect |
| --- | --- |
| `-std=gnu11` | C11 with GNU extensions |
| `-D` | Defines a macro. `-DFEAT_BENCHMARK=1` adds diagnostics and `-DFEAT_DISASM=0` omits the disassembler. |
| `-I`, `-L` | Add a header or library directory |
| `-Wall` | Enables common warnings |
| `-Werror=return-type` | Rejects missing or wrong return values |
| `-Werror=uninitialized`, `-Werror=maybe-uninitialized` | Reject values that are, or on some path may be, uninitialized |
| `-Werror=incompatible-pointer-types` | Rejects incompatible pointer conversions |
| `-Wl,` | Passes the following arguments to GNU ld |
| `-Wl,--start-group`, `-Wl,--end-group` | Search a group of archives repeatedly to resolve circular references |
| `-lm` | Links the math library |

[Compare AVR compiler and linker options]:
  ../../../measuring-performance.md#compare-avr-compiler-and-linker-options
[overview]: firmware-optimization.md#outcome
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/firmware/avr-compiler-flags.md
[code size tests]: code-size-optimization.md#verification
[mcp23s17.c]: ../../../../../firmware/lib/iox/mcp23s17.c
[priorities]: firmware-optimization.md#original-plan
[test schedule]: firmware-optimization.md#schedule-the-comparisons
[step samples]: debugger-optimization/stepping.csv
[debugger trials]: debugger-optimization.md#debugger-trials
[function and its callers]: disassembler-size.md#disassembler-inlining
[Final screen]: avr-compiler-flags/final-extended.csv
[Extra modules]: avr-compiler-flags/final-extra.csv
[Final board runs]: avr-compiler-flags/final-board.csv
[First screen]: avr-compiler-flags/compiler-results.csv
[Extended recheck]: avr-compiler-flags/recheck-extended.csv
[Additional builds]: avr-compiler-flags/builds.csv
[First board screen]: avr-compiler-flags/hardware-results.csv
[Timed runs]: avr-compiler-flags/timed-results.csv
[Follow-up runs]: avr-compiler-flags/follow-up.csv
[Second finalist]: avr-compiler-flags/verification.csv
[Local optimization runs]: avr-compiler-flags/local.csv
[Directive trials]: avr-compiler-flags/inlining.csv
[GCC optimize]:
  https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html
[GCC AVR]: https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/AVR-Options.html
[GCC options]: https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Invoking-GCC.html
[GNU ld manual]: https://sourceware.org/binutils/docs/ld/Options.html
[common.opt]: https://raw.githubusercontent.com/gcc-mirror/gcc/releases/gcc-7.3.0/gcc/common.opt
[module report]: code-size-optimization.md#linked-image
[AVR configuration]: ../../../../../firmware/avr.ini
[comparison script]: ../../../../../firmware/scripts/avr_flags.py
