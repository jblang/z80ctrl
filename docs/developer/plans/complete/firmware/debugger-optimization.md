# Debugger optimization

**Complete · 2026-12-19.** The software-clock debugger runs unmatched code
about four times faster and cuts the cost of each watched instruction by 36%.
The work landed in `7da7427`, `ed6ad48` and `369e4b8`. It added 544 bytes of
flash and no static SRAM to Rev 6.

These results predate later firmware work. See [Custom firmware] for current
build options and [Measuring size and speed] for benchmark commands. The [full
plan] has the original trial log, linked code details and list of changed
files.

## Outcome

The baseline is `9db03ea`, which has the same firmware as `e469503`. The final
regular image is `369e4b8` (HEX `4a9d1ec0cd44`).

| Metric | Baseline | Final | Change |
| --- | ---: | ---: | ---: |
| Regular flash | 83,682 B | 84,226 B | +544 B |
| Static SRAM, without stack or heap | 4,123 B | 4,123 B | 0 |
| `step 4096`, `opfetch` | 112.073 ms | 82.226 ms | −26.6% |
| `step 4096`, `memrd` | 115.966 ms | 85.233 ms | −26.5% |
| `step 4096`, `miss` | 112.055 ms | 88.319 ms | −21.2% |
| `narrow-opfetch`, 4,096 NOPs | 105.078 ms | 30.680 ms | −70.8% (3.43×) |
| `narrow-memwr`, 1,024 writes | 226.192 ms | 54.186 ms | −76.0% (4.17×) |
| `full-disasm`, 64 bytes | 81.873 ms | 81.864 ms | None |
| `debug-step` | 879.00 cycles | 1,103.96 cycles | +25.6% |
| `debug-break` | 560.07 cycles | 461.38 cycles | −17.6% |
| `debug-watch` | 8,504.23 cycles | 5,420.10 cycles | −36.3% |

Without serial output, the effective Z80 clock rose from 166 to 676 kHz for
NOPs (4.07×) and from 199 to 967 kHz for the write loop (4.86×).

### Decisions

- **Accept a slower start.** Each debugger call spends 225 more cycles (11.2
  µs) setting up filters. One `step` takes about 1.3–5.6 ms of serial output at
  115,200 baud, and `step 4096` pays the cost once. Removing it wasn't worth
  static SRAM or a more complex API.
- **Default to CMOS timing.** Stock builds suit a 10 MHz CMOS Z80, with 60 ns
  clock-high and 150 ns settling delays. `-DFEAT_DEBUG_SLOW_CPU=1` selects 200
  and 250 ns for slower NMOS parts.
- **Keep the software clock.** [Memory-wait debugging] stays a separate plan.

### Lessons

- **Set delays explicitly.** The original loop had no settling delay. It worked
  only because GCC happened to emit a 2-cycle `sbrs` (100 ns) before the test.
  With one `_NOP()`, a tighter loop missed `/RD` on Rev 6.
- **Plain `inline` does nothing at `-Os`.** AVR GCC produced an identical HEX.
  `always_inline` gave the speed without a local `-O2`.
- **Inline the test, not the report.** Inlining the test kept the hit counter
  in registers. Splitting out the rare reports as well made the build smaller
  and faster.
- **Watch for spilled registers.** One combined state struct moved flags to the
  stack. Returning a small struct by value and keeping `iox_synced` separate
  fixed it. Early returns also avoided 20 bytes of code that GCC used to build
  a boolean.

### Limits

- The 200 and 250 ns NMOS delays passed board runs with a CMOS Z80 in `7da7427`
  and `ed6ad48`. The final `FEAT_DEBUG_SLOW_CPU=1` build was checked only by
  disassembly. Neither has been tested with an NMOS Z80. See [NMOS Z80 debugger
  timing].
- A break or watch range of 256 bytes or more fills the low-address filter.
  Every read then takes the slow path, at about 195–250 kHz. Memory-wait
  debugging could remove that limit.
- Doxygen and Clang were missing on the development computer. The documentation
  audit and Clang header check were left to CI.

The later [IORQ work] moved `watch_flag` into `GPIOR0`.

## Original plan

Speed up stepping, unmatched cycles and breakpoint checks without changing
watch output, stop locations, hit counts or normal execution. Keep these
software-clock trials separate from memory-wait and external-clock debugging.

A debugger gain could justify more flash than a similar gain elsewhere, within
the [flash budget]. A debugger slowdown to save space was acceptable only if
flash ran short.

