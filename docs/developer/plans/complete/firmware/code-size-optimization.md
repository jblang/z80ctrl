# Code size optimization

**Complete · 2026-12-20.** Three passes reduced the stock Rev 6 image at
`2cb86d8` from **85,886 B to 84,030 B flash (−1,856 B)** and **3,873 B to
3,835 B static SRAM (−38 B)**, and cut the `bdos_execute` entry frame from
**188 B to 76 B (−112 B)**. The diagnostic image (`-DFEAT_BENCHMARK=1`)
shrank from **99,530 B to 97,610 B (−1,920 B)** and **4,154 B to 4,114 B
static SRAM (−40 B)**. Host unit tests, host integration tests, Doxygen
audits (all 7 profiles, 0 warnings), 3× regular Rev 6 smoke tests, and
3× `--apps` runs all passed on `b8e808f05828` with no repeatable slowdowns
vs `83f411bbf2ad`.

## Outcome

### Accepted changes — Pass 1 (`2cb86d8` → `2af34f4c70a9`, −700 B)

| Change | File(s) | Flash (Δ vs prev) | Cumulative Δ | Static SRAM (Δ) | Notes |
| --- | --- | ---: | ---: | ---: | --- |
| Baseline (`2cb86d8`, `83f411bbf2ad`) | — | 85,886 (+0) | +0 | 3,873 (+0) | `bdos_execute` entry frame 188 B (174 local + 14 saved) |
| `NOINLINE` on `submit_present` + `cpmfs_set_mtime` | `bdos.c`, `cpmfs.c` | 85,506 (−380) | −380 | 3,873 (+0) | `bdos_execute` frame **188 → 76 B** (62 local + 14 saved); `record_io` (1,118 B, 171 B) and `open_record` (246 B, 15 B) unchanged |
| `NOINLINE` on `next_search_match` | `cpmfs.c` | 85,440 (−66) | −446 | 3,873 (+0) | `next_slot` 1,208 → 912 B (48 → 24 B entry); `next_search_match` 230 B (34 B entry); `search_step` kept inlined |
| Share `regular_file()` in `cli_runcom` | `src/cpm.c` | 85,414 (−26) | −472 | 3,873 (+0) | GCC keeps `regular_file` out of line (34 B, 2 B frame) without `NOINLINE`; `cli_runcom` 922 → 862 B; probe order and counts unchanged |
| Shared `cli_shared_usages[]` + 12 `CLI_U_*` macros | `src/cli.c`, `src/cli_commands.h` | 85,250 (−164) | −636 | 3,873 (+0) | 12 repeated non-empty usages deduplicated; `cli_parse_command` 132 → 166 B (+34 B); exact alias/usage output verified in `cli_mock_test.c` |
| Deduplicate `open_cached` hit returns (`goto done;`) | `cpmfs.c` | 85,186 (−64) | −700 | 3,873 (+0) | Merged three identical `last_file`/`*out`/`return FR_OK` exits; `open_cached` 796 → 732 B |

### Accepted changes — Pass 2 cold-path sweep (`2af34f4c70a9` → `a9aff7a5c4c0`, −990 B)

