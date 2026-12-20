# Debugger optimization

**Complete · 2026-12-19.** Trials 1–11 landed at `7da7427` and `ed6ad48`;
Trial 12 (`FEAT_DEBUG_SLOW_CPU=0` CMOS default, `369e4b8`, `4a9d1ec0cd44`,
`84,226 B` flash / `+544 B`, `4,123 B` static SRAM / `+0 B`) passed host,
4-way AVR disassembly, `bench_debug.py`, and live Rev 6 smoke verification
(`20261219-110555-684584199`). Build with `-DFEAT_DEBUG_SLOW_CPU=1` for
slower NMOS Z80 CPUs. Keep the software-clock debugger as the default.
[Memory-wait debugging](../../firmware-features/mwait-debugging.md) remains a
separate feature plan.

## Outcome

Final regular Rev 6 firmware (`369e4b8`, `4a9d1ec0cd44`) adds `+544 B` flash and `0 B` static SRAM over the `9db03ea`
baseline (`e469503` code); diagnostic firmware (`2ab27a276b8f`) adds `+544 B`
flash and `0 B` static SRAM:

| Metric | `9db03ea` baseline | Final (`369e4b8`) | Change |
| --- | ---: | ---: | ---: |
| Regular flash | 83,682 B | 84,226 B | +544 B |
| Static SRAM (excl. stack/heap) | 4,123 B | 4,123 B | +0 B |
| Diagnostic flash | 97,210 B | 97,754 B | +544 B |
| `step 4096`, `opfetch` | 112.073 ms | 82.226 ms | −26.6% |
| `step 4096`, `memrd` | 115.966 ms | 85.233 ms | −26.5% |
| `step 4096`, `miss` | 112.055 ms | 88.319 ms | −21.2% |
| `narrow-opfetch` (4,096 NOPs) | 105.078 ms (166 kHz pure) | 30.680 ms (676 kHz pure) | **−70.8% (3.43×)** |
| `narrow-memwr` (1,024 writes) | 226.192 ms (199 kHz pure) | 54.186 ms (967 kHz pure) | **−76.0% (4.17×)** |
| `full-disasm` (64 B mixed) | 81.873 ms | 81.864 ms | −0.0% |
| `debug-step` (diag) | 879.00 cyc/op | 1,103.96 cyc/op | +25.6% |
| `debug-break` (diag) | 560.07 cyc/op | 461.38 cyc/op | −17.6% |
| `debug-watch` (diag) | 8,504.23 cyc/op | 5,420.10 cyc/op | **−36.3%** |

The `+25.6%` (`+225 cyc` / `+11.2 µs`) `debug-step` entry delta is dwarfed by
serial I/O at any supported AVR baud rate (`~1.3–5.6 ms` per `step` at
115,200 baud, and still far below wire time plus USB latency up to the
2.5 Mbps UART ceiling). Multi-step commands amortize entry once per call, so
it is not worth spending static SRAM or API complexity to optimize further.

Modified source, config, docs, and test files (`7da7427`, `ed6ad48`, `369e4b8`):

- Firmware: [z80.c](../../../../../firmware/lib/bus/z80.c),
  [bus.c](../../../../../firmware/lib/bus/bus.c),
  [disasm.c](../../../../../firmware/lib/util/disasm.c),
  [compiler.h](../../../../../firmware/lib/util/compiler.h),
  [mcp23s17.c](../../../../../firmware/lib/iox/mcp23s17.c),
  [emulation_config.h](../../../../../firmware/lib/emulation/emulation_config.h),
  [avr.ini](../../../../../firmware/avr.ini), and
  [Doxyfile](../../../../../firmware/Doxyfile).
- Documentation:
  [firmware-installation.md](../../../../guides/firmware-installation.md).
- Host mocks and emulation:
  [disasm_mock_test.c](../../../../../firmware/test/disasm_mock_test.c),
  [io_mock_test.c](../../../../../firmware/test/io_mock_test.c), and
  [board.c](../../../../../firmware/test/integration/board.c).
- Rev 6 smoke checks:
  [checks.py](../../../../../firmware/test/rev6/checks.py) and
  [test_board.py](../../../../../firmware/test/test_board.py).