## Trials

All trials used uniform `-Os`. They are in the order they were built, and each
flash change is from the row above unless noted. Static SRAM stayed at 4,123
bytes.

| Trial | Change | Decision | Flash |
| --- | --- | --- | ---: |
| 1a | Plain `inline debug_hit` | Skipped, identical HEX | 83,682 (0) |
| 1b | `always_inline debug_hit` | Replaced by 2b | 83,842 (+160) |
| 2a | Separate watch and break reports, no inlining | Skipped | 83,750 |
| 2b | Separate reports with `always_inline debug_hit` | Kept | 83,768 (−74 from 1b) |
| 3 | `append_hex_byte` for instruction bytes | Kept, extended by 8 | 83,826 (+58) |
| 4a | Read 8 or 16 bytes per disassembly refill | Replaced by 4b | 83,866 (+40) |
| 5 | Read control signals once per clock edge, two `_NOP()`s | Replaced by 5b, 7 and 10 | 83,860 (−6) |
| 6 | Skip the SPI status read on unmatched cycles | Kept | 84,428 (+568) |
| 4b | Fixed 4-byte refill | Kept | 84,398 (−30) |
| 5b | Third `_NOP()` | Replaced by 7 | 84,400 (+2) |
| 7 | Do work during settling; shorten setup | Kept, timing replaced by 10 | 84,198 (−202) |
| 8a | Remove `printf_P` from `disasm_mem` | Replaced by 8b | 84,398 (+200) |
| 8b | One shared line buffer and digit loop | Kept | 84,276 (−122) |
| 9 | Add the debugger checks to the Rev 6 suite | Kept, tests only | 84,276 (0) |
| 10 | Delays in nanoseconds, scaled from `F_CPU` | Kept (`7da7427`) | 84,280 (+4) |
| 11 | Move `#if` out of functions; share `ALWAYS_INLINE` | Kept (`ed6ad48`) | 84,232 (−48) |
| 12 | `FEAT_DEBUG_SLOW_CPU`, CMOS by default | Kept (`369e4b8`) | 84,226 (−6) |

### Hit checks and reports

**Trials 1 and 2.** Inlining `debug_hit` let GCC keep the remaining hit count
in registers and remove a multiply. It cut `step 4096` by about 22%, but the
loop's stack frame grew from 9 to 20 bytes. Trial 2a still pushed 14 registers
and called the multiply on every miss, so it wasn't run on the board. Trial 2b
combined both ideas, cut the frame to 5 bytes and beat 1b in flash and every
stepping test.

### Clock edges

**Trials 5 and 5b.** One read of the control port before and after the clock
pulse replaced four signal polls. One `_NOP()` (83,858 bytes) missed falling
`/RD` edges in `step 4096`. Two passed every test. A third added 50 ns of
margin for slower or warmer chips and cost about 0.8 ms per 4,096 NOPs.

**Trial 7.** The next read/write mask is now computed during the settling time,
giving 13 cycles per T-state. Setup lost duplicate range checks and constant
expander writes, saving 191 cycles per call. Two other ideas were rejected.

- Carrying the previous signal state between passes saves nothing. `in` and
  `mov` both take one cycle.
- Caching the address filters between calls would go stale, because other code
  changes the public `breaks[]` and `watches[]` arrays directly. It would also
  use 18 bytes of static SRAM to save about 11 µs.

**Trial 10.** `__builtin_avr_delay_cycles()` replaced the `_NOP()`s with 200 ns
clock-high and 250 ns settling delays that also hold at 24 MHz. It added 3
cycles per T-state. `narrow-opfetch` slowed to 33.912 ms and `narrow-memwr` to
62.620 ms.

**Trial 12.** The shorter CMOS delays recovered that speed. The mask
calculation moved after the clock pulse, so it counts toward settling.
Disassembly confirmed the total cycles per T-state for each build.

| Timing | 20 MHz AVR | 24 MHz AVR |
| --- | ---: | ---: |
| CMOS, 60 ns high and 150 ns settling | 13 | 14 |
| NMOS, 200 ns high and 250 ns settling | 17 | 19 |

Trial 10 used 16 cycles at 20 MHz for the NMOS delays, before the calculation
moved.

### Unmatched cycles

**Trial 6.** Before this change, every bus cycle read the slow SPI expander.
The loop now skips that read when all of these are true.