| Change | File(s) | Flash (Δ vs prev) | Cumulative Δ vs `2cb86d8` | Notes |
| --- | --- | ---: | ---: | --- |
| Mergeable `.progmem.str1.1` `PSTR()` + 4 embedded-`\0` `PROGMEM` tables | `harvard.h`, `cpm.c`, `z80.c`, `module_sizes.py` | 84,768 (−418) | −1,118 | Deduplicated repeated flash strings across TUs (`bus request timed out`, `invalid argument\n`, ` (disabled)`, `command line is too long\n`, etc.); `module_sizes.py` updated to skip suffix-folded literals contained inside an already-accounted string |
| `puts_P` / `fputs_P` / `putchar` for format-free `printf_P(PSTR(...))` | 16 cold files, `stdio_compat.h`, `cli_mock_test.c`, `cpnet_mock_test.c` | 84,494 (−274) | −1,392 | 77 calls converted (`file.c:194` kept for `memory_transfer_mock_test.c`; `bus request timed out` kept for `bus_reset_mock_test.c`); drops variadic stack push + cleanup |
| Simplify `iorq_survey` and `breakwatch` | `lib/bus/io.c`, `src/z80.c` | 84,430 (−64) | −1,456 | Combined 4 `Board:` calls into 1, added `print_sw_entry()`/NULL suffix (`cli_survey` 916 → 824 B); merged 3 `breakwatch` usage calls (1,156 → 1,094 B) |
| `NOINLINE poke_batch` | `src/memory.c` | 84,362 (−68) | −1,524 | Keeps `bytes[126]` off interactive `cli_poke` frame (149 → 37 B) |
| `NOINLINE fill_mem_buf` | `src/memory.c` | 84,292 (−70) | −1,594 | `fill_mem` 418 → `fill_mem_buf` 296 B (12 B local) |
| `NOINLINE load_cpm_image_buf` + `NOINLINE load_cpm_image` | `src/cpm.c` | 84,236 (−56) | −1,650 | `load_cpm_image` 518 → 70 + 392 B (46 B local); `cli_runcom` stack restored to 460 B |
| `NOINLINE ffw_iterate` + `NOINLINE iterate_paths` | `lib/util/ffwrap.c` | 84,202 (−34) | −1,684 | Prevents 3× 256 B frame duplication in `cli_del`/`cli_copy`/`cli_ren` |
| `NOINLINE set_mtime_buf` | `lib/emulation/cpmfs.c` | **84,196 (−6)** | **−1,690** | `cpmfs_set_mtime` 28 + `set_mtime_buf` 256 B; `bdos_execute` stayed at 76 B |

### Accepted changes — Pass 3 cold-path & `.data` polish (`a9aff7a5c4c0` → `b8e808f05828`, −166 B flash, −38 B SRAM)

| Change | File(s) | Flash (Δ vs prev) | Static SRAM (Δ) | Cumulative Δ vs `2cb86d8` | Notes |
| --- | --- | ---: | ---: | ---: | --- |
| `NOINLINE mem_loadbin_buf` | `lib/bus/memory.c` | 84,072 (−124) | 3,873 (+0) | −1,814 B / +0 B | Moves `buf[512]` out of `mem_loadbin` (408 → 28 + 248 B, 48 B local frame, `__prologue_saves__`) |
| `path_work_t` + `NOINLINE path_op_work` | `lib/emulation/fat.c` | 84,032 (−40) | 3,873 (+0) | −1,854 B / +0 B | Bundles `path` + union(`fno`, `new_path`) in caller `path_op`; `path_op_work` uses 12 B local frame |
| Replace `mute_cmds` table with `cmd += 0x20` loop | `lib/peripherals/sn76489.c` | 84,022 (−10) | 3,869 (−4) | −1,864 B / −4 B | Drops 4 B `.data` table (`9Fh, BFh, DFh, FFh`) |
| Move `prescalers` & `selects` to `TIMER_PROGMEM` | `lib/avr/avr_timer.c` | 84,024 (+2) | 3,855 (−14) | −1,862 B / −18 B | Drops 15 B `.data` tables (−14 B after 1 B `.data` alignment pad); guarded for host mock builds |
| Replace `mailbox_size()` switch with `PROGMEM` table | `lib/emulation/dma.c` | **84,030 (+6)** | **3,835 (−20)** | **−1,856 B / −38 B** | Drops GCC's 20 B `CSWTCH.49` `.data` table; `_Static_assert` checks command ID alignment |

*(Exact `avr-size` breakdown for `b8e808f05828`: `text` 83,682 + `data` 348 + `bss` 3,487 = 84,030 B flash, 3,835 B static SRAM.)*

### Rejected / reverted trials