**Limitations and follow-ups.** Neither `doxygen` nor `clang` is installed
on this host, so `docs/audit_doxygen.py` and the Clang AVR device-header
check remain CI-only. Hardware verification of `FEAT_DEBUG_SLOW_CPU=1` on a
physical NMOS Z80 is tracked in
[NMOS Z80 debugger timing](../../loose-ends/nmos-debugger-timing.md).
Cross-plan follow-ups are recorded in
[IORQ optimization](iorq-optimization.md#phase-2-fixed-port-dispatch-survey-autodetection-and-gpior0-flags)
(`GPIOR0` `watch_flag` in `debug_loop()`) and
[Memory-wait debugging](../../firmware-features/mwait-debugging.md#original-plan)
(wide-range `≥256 B` breakpoints beyond the `~195 kHz` SPI-expander ceiling).

## Original plan

Improve stepping, unmatched-cycle execution and breakpoint checks while
preserving watch output, stop locations, hit counts and normal execution.
A debugger speedup can justify more flash than a comparable change
elsewhere. Accept a debugger slowdown for size only if flash is running
short. Apply the [flash budget](../../firmware-optimization/firmware-optimization.md#when-to-spend-flash-for-speed)
to any major increase. Keep these software-clock trials independent of
[memory-wait and external-clock debugging](../../firmware-features/mwait-debugging.md).

## Ranked experiments

Run these on the software clock at uniform `-Os`. Rows appear in execution
order so flash deltas chain directly from the `9db03ea` baseline through
`7da7427` (`1f7dd2a0261c`), `ed6ad48` (`e224fc2e531b`; benchmarked at
`0ee3a1850617`), and `369e4b8` (`4a9d1ec0cd44`). All kept builds used the Rev 6
board and the [same stop and listing checks](#verification).

| Order / Rank | Experiment | Decision | Regular flash (Δ vs prev) | Static SRAM (Δ) | Primary Rev 6 result |
| --- | --- | --- | ---: | ---: | --- |
| 1 | Inline `debug_hit` | **1a skipped, 1b superseded by 2b** | `83,842` (`+160`) | `4,123` (`+0`) | Plain `inline` gave identical HEX (`24547a9e20ba`). `always_inline` cut `step 4096` 21.9–22.7%, `narrow-opfetch` 21.7%, `narrow-memwr` 22.7%, and `debug-break` 20.9%. |
| 2 | Extract cold watch/break reporting | **2a skipped, 2b kept** | `83,768` (`−74` vs 1b; `+86` vs base) | `4,123` (`+0`) | `NOINLINE log_watch` + `report_break` with `always_inline debug_hit(const bus_stat*)` cut `debug_loop` local frame to `5 B` (from `20 B` in 1b) and reached `84.45–88.56 ms` (`−23.6%` to `−24.7%` vs base), `debug-step` `860.00 cyc`, `debug-break` `432.57 cyc` (`−22.8%`). |
| 3 | Format instruction bytes with `append_hex_byte` | **Kept; extended by 8** | `83,826` (`+58`) | `4,123` (`+0`) | Cut `debug-watch` by `595.85 cyc` (`−7.0%`, `8,506.79 → 7,910.94 cyc`) with byte-for-byte identical listings. |
| 4a | Dynamic 8/16-byte refill for `disasm_mem` | **Superseded by 4b** | `83,866` (`+40`) | `4,123` (`+0`) | Set `window_len` to `8` when `start == end`, `16` otherwise; cut `debug-watch` by `45.84 cyc` (`−0.58%`, `7,910.94 → 7,865.10 cyc`) with no `full-disasm` regression. |
| 5 | Tighten the T-state clock edge loop | **Superseded by 5b → 7** | `83,860` (`−6`) | `4,123` (`+0`) | Single `CTRL2_READ` before/after `CLK_HI; CLK_LO;`. 1 `_NOP()` missed `/RD` on Rev 6; 2 `_NOP()`s passed everything, cutting `step 4096` `−1.40` to `−1.42 ms`, `narrow-memwr` `−4.25 ms`, `debug-break` `−6.12 cyc`. |
| 6 | Skip `bus_status()` SPI snapshot on unmatched cycles | **Kept** | `84,428` (`+568`) | `4,123` (`+0`) | `IOXINT` (`halt_mask | IORQ`), `/WAIT`, `lo_filter_t`, and prefix checks cut `narrow-opfetch` **3.41×** (`105.08 → 30.86 ms`, `−70.6%`) and `narrow-memwr` **4.15×** (`226.19 → 54.52 ms`, `−75.9%`). |
| 4b | Fixed 4-byte refill window for `disasm_mem` | **Kept** | `84,398` (`−30`) | `4,123` (`+0`) | Replaced dynamic `window_len` with fixed `window[4]`: `−30 B` flash, `−13 B` `disasm_mem` stack frame (`57 → 44 B`), `−85.58 cyc` `debug-watch` (`7,855.35 → 7,769.77 cyc`), and no regression on `full-disasm` (`81.94 ms`). |
| 5b | Add 3rd `_NOP()` for edge settling margin | **Superseded by 7** | `84,400` (`+2`) | `4,123` (`+0`) | Added 50 ns settling margin past the 2-`_NOP()` edge (`+0.80–0.82 ms` on 4,096 NOPs, `+2.21 ms` on `narrow-memwr`, `+1 cyc` `debug-step`, `+3.6 cyc` `debug-break`). |
| 7 | Overlap `mask_rw` into settling window and clean `debug_loop` entry | **Kept (timing superseded by 10)** | `84,198` (`−202`) | `4,123` (`+0`) | Scheduled `andi` inside the 3-cycle settling window (`13` cyc/T-state), dropped `lo_filter_t` zero-init, merged `range_enabled()` into `lo_filter_add()`, and moved constant `INTCON`/`DEFVAL` writes to `bus_init()`. Cut `debug-step` `−191 cyc` (`1,293 → 1,102`), `debug-break` `−30.87 cyc`, and `narrow-memwr` `−2.65 ms` (`970 kHz` pure). |
| 8a | Remove `printf_P` from `disasm_mem` and reorder `disasm_state_t` | **Superseded by 8b** | `84,398` (`+200`) | `4,123` (`+0`) | Replaced `putchar` × 3 and both `printf_P()` calls with `append_hex_byte` + `fputs`, reordered `disasm_state_t`. Shrank `disasm_next_byte` `200 → 172 B`, slashed `debug-watch` **`−2,426.62 cyc` (`7,761 → 5,334`, `−31.3%`)** with byte-for-byte identical `full-disasm`. |
| 8b | Share `buf[16]` and backward nibble loop in `disasm_mem` | **Kept** | `84,276` (`−122`) | `4,123` (`+0`) | Shrank `disasm_mem` `844 → 722 B` (`−122 B`) and frame `66 → 59 B` (`−7 B`). `debug-watch` stayed `5,404.50 cyc` (`+70 cyc` vs 8a, `−36.4%` vs base) with exact `full-disasm` match. |
| 9 | Promote Rev 6 debugger checks into `checks.py` | **Kept (test only)** | `84,276` (`+0`) | `4,123` (`+0`) | Added `Smoke.debugger_modes()` (prefixed ops, mid-prefix resume, `ldir` × 2, `10f8..1104` wrap, `iord`/`iowr`, `halt` stop) + unit test in `test_board.py`; passed live Rev 6 smoke on Trial 10 / `7da7427` (`20261219-095345-170716513`). |
| 10 | `F_CPU`-scaled `200 ns` `CLK_HI` / `250 ns` settle delays | **Kept** | `84,280` (`+4`; `+598` vs base) | `4,123` (`+0`) | Replaced raw `_NOP()`s with `__builtin_avr_delay_cycles()` scaled from `F_CPU` (`16` cyc/T-state at 20 MHz, covers 2.5 MHz NMOS Z80 and 24 MHz AVR128DB64). Keeps `596 kHz` NOP / `813 kHz` write-loop pure rates (**3.59× / 4.09×** vs base). |
| 11 | Refactor `z80.c` conditionals and share `ALWAYS_INLINE` (`ed6ad48`) | **Kept** | `84,232` (`−48` vs `7da7427`; `+550` vs base) | `4,123` (`+0`) | Moved all `#if`/`#ifdef` to file-scope helpers, shared `ALWAYS_INLINE`, extracted `lo_filter_rejects()`/`handle_opfetch()`, and documented invariants. `24 B` frame, `597 kHz` NOP / `810 kHz` write-loop pure, `debug-step` `1,105.00 cyc`, `debug-break` `475.88 cyc`. |
| 12 | Compile-time `FEAT_DEBUG_SLOW_CPU` CMOS/NMOS split (`369e4b8`) | **Kept (final)** | `84,226` (`−6` vs `ed6ad48`; `+544` vs base) | `4,123` (`+0`) | Default targets 10 MHz CMOS (`60 ns` high / `150 ns` settle, `mask_rw` moved after `CLK_LO`, `13` cyc/T-state at 20 MHz); `-DFEAT_DEBUG_SLOW_CPU=1` restores `200/250 ns` NMOS delays (`17` cyc). Cut `narrow-opfetch` to `30.680 ms` (`676 kHz` pure, **4.07×**) and `narrow-memwr` to `54.186 ms` (`967 kHz` pure, **4.86×**). |

### Trial log and rejected approaches

#### Phase 1: Core loop and watch formatting (Trials 1–6)

1. **Inlining (`debug_hit`).** Plain `static inline` under uniform `-Os`
   (Trial 1a) produced the exact baseline HEX (`24547a9e20ba`). Marking
   `debug_hit` `always_inline` (Trial 1b, `83,842 B`, `f34a48ec62b1`) let
   GCC keep `cycles` in registers (`r4..r7`) and constant-fold
   `&watches[type]` / `&breaks[type]` to direct `lds` references,
   eliminating `mul`. `debug_loop`'s local frame grew from 9 to 20 bytes
   before Trial 2b shrank it.
2. **Watch and break reporting.** Out-of-line `debug_hit(const bus_stat*)`
   with `NOINLINE log_watch` and `report_break` (Trial 2a, `83,750 B`,
   `2d0a49d94598`) still pushed 14 registers on every miss and called
   `mul`, so its board run was skipped. Combining the extracted cold
   helpers with `always_inline debug_hit` (Trial 2b, `83,768 B`,
   `d5424007f28a`) kept `cycles` in `r12..r15`, shrank the local frame
   to 5 bytes, and beat Trial 1b in flash and every stepping metric.
3. **Hex output (`disasm_next_byte`).** Replaced `printf_P(PSTR("%02x "), byte)`
   with `append_hex_byte(hex, byte, HEX_LOWER)` and three `putchar` calls
   (`584029b7c89b`, `+58 B`). Updated
   [disasm_mock_test.c](../../../../../firmware/test/disasm_mock_test.c) to
   intercept `putc`/`putchar` into `listing[]` so the hex column is
   checked byte for byte. Trial 8 later replaced the three `putchar` calls
   with `fputs(hex, stdout)`.
4. **Watch reads (`disasm_mem`, Trials 4a and 4b).** Trial 4a initially
   added `window_len` to `disasm_state_t` (`8` when `start == end`, `16`
   otherwise; `828f15e2b733`, `+40 B`), avoiding 8 unused memory reads
   per single-instruction watch and cutting `debug-watch` by `45.84 cyc`.
   Because multi-instruction `disasm` is UART-bound, Trial 4b (post-Trial
   6, `7eed95e910dc`) replaced the dynamic field with a fixed
   `uint8_t window[4]`: 1–4 byte instructions complete in one read while
   5–7 byte repeated-prefix sequences refill mid-instruction. Compared to
   Trial 6 (`84,428 B`), Trial 4b saved `30 B` flash (`84,398 B` regular,
   `97,914 B` diag), shrank `disasm_mem`'s local frame from `57` to
   `44 B` (`−13 B`), cut `debug-watch` by another `85.58 cyc`
   (`7,855.35 → 7,769.77 cyc`), and kept `full-disasm` unchanged
   (`81.94 ms`, byte-for-byte match). Updated
   [disasm_mock_test.c](../../../../../firmware/test/disasm_mock_test.c)
   for fixed 4-byte refill assertions (`refills == 10` for multi-line
   listings, `refills == 2` for the 7-byte wrap).
5. **T-state edge loop (`debug_loop`, Trials 5 and 5b).** Replaced four
   separate `GET_RD`/`GET_WR` polls with one `CTRL2_READ` before and after
   `CLK_HI; CLK_LO;`, checking `prev & (RD | WR) & ~CTRL2_READ`. A single
   `_NOP()` (`83,858 B`) missed `/RD` falling edges on Rev 6 `step 4096`.
   Two `_NOP()`s (`9610efc15770`, `83,860 B`, `−6 B` vs Trial 4a) passed
   all Rev 6 benchmarks and the correctness suite, including 1,024-byte
   `narrow-memwr` writes. Trial 5b (post-Trial 4b, `62820facc7b6`,
   `84,400 B`, `+2 B`) added a third `_NOP()` for an extra 50 ns of
   settling margin on slower or warmer Z80 chips, costing 1 AVR cycle per
   T-state (`+0.80–0.82 ms` per 4,096 NOPs, `+2.21 ms` on `narrow-memwr`,
   `+1.00 cyc` on `debug-step`, `+3.62 cyc` on `debug-break`).
6. **Unmatched-cycle pre-filter (`debug_loop`).** Under
   `#if (BOARD_REV == 5 || BOARD_REV == 6)`, configured `IOX_INTCON=0xff`,
   `IOX_DEFVAL=0xff`, and `IOX_GPINTEN = halt_mask | IORQ`, tracked
   `iox_synced` (false at entry, after `iorq_dispatch()`, and after
   `bus_release()` on a watched `OPFETCH`), and built compact 4-slot
   low-address filters (`lo_filter_t`) for read and write ranges. When
   `iox_synced && (CTRL1_READ & (WAIT | IOXINT)) == (WAIT | IOXINT)` and
   the low address misses (plus `fetch_state == FETCH_START` and
   `!is_prefix_byte(DATA_READ)` on reads), the loop skips `bus_status()`.
   Updated [board.c](../../../../../firmware/test/integration/board.c) so
   `expander_interrupt()` includes `!cpu.pins.iorq_n` and added
   multi-edge fast-miss, prefix, page-wrap, `IOXINT`, and `/WAIT` tests
   in [io_mock_test.c](../../../../../firmware/test/io_mock_test.c).
   `debug_loop`'s local frame grew to `26 B` (with `status` spilled on
   fallthroughs) and entry setup (`lo_filter_add` × 6 plus `iox0_write`
   × 3) added ~432 cyc per `z80_debug()` call, raising wide-range `miss`
   from `83.01` to `89.34 ms` (still `−20.3%` vs baseline) and
   `debug-step` from `860` to `1,292 cyc` (`64.6 µs`).

#### Phase 2: Overlap, disassembler rewrite, checks, and timing margins (Trials 7–10, `7da7427`)

7. **`debug_loop` overlap and entry cleanup (`z80.c`, `bus.c`).**
   Used inline asm barriers around `mask_rw = prev & (RD | WR)` followed by
   two `_NOP()`s so `avr-objdump` confirmed `andi r24, 0x30` executes inside
   the 3-cycle (150 ns) post-`CLK_LO` settling window (`13` AVR
   cycles/T-state total, `1.54 MHz` peak T-state rate). Carrying `prev`
   across iterations was skipped because `in` and `mov` both take 1 cycle
   on AVR (`com` clobbers `cur` in place). Dropped both 9-byte
   `lo_filter_t` zero-init loops (assigning `.count = 0`), changed
   `lo_filter_add()` to return `bool` (using `|=` and `wr_filter.count != 0`
   to drop the duplicate 6-range `range_enabled()` prologue), and moved
   constant `IOX_INTCON(CTRLX_PORT)=0xff` / `IOX_DEFVAL(CTRLX_PORT)=0xff`
   writes into `bus_init()` (removing them from both `z80_run()` and
   `debug_loop()`). Static cross-call caching of `lo_filter_t` was skipped
   because `breaks[]`/`watches[]` are public `extern` arrays mutated
   directly by `src/z80.c`, `src/benchmark.c`, and `test/io_mock_test.c`
   (caching only in CLI would go stale and add `18 B` static SRAM, and
   the remaining `~11 µs` entry delta is negligible behind serial I/O).
   `debug_loop`'s local frame remained `26 B`. Net vs Trial 5b: `−202 B`
   regular flash (`84,198 B`, `2b8d439393e2`), `−204 B` diag (`97,712 B`,
   `38a59d6d1d0d`), `debug-step` `−191.00 cyc`, `debug-break` `−30.87 cyc`,
   `narrow-opfetch` `30.682 ms` (`676 kHz` pure), and `narrow-memwr`
   `54.039 ms` (`970 kHz` pure).
8. **Disassembler watch path (`disasm.c`, Trials 8a and 8b).** Trial 8a
   reordered `disasm_state_t` so `window_pos`, `instr_len`, and `addr`
   precede `window[4]` and `ascii[8]` (eliminating repeated `adiw/sbiw X,
   14` offset arithmetic), replaced the three `putchar` calls in
   `disasm_next_byte()` with a 4-byte NUL-terminated `fputs(hex, stdout)`
   (shrinking `disasm_next_byte` from `200` to `172 B`), and replaced both
   remaining `printf_P()` calls in `disasm_mem()` (`"%05lx "` and `tail +
   skip`) with `append_hex_byte` and `fputs` (`tail_buf` + `text` +
   `putchar('\n')`), removing `tail[] PROGMEM`. Updated
   [disasm_mock_test.c](../../../../../firmware/test/disasm_mock_test.c) to
   mock `fputs`. `disasm_mem` grew from `588` to `844 B` (local frame
   `44 → 66 B`) because of the 32-bit `addr_buf` fallback loop, giving a
   net `+200 B` regular flash vs Trial 7 (`84,398 B`, `49ee67d8b7df`;
   `97,912 B` diag, `1134015b9d65`), while slashing `debug-watch` by
   `−2,426.62 cyc` (`7,761.06 → 5,334.44 cyc/op`, `−31.3%`) with exact
   byte-for-byte `full-disasm` output (`81.845 ms`). Trial 8b replaced
   the two-branch `addr_buf`/`tail_buf` formatter with a single shared
   `char buf[16]` and one backward nibble loop (`f7c293ba920c`, `84,276 B`
   regular; `564c267c4d16`, `97,790 B` diag), recovering `−122 B` flash
   (`disasm_mem` `844 → 722 B`) and `−7 B` stack frame (`66 → 59 B`).
   `debug-watch` moved only `+70.06 cyc` (`+3.5 µs`) to `5,404.50 cyc/op`
   (still `−36.4%` vs `9db03ea`) with exact byte-for-byte `full-disasm`
   output (`81.888 ms`).
9. **Promoted Rev 6 debugger checks (`checks.py`, `test_board.py`).** Added
   `Smoke.debugger_modes()` (called after the `GREET` check in
   `Smoke.debugger()`, with stock settings restored in `finally`) to verify
   prefixed `opfetch` tracking (`DD 21`, `DD CB`, `FD CB`, `LD BC/DE/HL`,
   `LDIR` × 2, `DD DD 00`, `HALT`), mid-prefix `memrd` → `opfetch` resume,
   page-wrapping range `10f8..1104`, `iowr`/`iord` watch and break at
   `5a00`, and signal-only `halt` stop. Added
   `test_debugger_modes_checks_and_restores_settings()` in
   [test_board.py](../../../../../firmware/test/test_board.py) (71/71 Python
   tests pass).
10. **`F_CPU`-scaled clock-high and settling delays (`z80.c`).** Inspecting
    the pre-Trial-5 disassembly (`trial4-regular`) showed the original
    `(last_rd && !GET_RD) || (last_wr && !GET_WR)` loop had no explicit
    settling delay—it only passed on Rev 6 because GCC emitted a 2-cycle
    `sbrs` (`100 ns` at 20 MHz) before `sbis`. To cover slower NMOS Z80s
    and faster 24 MHz AVR128DB64 parts cleanly, Trial 10 removed raw
    `_NOP()`s and `<avr/cpufunc.h>` in favor of documented
    `DEBUG_CLK_HIGH_NS` (`200 ns`) and `DEBUG_BUS_SETTLE_NS` (`250 ns`)
    macros using `__builtin_avr_delay_cycles()` scaled from `F_CPU`.
    `mask_rw` runs inside the `CLK_HI` pulse. `avr-objdump` confirmed
    exact instruction counts: at 20 MHz, `4` cycles (`200 ns`) high (`andi`
    + `nop` + `cbi`) and `5` cycles (`250 ns`) settle (`rjmp .+0` × 2 +
    `nop`), `16` cycles/T-state (`1.25 MHz` peak); at 24 MHz
    (`z80_24mhz.o`), `5` cycles (`208 ns` for classic `cbi`) high and `6`
    cycles (`250 ns`) settle. Net vs Trial 8b: `+4 B` regular flash
    (`84,280 B`, `1f7dd2a0261c`), `+4 B` diag (`97,794 B`, `79b0a534fd8c`),
    `narrow-opfetch` `33.912 ms` (`596 kHz` pure), and `narrow-memwr`
    `62.620 ms` (`813 kHz` pure).

#### Phase 3: Readability refactor and `ALWAYS_INLINE` (Trial 11, `ed6ad48`)

11. **Conditional-abstraction refactor and `ALWAYS_INLINE` (`ed6ad48`).** Moved
    every `#if`/`#ifdef` out of runtime function bodies into file-scope static
    inline helpers (`reset_tms`, `select_bank_pre_reset`,
    `select_bank_post_reset`, `timer_irq_*`, `close_cpm_files`,
    `print_opfetch`, `watch_opfetch`, `record_break_addr`,
    `debug_console_*`, `debug_filter_*`, `release_after_opfetch_watch`,
    `debug_clock_edge`) and duplicated `z80_debug_from()` whole-function
    under `#ifdef BANK_BASE`. An initial combined struct spilled flags to
    stack (`84,294 B`, `27 B` frame); returning `debug_active_t` by value,
    keeping `iox_synced` scalar, and using early returns in
    `debug_filter_miss()` eliminated the spills and cut flash to
    `84,270 B` (`−10 B` vs `7da7427`, `0ee3a1850617`; `97,792 B` diag,
    `690ca4a9f53b`, `−2 B`), `debug_loop` frame `26 → 24 B`, `step 4096`
    `−0.37` to `−0.46 ms`, and `debug-break` `−1.75 cyc`. Because `rd` and
    `wr` share `debug_filter_t`, GCC indexed `wr` via `ldd Z+9` + `adiw`,
    adding `+0.214 ms` (`+0.34%`) on `narrow-memwr` (`62.834 ms`,
    `810 kHz` pure); `narrow-opfetch` stayed `33.902 ms` (`597 kHz` pure).
    Follow-up cleanup in the same commit (`ed6ad48`) defined `ALWAYS_INLINE`
    in `compiler.h` (replacing `DISASM_INLINE` in `disasm.c` and raw
    `always_inline` in `z80.c`/`mcp23s17.c`, updating `Doxyfile`), grouped
    `BANK_PORT`/`BANK_BASE` and `FEAT_DISASM` helpers, extracted
    `lo_filter_rejects()` (early returns avoided AVR-GCC 7.3's `+20 B`
    boolean materialization) and `handle_opfetch()`, dropped unused `hmask`
    (confirmed identical `lds`/`ori`/`call` codegen), and documented
    optimization invariants. Regular flash dropped another `−38 B` to
    `84,232 B` (`e224fc2e531b`, `debug_loop` `0x41e` / `24 B` frame) from
    LTO `call`/`rcall` relaxation and early returns with unchanged
    `debug_loop` logic.
12. **Compile-time `FEAT_DEBUG_SLOW_CPU` CMOS/NMOS split (`369e4b8`).**
    Added `FEAT_DEBUG_SLOW_CPU` (default `0`) to `emulation_config.h`,
    `avr.ini`, `Doxyfile`, and `firmware-installation.md`. Stock builds
    target a 10 MHz CMOS Z80 (`Z84C0010`: `DEBUG_CLK_HIGH_NS 60UL`,
    `DEBUG_BUS_SETTLE_NS 150UL`) and move `mask_rw = prev & (RD | WR)` right
    after `CLK_LO` so it absorbs 1 cycle of `DEBUG_BUS_SETTLE_NS` instead of
    extending `CLK_HI`. Setting `-DFEAT_DEBUG_SLOW_CPU=1` selects the slower
    NMOS timings (`200/250 ns`). Verified all four `(CPU × F_CPU)`
    disassembly shapes: `cmos-20` `13` cyc/T-state (`0` high pad, `2` settle
    pad), `cmos-24` `14` cyc (`0`, `3`), `nmos-20` `17` cyc (`2`, `4`), and
    `nmos-24` `19` cyc (`3`, `5`). Rev 6 regular flash dropped `−6 B` to
    `84,226 B` (`4a9d1ec0cd44`; `97,754 B` diag, `2ab27a276b8f`), cutting
    `step 4096` `−3.24` to `−3.31 ms`, `narrow-opfetch` `33.902 → 30.680 ms`
    (`676 kHz` pure, **4.07×** vs base), `narrow-memwr` `62.832 → 54.186 ms`
    (`967 kHz` pure, **4.86×** vs base), and `debug-break`
    `475.88 → 461.38 cyc`.

## Debugger trials

At base zero, run `fill 1000 2000 00` and `poke 2001 76` in scratch
RAM. Clear all breakpoints and watches between cases. Use
`break opfetch 1000 2000` and `watch opfetch 2000` for the first
case. Replace `opfetch` with `memrd` for the second. For the third,
use the first case with an additional `watch memrd 3000`.
Run `debug 1000` before timing each `step 4096`. Require exactly
one break at 2000h of the expected type.

For unmatched cycles, `narrow-opfetch` runs `debug 1000` with
`break opfetch 2000` and `watch opfetch 2000` across 4,096 NOPs.
`narrow-memwr` runs a 1,024-iteration Z80 write loop (`3000..33FF`)
with `break memwr 33ff` and `watch memwr 33ff`, checking RAM at
`3000`, `33FF`, and guard `3400`. `full-disasm` times
`disasm 1000 103f` over a 64-byte mixed-opcode pattern and compares
the listing byte for byte against the baseline.

## Measurements

Regular Rev 6 builds were timed with five runs per case via
`scratch/debugger-opt/bench_debug.py`. Diagnostic Rev 6 builds used three
runs per build of `bench debug`. Static SRAM stayed constant across every
build: **`4,123 B`** regular and **`4,402 B`** diagnostic (`+0 B`, excluding
stack and heap). Full samples are appended to
[stepping.csv](debugger-optimization/stepping.csv) and
[diagnostics.csv](debugger-optimization/diagnostics.csv).

### Regular Rev 6 builds and stepping times (ms)

| Build | Flash (B) | SHA-256 | `opfetch` | `memrd` | `miss` | `narrow-opfetch` | `narrow-memwr` | `full-disasm` |
| --- | ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `baseline` (`9db03ea`) | 83,682 | `24547a9e20ba` | 112.073 | 115.966 | 112.055 | 105.078 | 226.192 | 81.873 |
| `trial1b` (`always_inline`) | 83,842 | `f34a48ec62b1` | 86.682 | 90.570 | 86.694 | 82.294 | 174.842 | 81.871 |
| `trial2a` (skipped) | 83,750 | `2d0a49d94598` | — | — | — | — | — | — |
| `trial2b` (inline + cold) | 83,768 | `d5424007f28a` | 84.446 | 88.563 | 84.451 | 80.089 | 169.385 | 81.863 |
| `trial3` (`append_hex_byte`) | 83,826 | `584029b7c89b` | 84.425 | 88.307 | 84.419 | 80.046 | 169.377 | 82.078 |
| `trial4a` (dynamic 8/16 B) | 83,866 | `828f15e2b733` | 84.444 | 88.309 | 84.431 | 80.057 | 169.352 | 81.864 |
| `trial5` (2 `_NOP()` loop) | 83,860 | `9610efc15770` | 83.049 | 86.898 | 83.011 | 78.628 | 165.101 | 81.903 |
| `trial6` (fast-miss filter) | 84,428 | `4a7fe3f6cfa4` | 83.303 | 86.064 | 89.343 | 30.857 | 54.520 | 81.853 |
| `trial4b` (fixed `window[4]`) | 84,398 | `7eed95e910dc` | 83.232 | 86.061 | 89.388 | 30.866 | 54.478 | 81.937 |
| `trial5b` (3 `_NOP()` margin) | 84,400 | `62820facc7b6` | 84.044 | 86.877 | 90.184 | 31.688 | 56.688 | 81.867 |
| `trial7` (overlap + entry cleanup) | 84,198 | `2b8d439393e2` | 82.485 | 85.450 | 88.537 | 30.682 | 54.039 | 81.874 |
| `trial8a` (no `printf_P` disasm) | 84,398 | `49ee67d8b7df` | 82.422 | 85.430 | 88.533 | 30.623 | 53.990 | 81.845 |
| `trial8b` (compact `buf[16]`) | 84,276 | `f7c293ba920c` | 82.381 | 85.483 | 88.558 | 30.619 | 54.014 | 81.888 |
| `trial10` (`7da7427`, `F_CPU` 200/250 ns) | 84,280 | `1f7dd2a0261c` | 85.645 | 88.769 | 91.821 | 33.912 | 62.620 | 81.873 |
| `refactor` (`z80.c` cleanup) | 84,270 | `0ee3a1850617` | 85.276 | 88.312 | 91.379 | 33.902 | 62.834 | 81.864 |
| `ed6ad48` (`ALWAYS_INLINE` + cleanup) | 84,232 | `e224fc2e531b` | 85.469 | 88.545 | 91.604 | 33.902 | 62.832 | 81.893 |
| `369e4b8` (`FEAT_DEBUG_SLOW_CPU=0`) | **84,226** | `4a9d1ec0cd44` | **82.226** | **85.233** | **88.319** | **30.680** | **54.186** | **81.864** |
| **Δ final vs `9db03ea`** | **+544** | — | **−26.6%** | **−26.5%** | **−21.2%** | **−70.8% (3.43×)** | **−76.0% (4.17×)** | **−0.0%** |

### Diagnostic builds and effective Z80 clock

Effective Z80 clock rates measure execution outside active break/watch
windows. `narrow-opfetch` runs `16,394` Z80 T-states (`JP 1000h` + 4,096
NOPs, 4.0 T-states per bus cycle). `narrow-memwr` runs `43,006` T-states
(1,024 iterations of `LD (HL),55h; INC HL; DEC BC; LD A,B; OR C; JR NZ`,
42 T-states / 9 bus cycles per iteration). Pure Z80 estimates subtract the
115,200-baud 8N1 wire time for command echo, final watch/break reply, and
prompt (`6.42 ms` / 74 B for `narrow-opfetch`; `9.72 ms` / 112 B for
`narrow-memwr`).

| Build | Diag flash (B) | Diag SHA-256 | `debug-step` (cyc) | `debug-break` (cyc) | `debug-watch` (cyc) | NOP pure / raw (kHz) | Write loop pure / raw (kHz) |
| --- | ---: | --- | ---: | ---: | ---: | ---: | ---: |
| `baseline` (`9db03ea`) | 97,210 | `f5e01ec6139b` | 879.00 | 560.07 | 8,504.23 | 166 / 156 | 199 / 190 |
| `trial1b` (`always_inline`) | 97,354 | `d42004e14771` | 872.00 | 443.25 | 8,502.42 | 216 / 199 | 260 / 246 |
| `trial2b` (inline + cold) | 97,282 | `be547e855437` | 860.00 | 432.57 | 8,506.79 | 223 / 205 | 269 / 254 |
| `trial3` (`append_hex_byte`) | 97,340 | `f0bf7aef3cd7` | 862.96 | 432.12 | 7,910.94 | 223 / 205 | 269 / 254 |
| `trial4a` (dynamic 8/16 B) | 97,380 | `e65646edb927` | 860.00 | 432.12 | 7,865.10 | 223 / 205 | 269 / 254 |
| `trial5` (2 `_NOP()` loop) | 97,374 | `f8aae1aa705d` | 860.00 | 426.00 | 7,858.88 | 227 / 209 | 277 / 260 |
| `trial6` (fast-miss filter) | 97,944 | `31ed0e1266db` | 1,292.00 | 490.07 | 7,855.35 | 671 / 531 | 960 / 789 |
| `trial4b` (fixed `window[4]`) | 97,914 | `fe4e44cd0c92` | 1,292.00 | 490.07 | 7,769.77 | 671 / 531 | 961 / 789 |
| `trial5b` (3 `_NOP()` margin) | 97,916 | `e924bb35bf20` | 1,293.00 | 493.69 | 7,760.06 | 649 / 517 | 916 / 759 |
| `trial7` (overlap + entry cleanup) | 97,712 | `38a59d6d1d0d` | 1,102.00 | 462.82 | 7,761.06 | 676 / 534 | 970 / 796 |
| `trial8a` (no `printf_P` disasm) | 97,912 | `1134015b9d65` | 1,102.00 | 462.96 | 5,334.44 | 677 / 535 | 971 / 797 |
| `trial8b` (compact `buf[16]`) | 97,790 | `564c267c4d16` | 1,102.00 | 462.38 | 5,404.50 | 677 / 535 | 971 / 796 |
| `trial10` (`7da7427`, `F_CPU` 200/250 ns) | 97,794 | `79b0a534fd8c` | 1,106.00 | 476.88 | 5,400.94 | 596 / 483 | 813 / 687 |
| `refactor` (`z80.c` cleanup) | 97,792 | `690ca4a9f53b` | 1,108.96 | 475.12 | 5,406.38 | 597 / 484 | 810 / 684 |
| `ed6ad48` (`ALWAYS_INLINE` + cleanup) | 97,760 | `dbe08e991a09` | 1,105.00 | 475.88 | 5,425.52 | 597 / 484 | 810 / 684 |
| `369e4b8` (`FEAT_DEBUG_SLOW_CPU=0`) | **97,754** | `2ab27a276b8f` | **1,103.96** | **461.38** | **5,420.10** | **676 / 534** | **967 / 794** |
| **Δ final vs `9db03ea`** | **+544** | — | **+25.6%** | **−17.6%** | **−36.3%** | **4.07× / 3.43×** | **4.86× / 4.18×** |

These ~676–967 kHz rates apply when active break/watch ranges leave most
low address bytes unmatched. If an active range spans ≥256 bytes and
saturates the low-byte filter, every read falls through to `bus_status()`,
dropping effective speed back to ~195–250 kHz pure (~`178 kHz` end-to-end
on the wide-range `miss` NOP case vs `146 kHz` at baseline).

### Historical baseline (pre-Order 1/2)

Three earlier [diagnostic runs](debugger-optimization/diagnostics.csv) on
`f115218` averaged 1,836.0 AVR cycles per single step, 796.1 per counted
hit and 9,504.1 per watched NOP (before `SPI2X=1`).

The original uniform `-Os` build and the same build with only
`debug_hit` marked plain `inline` produced identical HEX files
(`cbeb0bb5e55d`). Compiling `bus/io.c` and `bus/z80.c` at `-O2`
changed that result (`b6c96243db0c` → `46eb91c3e528`). The earlier
[stepping samples](debugger-optimization/stepping.csv) (`test-local` vs
`test-onlyinline`) measured 136.292 → 110.652 ms (`opfetch`),
139.556 → 113.002 ms (`memrd`) and 136.314 → 110.501 ms (`miss`).
This confirmed that plain `inline` was ignored under `-Os`, whereas
`always_inline` achieves the same speedup without local `-O2`.

## Verification

### Host, cross-revision, and correctness checks

- **Host mocks and integration.** All kept trials (including Trials 4b, 5b,
  7, 8a, 8b, 9, 10, and `ed6ad48`) passed `pio run -e host -t check` (C
  mocks including updated `disasm_mock_test.c`, `io_mock_test.c`, and
  `board.c` `IORQ`-on-`IOXINT` emulation, plus 71 Python tests including
  `test_debugger_modes_checks_and_restores_settings`) and
  `pio run -e host -t integration` (including 694-instruction `disasm`).
- **Cross-revision and feature-matrix AVR compiles.** `BOARD_REV=3`,
  `BOARD_REV=4`, and `BOARD_REV=6` with `FEAT_DISASM=0` passed on Trials 6,
  8a, 10, and the `z80.c` refactor. Trial 10 and `ed6ad48` also verified
  `F_CPU=24000000L`, and `ed6ad48` additionally compiled cleanly across
  `FEAT_TIMER_IRQ=1`, `FEAT_CPM_FAT=0`, `BANK_BASE=0x78` + `BENCHMARK=1`,
  and `-UTMS_BASE` (plus a `-O0 -Wall` host compile of `disasm.c`).
- **Rev 6 debugger correctness.** All kept builds, `ed6ad48`, and `369e4b8`
  (`cmos-default-reg.json`, `cmos-default-diag.json`) passed the
  `bench_debug.py` correctness suite: prefixed instructions, mid-prefix
  resume via `memrd`, page-wrapping range `10f8..1104`, I/O read/write
  watch/break, `halt` signal stop, `GREET` stop/step/resume, and
  byte-for-byte `full-disasm`. `369e4b8` also verified all four
  `FEAT_DEBUG_SLOW_CPU × F_CPU` disassembly shapes (`13/14/17/19` cyc).

### Rev 6 smoke and `--timed-smoke` runs

On Trial 6 diagnostic (`31ed0e1266db`), three full `--timed-smoke` runs
(`20261219-080342..080810`) returned identical debugger counts:
`debug-step` `1,292.00 cyc` (`20,672 / 16`), `debug-break` `489.62 cyc`
(`62,672 / 128`), and `debug-watch` `7,829.06 cyc` (`125,265 / 16`,
`−7.9%` vs `8,504.23 cyc` baseline).

Normal-execution smoke timings passed readback, RTC, debugger, guests,
SIMH, RomWBW, standalone, `MD0:`, and cleanup on Trial 6 (`4a7fe3f6cfa4`,
3× mean, `20261219-081104..081518`), Trial 8a (`49ee67d8b7df`, 1×
`20261219-091907-677228735`, `127.673 s`), Trial 10 / `7da7427`
(`1f7dd2a0261c`, 1× `20261219-095345-170716513`, `127.695 s`, including
the promoted `Smoke.debugger_modes()` checks), `ed6ad48` (`e224fc2e531b`,
1× `20261219-103626-943703002`, `127.69 s`), and `369e4b8`
(`4a9d1ec0cd44`, 1× `20261219-110555-684584199`, `127.682 s`):

| Workload | `e469503` base | Trial 6 (`4a7fe3f6cfa4`, 3×) | `ed6ad48` (`e224fc2e531b`, 1×) | `369e4b8` (`4a9d1ec0cd44`, 1×) |
| --- | ---: | ---: | ---: | ---: |
| `MD0:` slice 0 / 3 | 2.858 / 2.185 s | 2.8576 / 2.1845 s | 2.8576 / 2.1845 s | 2.8576 / 2.1846 s |
| Altair `PIP` | 1.802 s | 1.8029 s | 1.8028 s | 1.8032 s |
| RomWBW slice 0 K→A / A→K | 2.917 / 2.290 s | 2.8911 / 2.3106 s | 2.9150 / 2.2988 s | 2.8987 / 2.2933 s |
| RomWBW slice 3 K→A / A→K | 2.107 / 1.185 s | 2.1205 / 1.1924 s | 2.1339 / 1.1667 s | 2.1281 / 1.1933 s |
| `loadbin 2000 DATA.BIN` | 0.076 s | 0.0761 s | 0.0761 s | 0.0761 s |
| `copy DATA.BIN COPY.BIN` | 0.287 s | 0.2736 s | 0.2700 s | 0.2611 s |
| `bdostest` | 0.471 s | 0.4874 s (`0.472–0.507 s`) | 0.4843 s | 0.4720 s |

### Installed board state

The `369e4b8` regular image (`4a9d1ec0cd44`, `84,226 B` flash,
`4,123 B` static SRAM) is installed on `/dev/ttyUSB0`, matches
`firmware/.pio/build/rev6/firmware.hex`, and passed both `bench_debug.py`
(`cmos-default-reg.json`) and the full Rev 6 smoke suite
(`20261219-110555-684584199`, `127.682 s`). The diagnostic `369e4b8` image
(`2ab27a276b8f`, `97,754 B` flash, `4,402 B` static SRAM) is saved in
`scratch/debugger-opt/cmos-default-diag/`.