- The loop has read the expander since the last I/O dispatch or bus release.
- The expander interrupt shows that `/IORQ` and the halt signals are inactive.
- `/WAIT` is inactive.
- The low address byte is outside every active break and watch range.
- For a read, the byte starts an instruction and isn't a prefix.

This gave most of the gain. `narrow-opfetch` fell from 78.628 to 30.857 ms and
`narrow-memwr` from 165.101 to 54.520 ms. Setup added about 432 cycles to each
call, and the wide-range `miss` test rose from 83.011 to 89.343 ms. It was
still 20.3% faster than the baseline. The optimization applies to Rev 5 and 6
boards.

### Disassembly

**Trial 3.** Writing hex digits directly instead of through `printf_P` cut
`debug-watch` by 595.85 cycles (7.0%).

**Trials 4a and 4b.** Reading 8 bytes instead of 16 for one instruction saved
45.84 cycles. A fixed 4-byte window saved another 85.58 cycles, 30 bytes of
flash and 13 bytes of stack. Longer runs of prefixes refill partway through.
Full listings didn't slow down, because they wait for the UART.

**Trials 8a and 8b.** Removing the remaining `printf_P` calls and moving hot
fields to the start of `disasm_state_t` saved 2,426.62 cycles per watch (31.3%)
for 200 bytes of flash. Sharing one buffer recovered 122 of those bytes and 7
bytes of stack for 70.06 more cycles. Listings stayed identical byte for byte.

### Readability

**Trial 11.** Conditional code moved into small inline helpers. The first
version used one combined struct and grew to 84,294 bytes with a 27-byte stack
frame. The kept version used 84,270 bytes and 24 bytes of stack. Later cleanup
in the same commit saved 38 more bytes.

Read and write filters now share `debug_filter_t`. Indexing the write filter
cost 0.214 ms on `narrow-memwr` (+0.34%). That small loss was accepted. The
original record doesn't say why.

## Debugger trials

At base zero, run `fill 1000 2000 00` and `poke 2001 76` in scratch RAM. Clear
all breakpoints and watches between cases, and run `debug 1000` before timing
each `step 4096`.

| Case | Settings |
| --- | --- |
| `opfetch` | `break opfetch 1000 2000` and `watch opfetch 2000` |
| `memrd` | The same ranges with `memrd` |
| `miss` | The `opfetch` case plus `watch memrd 3000` |

Require exactly one break at 2000h of the expected type.

The other tests cover unmatched cycles and listings.

- `narrow-opfetch` runs `debug 1000` over 4,096 NOPs with `break opfetch 2000`
  and `watch opfetch 2000`.
- `narrow-memwr` runs a 1,024-pass Z80 write loop over `3000..33FF` with
  `break memwr 33ff` and `watch memwr 33ff`. Check RAM at `3000`, `33FF` and
  the guard byte at `3400`.
- `full-disasm` times `disasm 1000 103f` over mixed opcodes. Compare the
  listing byte for byte with the baseline.

## Measurements

Stepping times are means of five runs of the regular build, and `debug-*`
cycles are means of three runs of the diagnostic build. [Stepping samples] and
[diagnostic samples] have every run, including `memrd`, `miss` and
`full-disasm`. [Build sizes] has both images, their HEX prefixes and the
effective clock rates.

| Build | `opfetch` (ms) | `narrow-opfetch` (ms) | `narrow-memwr` (ms) | `debug-step` | `debug-break` | `debug-watch` |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `9db03ea` | 112.073 | 105.078 | 226.192 | 879.00 | 560.07 | 8,504.23 |
| 1b | 86.682 | 82.294 | 174.842 | 872.00 | 443.25 | 8,502.42 |
| 2b | 84.446 | 80.089 | 169.385 | 860.00 | 432.57 | 8,506.79 |
| 3 | 84.425 | 80.046 | 169.377 | 862.96 | 432.12 | 7,910.94 |
| 4a | 84.444 | 80.057 | 169.352 | 860.00 | 432.12 | 7,865.10 |
| 5 | 83.049 | 78.628 | 165.101 | 860.00 | 426.00 | 7,858.88 |
| 6 | 83.303 | 30.857 | 54.520 | 1,292.00 | 490.07 | 7,855.35 |
| 4b | 83.232 | 30.866 | 54.478 | 1,292.00 | 490.07 | 7,769.77 |
| 5b | 84.044 | 31.688 | 56.688 | 1,293.00 | 493.69 | 7,760.06 |
| 7 | 82.485 | 30.682 | 54.039 | 1,102.00 | 462.82 | 7,761.06 |
| 8a | 82.422 | 30.623 | 53.990 | 1,102.00 | 462.96 | 5,334.44 |
| 8b | 82.381 | 30.619 | 54.014 | 1,102.00 | 462.38 | 5,404.50 |
| 10 (`7da7427`) | 85.645 | 33.912 | 62.620 | 1,106.00 | 476.88 | 5,400.94 |
| 11, before cleanup | 85.276 | 33.902 | 62.834 | 1,108.96 | 475.12 | 5,406.38 |
| 11 (`ed6ad48`) | 85.469 | 33.902 | 62.832 | 1,105.00 | 475.88 | 5,425.52 |
| 12 (`369e4b8`) | 82.226 | 30.680 | 54.186 | 1,103.96 | 461.38 | 5,420.10 |