| Pass | Candidate | File(s) | Flash Δ | Reason dropped |
| --- | --- | --- | ---: | --- |
| 1 | `NOINLINE submit_present` alone | `bdos.c` | +50 vs `2cb86d8` | Non-additive without `cpmfs_set_mtime`; `bdos_execute` stayed at 188 B |
| 1 | `NOINLINE search_step` alone | `cpmfs.c` | +2 vs 85,506 | Combined stack rose 48 → 59 B (+11 B) with no flash gain |
| 1 | `NOINLINE search_step` + `next_search_match` | `cpmfs.c` | −48 vs 85,506 | 18 B worse than `NOINLINE next_search_match` alone (−66 B) |
| 1 | `file_metadata` `goto write_rand` | `bdos.c` | +2 vs 85,414 | GCC already cross-jumps `F_SIZE` (`0x23`) to `F_RANDREC`'s `mem_write16` |
| 1 | `fat.c` `NOINLINE rename_op` | `fat.c` | +4 vs 85,250 | `path_op` retained a 96 B local frame (`path[64]` + `FILINFO`) |
| 1 | `cpmfs.c` `NOINLINE op_mutate` | `cpmfs.c` | +12 vs 85,250 | Cold-path extraction slightly grew total image |
| 2 | `zmodem.c` `batch_t*` out of `receive_batch` | `lib/util/zmodem.c` | +108 vs 84,202 | Pointer indirection (`batch->...`) cost more than `Y`-relative access |
| 2 | `zmodem.c` `FIL*` out of `send_batch` | `lib/util/zmodem.c` | +16 vs 84,202 | Pointer indirection outweighed frame reduction |
| 3 | `NOINLINE mem_savebin_buf` | `lib/bus/memory.c` | +8 vs 84,072 | `mem_savebin` wrapper overhead slightly exceeded frame gain (kept `mem_loadbin_buf` alone) |
| 3 | `ffwrap.c` `iterate_work_t` | `lib/util/ffwrap.c` | +14 vs 84,080 | Single-struct offset math outweighed `iterate_paths` shrink (456 → 444 B) |
| 3 | `dma.c` `if`/`else if` chain in `mailbox_size()` | `lib/emulation/dma.c` | +38 vs 84,024 | Eliminated `CSWTCH.49` (−20 B SRAM) but grew flash more than the `PROGMEM` table (+6 B) |

### Audits on `2cb86d8`

- **Order 2 `+588 B` re-audit.** `mcp23s17.c` (`272 B` vs `176 B` at `f115218`) and `diskimg.c` (`2,174 B` vs `2,075 B`) reflect accepted hot-path speed wins (SPI/CS inlining, shadow coalescing, floppy fast-seek). `cpmfs.c` warm-hit `slot_matches`/`open_record_slow` stayed intact. No hot-path code was reverted.
- **`ffw_write_exact` (866 B).** Disassembly confirmed LTO inlined FatFs's `f_write` into its sole caller `ffw_write_exact`; there is no duplicated wrapper error-handling code to remove.
- **Static SRAM headroom.** Regular stock uses **3,835 B / 16,384 B** (**23.4%**, **12,549 B free**), down 38 B from Pass 2 (`3,873 B`) and 268 B from `4,103 B` at `f115218` (primarily from removing soft-port tables in Order 1 Phase 2 plus cold `.data` tables in Pass 3). No risky `FIL`/CLMT SRAM compaction is warranted.
- **Alternate Rev 6 builds (Pass 3).** `-DFEAT_HELP_DESCRIPTIONS=0` builds at **82,498 B flash / 3,835 B SRAM** (`b006ee7bc327`). `-DFEAT_BENCHMARK=1` builds at **97,610 B flash / 4,114 B SRAM** (`593e393df2ba`, **−1,920 B / −40 B** vs `edaee35a9c97`).

### Verification summary (Pass 3 `b8e808f05828`)