Clock rates come from 16,394 T-states for `narrow-opfetch` and 43,006 for
`narrow-memwr`. The pure rates subtract the serial time at 115,200 baud, which
is 6.42 ms for 74 bytes and 9.72 ms for 112 bytes. Including serial time, the
final rates are 534 and 794 kHz. The wide-range `miss` test runs at about 178
kHz, up from 146.

### Earlier measurements

Three diagnostic runs at `f115218`, before `SPI2X=1`, averaged 1,836.0 cycles
per step, 796.1 per counted hit and 9,504.1 per watched NOP.

An early test compiled `bus/io.c` and `bus/z80.c` at `-O2`. There, marking
`debug_hit` plain `inline` cut `opfetch` from 136.292 to 110.652 ms, `memrd`
from 139.556 to 113.002 ms and `miss` from 136.314 to 110.501 ms. At uniform
`-Os` the same change left the HEX identical (`cbeb0bb5e55d`). This is why
Trial 1 used `always_inline`. In the [stepping samples], `test-local` is the
`-O2` build and `test-onlyinline` adds plain `inline`. `test-enabled` also
checks for enabled read ranges. The meaning of `test-reference` wasn't
recorded.

## Verification

- **Host.** Every kept trial passed the host checks and integration suites,
  with 71 Python tests and byte checks of the disassembly listings. New mocks
  cover unmatched cycles, prefixes, page wrap, the expander interrupt and
  `/WAIT`.
- **Builds.** Rev 3, Rev 4 and Rev 6 without the disassembler compiled for
  Trials 6, 8a, 10 and 11. `7da7427` and `ed6ad48` also compiled for 24 MHz.
  `ed6ad48` compiled with timer interrupts, without native FAT for CP/M, with
  banking and without the TMS9918A.
- **Debugger behavior.** Kept builds passed on Rev 6 with prefixed
  instructions, resuming partway through a prefix, the wrapped range
  `10f8..1104`, I/O watches and breaks, a halt stop, and the `GREET` example.
  `Smoke.debugger_modes()` now runs these checks in the Rev 6 suite.
- **Normal execution.** The full Rev 6 suite passed on Trials 6 and 8a,
  `7da7427`, `ed6ad48` and `369e4b8`. The runs after Trial 6 took about 127.7 s
  each. `MD0:` and Altair `PIP` times stayed within 2 ms of the baseline.
  RomWBW copies and `bdostest` varied more, with no consistent change.
  `bdostest` ranged from 0.472 to 0.507 s over three runs of one image. [Smoke
  timings] has the means.
- **Repeat diagnostics.** Three `--timed-smoke` runs of Trial 6 gave the same
  counts each time, with 1,292.00 cycles for `debug-step`, 489.62 for
  `debug-break` and 7,829.06 for `debug-watch`.

[Build sizes]: debugger-optimization/builds.csv
[Custom firmware]: ../../../../guides/custom-firmware.md
[diagnostic samples]: debugger-optimization/diagnostics.csv
[flash budget]: firmware-optimization.md#when-to-spend-flash-for-speed
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/firmware/debugger-optimization.md
[IORQ work]: iorq-optimization.md#phase-2-fixed-port-dispatch-survey-autodetection-and-gpior0-flags
[Measuring size and speed]: ../../../measuring-performance.md#time-debugger-operations-and-sequential-records
[Memory-wait debugging]: ../../firmware-features/mwait-debugging.md
[NMOS Z80 debugger timing]: ../../builds-tests-and-documentation/alternate-hardware-checks.md#nmos-z80-debugger-timing
[Smoke timings]: debugger-optimization/smoke-timings.csv
[Stepping samples]: debugger-optimization/stepping.csv