- **Host unit tests:** `pio run -e host -t check` passed (all C mock suites including `ATmega1284P-timer`, `AVR128DB64-timer`, `fat`, `memory-transfer`, `dma`, `cli` + 71 Python tests). Clang AVR device-header check skipped (unavailable on host).
- **Host integration:** `pio run -e host -t integration` passed (all scenarios in 10.08 s).
- **Doxygen audit:** `docs/audit_doxygen.py` (Doxygen 1.18.0) passed all 7 conditional profiles (`rev6`, `rev4`, `ds1306`, `optional`, `minimal`, `avr128db64`, `host`) with **0 warnings**. (Pass 1 dropped `@ref` on `cli_commands` in `cli_shared_usages`'s docstring; Pass 2 dropped `@ref` on `breakwatch` in `switch_modes`'s docstring and placed `load_cpm_image`'s docstring directly above it.)
- **Pass 1 Rev 6 hardware (`2af34f4c70a9`):** 3× regular smoke (`20261220-024404`, `024634`, `024842`) and 3× `--apps` (`20261220-025106`, `025318`, `025452`) all passed.
- **Pass 2 Rev 6 hardware (`a9aff7a5c4c0`):** 3× regular smoke (`20261220-033501`, `033731`, `033941`) and 3× `--apps` (`20261220-034210`, `034422`, `034554`) all passed.
- **Pass 3 Rev 6 regular smoke (`n=3` on `b8e808f05828` vs `83f411bbf2ad`, runs `20261220-040545`, `040753`, `041001`):** all 3 runs passed clock, monitor, files, memory, debugger, guests, `simh`, `romwbw`, `standalone`, `md0`, `transfer` (SHA-256 readback), and cleanup.

| Workload | `83f411bbf2ad` mean [range] | `b8e808f05828` mean [range] | Δ |
| --- | ---: | ---: | ---: |
| `MD0:` slice 0 / slice 3 | 2.8542 / 2.1820 s | 2.8539 / 2.1819 s | −0.0003 / −0.0001 s |
| `boot CPMTEST.DSK` | 0.6338 s | 0.6342 s | +0.0004 s |
| Altair `PIP B:CHECK.TXT=A:EX.SUB` | 1.7722 s | 1.7731 s | +0.0009 s |
| `bdostest` | 0.4617 [0.4575–0.4695] s | 0.4535 [0.4520–0.4565] s | −0.0082 s |
| `seqread.com DATA.BIN` | 0.1852 [0.1851–0.1854] s | 0.1856 [0.1856–0.1857] s | +0.0004 s |
| `pip.com PIPCOPY.BIN=DATA.BIN[O]` | 0.5108 [0.4853–0.5249] s | 0.4997 [0.4977–0.5020] s | −0.0111 s |
| `altcopy.com DATA.BIN ALTCOPY.BIN` | 1.1979 [1.1667–1.2347] s | 1.2023 [1.1859–1.2198] s | +0.0044 s |
| `loadbin 2000 DATA.BIN` | — | 0.0767 [0.0766–0.0768] s | — |
| Slice 0 K→A / repeat K→A | 2.7414 / 2.7441 s | 2.7539 / 2.7409 s | +0.0125 / −0.0032 s |
| Slice 0 A→K / repeat A→K | 2.2992 / 2.3176 s | 2.3133 / 2.2921 s | +0.0141 / −0.0255 s |
| Slice 3 K→A / repeat K→A | 1.9464 / 1.9656 s | 1.9666 / 1.9662 s | +0.0202 / +0.0006 s |
| Slice 3 A→K / repeat A→K | 1.4847\* / 1.1943 s | 1.4764\* / 1.1830 s | −0.0083\* / −0.0113 s |

\*Retained SD card write stalls (`slice-3 A→K` `2.0417 s` in baseline run 3; `2.0477 s` in Pass 3 run 2, clean runs `1.1999, 1.1818 s`).

- **Pass 3 Rev 6 `--apps` (`n=3` on `b8e808f05828` vs `83f411bbf2ad`, runs `20261220-041224`, `041436`, `041610`):** all 3 runs passed `m80`, `z80asm`, `hitechc`, and cleanup.

| Suite | `83f411bbf2ad` mean [range] | `b8e808f05828` mean [range] | Δ |
| --- | ---: | ---: | ---: |
| `m80_l80` | 16.449 [16.363–16.522] s | 17.156\* [16.444–18.578] s | +0.707\* s |
| `z80asm_slrnk` | 4.375 [4.329–4.408] s | 4.383 [4.340–4.435] s | +0.008 s |
| `hitechc_build` | 67.172 [67.122–67.248] s | 67.224 [67.178–67.256] s | +0.052 s |
| `hitechc_run` | 1.440 [1.436–1.448] s | 1.441 [1.439–1.444] s | +0.001 s |
| `all_builds` | 87.996 [87.813–88.157] s | 88.762\* [88.057–90.156] s | +0.766\* s |

\*Single ~2.1 s SD card write stall in Pass 3 run 2 (`18.578 s` `m80_l80`); runs 1 and 3 were `16.444 s` and `16.444 s` (`all_builds` `88.057, 88.073 s`).

### Refreshed library ranking (`2cb86d8` baseline → final Pass 3 `b8e808f05828`)

| Rank | Directory under `firmware/` | Modules | Baseline flash | Final flash | Δ | Share | Static SRAM |
| ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | `lib/emulation/` | 12 | 22,967 | 22,203 | −764 | 33.9% | 2,226 |
| 2 | `src/` and `include/` | 10 | 21,326 | 20,264 | −1,062 | 31.0% | 167 |
| 3 | `lib/util/` | 7 | 11,268 | 11,151 | −117 | 17.0% | 664 |
| 4 | `lib/bus/` | 5 | 7,333 | 7,147 | −186 | 10.9% | 63 |
| 5 | `lib/peripherals/` | 6 | 2,641 | 2,647 | +6 | 4.0% | 24 |
| 6 | `lib/avr/` | 3 | 1,740 | 1,740 | +0 | 2.7% | 433 |
| 7 | `lib/iox/` | 1 | 272 | 272 | +0 | 0.4% | 22 |
| | **Ranked total** | **44** | **67,547** | **65,424** | **−2,123** | **100%** | **3,599** |
| | `lib/fatfs/` (fixed) | 2 | 13,778 | 13,778 | +0 | — | 132 |
| | `[shared or ambiguous]` | — | 803 | 902 | +99 | — | 0 |
| | `[unattributed]` | — | 3,758 | 3,926 | +168 | — | 104 |
| | **Whole image** | — | **85,886** | **84,030** | **−1,856** | — | **3,835** |

*(Note: `sn76489.c` dropped −10 B flash / −4 B SRAM; LTO attributed a 16 B shared symbol to `lib/peripherals/`. Unattributed grew +168 B from `puts_P` / `fputs_P` libc routines and merged string-section gaps, plus +1 B `.data` alignment pad.)*

The verified regular image `b8e808f05828` remains installed on `/dev/ttyUSB0`.
Proceed to Order 5 ([AVR compiler and linker flags](../../firmware-optimization/avr-compiler-flags.md)), including testing size flags (`-mstrict-X`, `-fno-move-loop-invariants`) on cold modules only.

---

*Historical planning data and earlier `f115218` baselines appear below for reference.*

## Original plan

Reduce linked flash while preserving correctness, file throughput,
bus behavior and code clarity. Remove redundant logic, data and buffers
first. Keep the current features and guest interfaces. Apply the
[shared priorities](../../firmware-optimization/firmware-optimization.md#original-plan) and
[flash budget](../../firmware-optimization/firmware-optimization.md#when-to-spend-flash-for-speed).
Leave FatFs implementation and disk adapter changes out of this work.

## Linked image

Treat FatFs and its disk adapter as a **fixed cost of 13,776 flash bytes
and 132 static SRAM bytes** for this build. Exclude them from both
rankings. The project wrappers in `lib/util/ffwrap.c` and file service
in `lib/emulation/fat.c` remain in scope.

| Component | Flash bytes | Static SRAM bytes |
| --- | ---: | ---: |
| Ranked project modules | 64,388 | 3,867 |
| Fixed cost of `lib/fatfs/` | 13,776 | 132 |
| Shared or ambiguous | 931 | 0 |
| Unattributed | 4,165 | 104 |
| **Whole image** | **83,260** | **4,103** |

Run the [module report](../../../firmware-build.md#measure-flash-and-static-sram-by-module)
from the repository root after each accepted change.

```sh
python3 -B firmware/scripts/module_sizes.py rev6 --symbols
```

The attribution build with `-ffat-lto-objects` matched the regular
HEX (`4ce8bc49d0f2`). The regular ELF totals matched `avr-size`.
Both rankings use descending order of linked flash bytes. Initialized data
counts in both columns. Static SRAM excludes stack and heap. LTO can
charge inlined code to its caller and move bytes between rows.

### Supporting evidence

The [module totals](code-size-optimization/modules.csv) cover the
original and current regular builds. Filter by revision before adding
rows. The [symbol report](code-size-optimization/symbols.csv) covers
`f115218`. Symbols sharing an address range occupy one row. Blank
names mark gaps in the linked sections. Add `.text` and `.data` for
flash, and `.data` and `.bss` for static SRAM. Compare the result with
the [linked images](../../firmware-optimization/firmware-optimization/images.csv).

## Library ranking

Group modules by library under `firmware/lib/` and show `src/` and
`include/` together. Headers in `include/` have no separate object files.
Their code counts with the modules that compile it, including library
modules. Percentages use the 64,388 ranked flash bytes.

| Rank | Directory under `firmware/` | Modules | Flash bytes | Share | Static SRAM bytes |
| ---: | --- | ---: | ---: | ---: | ---: |
| 1 | `lib/emulation/` | 12 | 22,929 | 35.6% | 2,220 |
| 2 | `src/` and `include/` | 10 | 20,188 | 31.4% | 167 |
| 3 | `lib/util/` | 7 | 11,004 | 17.1% | 664 |
| 4 | `lib/bus/` | 5 | 5,688 | 8.8% | 317 |
| 5 | `lib/peripherals/` | 6 | 2,659 | 4.1% | 28 |
| 6 | `lib/avr/` | 3 | 1,744 | 2.7% | 449 |
| 7 | `lib/iox/` | 1 | 176 | 0.3% | 22 |
| | **Total** | **44** | **64,388** | **100%** | **3,867** |

## Module ranking

The four largest modules account for 20,218 flash bytes. Start the
[targeted investigations](#targeted-investigations) with those files.

| Rank | Module under `firmware/` | Flash | Static SRAM |
| ---: | --- | ---: | ---: |
| 1 | [lib/emulation/cpmfs.c](../../../../../firmware/lib/emulation/cpmfs.c) | 5,704 | 443 |
| 2 | [lib/emulation/bdos.c](../../../../../firmware/lib/emulation/bdos.c) | 5,655 | 44 |
| 3 | [src/cli.c](../../../../../firmware/src/cli.c) | 4,476 | 0 |
| 4 | [src/cpm.c](../../../../../firmware/src/cpm.c) | 4,383 | 161 |
| 5 | [lib/util/zmodem.c](../../../../../firmware/lib/util/zmodem.c) | 3,372 | 0 |
| 6 | [lib/util/ffwrap.c](../../../../../firmware/lib/util/ffwrap.c) | 3,019 | 564 |
| 7 | [lib/emulation/fat.c](../../../../../firmware/lib/emulation/fat.c) | 2,700 | 234 |
| 8 | [src/memory.c](../../../../../firmware/src/memory.c) | 2,492 | 4 |
| 9 | [src/file.c](../../../../../firmware/src/file.c) | 2,426 | 0 |
| 10 | [src/z80.c](../../../../../firmware/src/z80.c) | 2,219 | 0 |
| 11 | [lib/emulation/dma.c](../../../../../firmware/lib/emulation/dma.c) | 2,115 | 40 |
| 12 | [lib/emulation/diskimg.c](../../../../../firmware/lib/emulation/diskimg.c) | 2,075 | 568 |
| 13 | [lib/util/disasm.c](../../../../../firmware/lib/util/disasm.c) | 1,748 | 0 |
| 14 | [src/z80ctrl.c](../../../../../firmware/src/z80ctrl.c) | 1,655 | 0 |
| 15 | [lib/bus/z80.c](../../../../../firmware/lib/bus/z80.c) | 1,600 | 52 |
| 16 | [lib/util/ihex.c](../../../../../firmware/lib/util/ihex.c) | 1,515 | 2 |
| 17 | [lib/avr/avr_uart.c](../../../../../firmware/lib/avr/avr_uart.c) | 1,491 | 432 |
| 18 | [lib/bus/memory.c](../../../../../firmware/lib/bus/memory.c) | 1,360 | 4 |
| 19 | [lib/emulation/acia.c](../../../../../firmware/lib/emulation/acia.c) | 1,211 | 404 |
| 20 | [lib/peripherals/tms9918.c](../../../../../firmware/lib/peripherals/tms9918.c) | 1,128 | 16 |
| 21 | [lib/emulation/floppy.c](../../../../../firmware/lib/emulation/floppy.c) | 1,032 | 150 |
| 22 | [lib/bus/memstream.c](../../../../../firmware/lib/bus/memstream.c) | 1,026 | 0 |
| 23 | [src/io.c](../../../../../firmware/src/io.c) | 1,005 | 0 |
| 24 | [lib/bus/io.c](../../../../../firmware/lib/bus/io.c) | 922 | 260 |
| 25 | [src/hardware.c](../../../../../firmware/src/hardware.c) | 824 | 0 |
| 26 | [lib/bus/bus.c](../../../../../firmware/lib/bus/bus.c) | 780 | 1 |
| 27 | [lib/peripherals/mmc.c](../../../../../firmware/lib/peripherals/mmc.c) | 755 | 8 |
| 28 | [lib/emulation/cpnet.c](../../../../../firmware/lib/emulation/cpnet.c) | 730 | 321 |
| 29 | [lib/util/strutil.c](../../../../../firmware/lib/util/strutil.c) | 724 | 0 |
| 30 | [lib/emulation/control.c](../../../../../firmware/lib/emulation/control.c) | 600 | 14 |
| 31 | [lib/emulation/fcb.c](../../../../../firmware/lib/emulation/fcb.c) | 581 | 0 |
| 32 | [lib/util/term.c](../../../../../firmware/lib/util/term.c) | 578 | 98 |
| 33 | [lib/peripherals/rtc.c](../../../../../firmware/lib/peripherals/rtc.c) | 524 | 0 |
| 34 | [src/term.c](../../../../../firmware/src/term.c) | 500 | 2 |
| 35 | [lib/emulation/msxkey.c](../../../../../firmware/lib/emulation/msxkey.c) | 346 | 2 |
| 36 | [src/coleco.c](../../../../../firmware/src/coleco.c) | 208 | 0 |
| 37 | [lib/emulation/cpmclock.c](../../../../../firmware/lib/emulation/cpmclock.c) | 180 | 0 |
| 38 | [lib/iox/mcp23s17.c](../../../../../firmware/lib/iox/mcp23s17.c) | 176 | 22 |
| 39 | [lib/peripherals/rtc_ds1302.c](../../../../../firmware/lib/peripherals/rtc_ds1302.c) | 152 | 0 |
| 40 | [lib/avr/avr_spi.c](../../../../../firmware/lib/avr/avr_spi.c) | 132 | 0 |
| 41 | [lib/avr/avr_timer.c](../../../../../firmware/lib/avr/avr_timer.c) | 121 | 17 |
| 42 | [lib/peripherals/sn76489.c](../../../../../firmware/lib/peripherals/sn76489.c) | 84 | 4 |
| 43 | [lib/util/xmodem.c](../../../../../firmware/lib/util/xmodem.c) | 48 | 0 |
| 44 | [lib/peripherals/chipsel.c](../../../../../firmware/lib/peripherals/chipsel.c) | 16 | 0 |
| | **Total** | **64,388** | **3,867** |

## Ranked experiments

Start with the four largest modules. The sizes below identify where
to look. Measure the saving on the complete linked image and drop
changes that only move bytes between functions.

| Rank | Experiment | Potential payoff | Effort |
| ---: | --- | --- | --- |
| 1 | Separate directory scanning from slot selection in `cpmfs.c` | Smaller frame and fewer register saves in the 1,208-byte `next_slot` | Low if LTO combined the two routines |
| 2 | Share regular-file checks in `src/cpm.c` | Four lookups in one 922-byte command use the same test | Low. Try one helper. |
| 3 | Share the random record reply in `bdos.c` | Small saving if GCC duplicated the same three-byte write | Low. Inspect both branches first. |
| 4 | Share repeated usage text in `src/cli.c` | Potentially larger, bounded by duplicate bytes in a 2,756-byte table | Moderate. Include the index and lookup code. |

### Targeted investigations

1. **Directory search.** If `search_step` was inlined into `next_slot`,
   try keeping it out of line. Compare saved registers and peak stack
   across both frames. Check stamped and plain directories, labels,
   partial sectors, extent filtering, cursor position and error returns.
   Time a full directory scan. Keep the
   [two-helper follow-up](#helper-trials) separate.
2. **Program launch.** In [cli_runcom](../../../../../firmware/src/cpm.c),
   share the `f_stat` success and non-directory test across the explicit
   COM path, utility search and two `zsdos.bin` locations. Keep the
   caller's `FILINFO` and compare lookup counts. Verify search order,
   missing or oversized files, the command tail, FCBs and boot behavior.
   Check `load_cpm_image` (516 bytes) and `cli_path` (440) for any
   remaining duplicate path logic.
3. **BDOS metadata.** Check whether [file_metadata](../../../../../firmware/lib/emulation/bdos.c)
   already shares the `mem_write16` call for `F_RANDREC` and `F_SIZE`.
   If the calls are separate, try one common write of the three bytes
   starting at `r0`. Keep `F_RANDREC` free of file lookups. Verify failed
   size requests leave the FCB untouched and guard the adjacent bytes.
4. **Monitor commands.** Count duplicate usage and help bytes in the
   [command definitions](../../../../../firmware/src/cli_commands.h) with the
   selected features. If the saving can cover the index, try sharing
   identical usage strings such as `<filename>` for `del` and `era`.
   Keep `<path>` for `rm` even though it uses the same handler.
   Compare alias errors and help output byte for byte. Check
   arity and handler selection in the command mock and integration tests.

Review the linked callers around `bdos_execute` (2,784 bytes),
`record_io` (1,128), `file_metadata` (1,052) and `cpmfs_metadata` (870).
Keep the warm 130-record transfer free of extra opens, stats, directory
reads and syncs. Verify aliases, permissions, timestamps and failed-close
retries.

Further down the ranking, `receive_batch` (1,054) and `send_batch` (880)
in `zmodem.c` already benefit from earlier work. See the completed
[receiver stack measurements](zmodem-stack-use.md)
for stack headroom. Check the linked body attributed to `ffw_write_exact` (866)
and `path_op` (1,312) for duplicated error handling. Preserve short
writes, read-only errors and data after remount.

For every candidate, build a matched pair with unchanged flags and
features. Report signed flash and static SRAM deltas. Inspect saved
registers, local frames and nested calls. Run the relevant mocks, host
integration and [affected hardware workloads](../../firmware-optimization/firmware-optimization.md#schedule-the-comparisons).
Reject repeatable slowdowns on common paths. Re-rank after accepting a
change and [recheck the compiler settings](../../firmware-optimization/avr-compiler-flags.md#recheck-the-avr-settings-on-the-final-code)
at the end.

## Helper trials

The [helper results](code-size-optimization/helpers.csv) compare
temporary builds before fast seek. Each function row repeats the
whole build's flash and static SRAM. Group by build and trial.
An entry size of `?` means the prologue did not match the frame
calculation. Disassembly lines measure neither bytes nor cycles.
The table below gives flash deltas in bytes from 82,314
with uniform `-Os` and 82,636 with `-O2` on `bus/io.c` and `bus/z80.c`.
All used 3,867 static SRAM bytes. The last column gives the estimated
entry frame of `bdos_execute` under `-Os`, including saved registers.
Each row kept the listed functions out of line.

| Helper or combination | Uniform | Local | Entry bytes |
| --- | ---: | ---: | ---: |
| Unchanged | +0 | +0 | 188 |
| `submit_present` in `bdos.c` | −70 | −80 | 188 |
| `cpmfs_submit_present` in `cpmfs.c` | +32 | +32 | 188 |
| `cpmfs_set_mtime` | −242 | −242 | 138 |
| `search_files` | −56 | −56 | 187 |
| `write_record_fcb` | −10 | −10 | 188 |
| `cpmfs_transfer_record` | +18 | +18 | 188 |
| `submit_present` and `cpmfs_set_mtime` | −508 | −518 | 76 |
| Both plus `search_files` | −428 | −438 | 76 |

Adding `search_files` to the pair cost 80 bytes even though it saved
56 on its own. Rebuild combinations before adding up savings. Keep
the distinction between separating these helpers and removing
[`NOINLINE` on `bdos_execute`](../../firmware-optimization/avr-compiler-flags.md#recheck-inlining-after-flag-changes),
which pushed the large frame into every DMA request.

### Review large local buffers

Look for functions where a large local array makes AVR-GCC repeatedly
adjust the frame pointer to reach small variables. Try allocating the
array on the caller's stack and passing it to a `NOINLINE` helper, as in
[`zm_receive`](../../../../../firmware/lib/util/zmodem.c). In isolation, this change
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

## Earlier module report

The [size report](../../../firmware-build.md#measure-flash-and-static-sram-by-module)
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
