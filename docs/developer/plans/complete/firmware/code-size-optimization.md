# Code size optimization

**Complete · 2026-12-20.** Three passes over `2cb86d8` cut the stock Rev 6
image from 85,886 to 84,030 bytes of flash (−1,856) and from 3,873 to 3,835 of
static SRAM (−38). `bdos_execute` now reserves 76 bytes of stack on entry, down
from 188. Commit `2edb69e` has the final code (`b8e808f05828`).

See [Measure flash and static SRAM by module] to repeat the size report and the
[overview] for the rest of the series. The [full plan] has the original module
rankings and investigation notes. File names below are the ones in use at
`2edb69e`. Commit `c895ae3` later split `cpmfs.c`, `bdos.c`, `fat.c` and
`diskimg.c` into smaller files.

## Outcome

| Image | `2cb86d8` | Pass 1 | Pass 2 | Pass 3 |
| --- | ---: | ---: | ---: | ---: |
| HEX | `83f411bbf2ad` | `2af34f4c70a9` | `a9aff7a5c4c0` | `b8e808f05828` |
| Regular flash | 85,886 | 85,186 (−700) | 84,196 (−990) | 84,030 (−166) |
| Regular static SRAM | 3,873 | 3,873 | 3,873 | 3,835 (−38) |
| Diagnostic flash | 99,530 | 98,824 | 97,776 | 97,610 |
| Diagnostic static SRAM | 4,154 | 4,154 | 4,154 | 4,114 |

Final flash is 83,682 bytes of text and 348 of data. Static SRAM is 348 of data
and 3,487 of BSS, which leaves 12,549 of 16,384 bytes for the stack and heap.
Building without help descriptions gives 82,498 bytes of flash
(`b006ee7bc327`).

### Accepted changes

Each delta is against the build before it.

| Pass | Change | Flash | Effect |
| ---: | --- | ---: | --- |
| 1 | `NOINLINE` on `submit_present` and `cpmfs_set_mtime` | −380 | `bdos_execute` frame 188 → 76 bytes. `record_io` and `open_record` unchanged. |
| 1 | `NOINLINE` on `next_search_match` in `cpmfs.c` | −66 | `next_slot` 1,208 → 912 bytes, frame 48 → 24. `search_step` stays inline. |
| 1 | Share `regular_file()` in `cli_runcom` | −26 | Same probe order and lookup counts. GCC keeps it out of line without help. |
| 1 | Share 12 repeated usage strings in the monitor | −164 | `cli_parse_command` grew 34 bytes. Alias and usage output is tested exactly. |
| 1 | One exit for three cache hits in `open_cached` | −64 | 796 → 732 bytes |
| 2 | Mergeable `PSTR()` strings in `.progmem.str1.1` and four packed string tables | −418 | The linker now merges repeated flash strings from different files. |
| 2 | `puts_P`, `fputs_P` or `putchar` for 77 `printf_P` calls with no format | −274 | No variadic arguments to push and clean up |
| 2 | Combine messages in `iorq_survey` and `breakwatch` | −64 | `cli_survey` 916 → 824 bytes, `breakwatch` 1,156 → 1,094 |
| 2 | `NOINLINE poke_batch` | −68 | Keeps its 126-byte buffer off the interactive `cli_poke` frame (149 → 37) |
| 2 | `NOINLINE fill_mem_buf` | −70 | The 418-byte `fill_mem` became a 296-byte helper and a small wrapper. |
| 2 | `NOINLINE` on `load_cpm_image` and `load_cpm_image_buf` | −56 | `cli_runcom` stack back to 460 bytes |
| 2 | `NOINLINE` on `ffw_iterate` and `iterate_paths` | −34 | Stops three copies of a 256-byte frame in delete, copy and rename |
| 2 | `NOINLINE set_mtime_buf` | −6 | `bdos_execute` stayed at 76 bytes |
| 3 | `NOINLINE mem_loadbin_buf` | −124 | Moves a 512-byte buffer out of `mem_loadbin` |
| 3 | `path_work_t` and `NOINLINE path_op_work` in `fat.c` | −40 | The caller holds the path and a union of the other buffers |
| 3 | Compute the SN76489 mute commands in a loop | −10 | −4 SRAM |
| 3 | Move AVR timer tables to flash | +2 | −14 SRAM (15 bytes less one of padding) |
| 3 | Flash table for `mailbox_size()` in `dma.c` | +6 | −20 SRAM. Replaces a switch table GCC had put in SRAM. A static assertion checks the command order. |

Two `printf_P` calls stayed because mock tests depend on them: one in `file.c`
and the bus request timeout message.

### Rejected trials

| Pass | Trial | Measured against | Flash | Why it was dropped |
| ---: | --- | ---: | ---: | --- |
| 1 | `NOINLINE submit_present` alone | 85,886 | +50 | The frame stayed at 188 bytes. It pays only with `cpmfs_set_mtime`. |
| 1 | `NOINLINE search_step` alone | 85,506 | +2 | Combined stack rose from 48 to 59 bytes. |
| 1 | `NOINLINE` on `search_step` and `next_search_match` | 85,506 | −48 | 18 bytes worse than `next_search_match` alone |
| 1 | Share the random record reply in `file_metadata` | 85,414 | +2 | GCC already shares it. |
| 1 | `NOINLINE rename_op` in `fat.c` | 85,250 | +4 | `path_op` kept a 96-byte frame. |
| 1 | `NOINLINE op_mutate` in `cpmfs.c` | 85,250 | +12 | Larger image |
| 2 | Pass `batch_t*` out of `receive_batch` in `zmodem.c` | 84,202 | +108 | Pointer access cost more than frame access. |
| 2 | Pass `FIL*` out of `send_batch` in `zmodem.c` | 84,202 | +16 | Same |
| 3 | `NOINLINE mem_savebin_buf` | 84,072 | +8 | The wrapper cost more than the frame saved. |
| 3 | Bundle the `ffw_iterate` buffers in a struct | 84,080 | +14 | Offset arithmetic outweighed a 12-byte smaller `iterate_paths`. |
| 3 | `if` chain in `mailbox_size()` | 84,024 | +38 | Saved the same 20 SRAM bytes as the flash table, which cost 6. |

### Lessons

- **Move big buffers off shared frames.** AVR GCC repeatedly adjusts the frame
  pointer to reach small variables past a large array. A `NOINLINE` helper that
  takes the buffer from its caller avoids this. The same change to the four
  X/YMODEM and ZMODEM paths had saved 798 bytes against `036ba28`.
- **Savings don't add up.** Keeping `submit_present` and `cpmfs_set_mtime` out
  of line pays off as a pair. Adding `search_files`, which saved 56 bytes
  alone, cost 80 with the pair. Rebuild every combination.
- **Passing pointers can cost more than the frame saves.** Both ZMODEM trials
  grew.
- **GCC can put switch tables in SRAM.** Look for `CSWTCH` symbols in
  `.data`.
- **Frame figures cover function entry only.** Before Pass 2 split it,
  `cpmfs_set_mtime` took another 133 bytes when called. The later figure wasn't
  recorded. No peak stack measurement was recorded.
- **Large functions may hold inlined callees.** `ffw_write_exact` is 866 bytes
  because LTO puts FatFs's `f_write` in its only caller. It has no duplicate
  error handling to remove.

### Left alone

- **Speed work.** The disk I/O series had added 588 bytes. The larger
  `mcp23s17.c` (176 → 272) and `diskimg.c` (2,075 → 2,174) pay for faster SPI
  and floppy seeks, so none of it was reverted.
- **FatFs and its adapter.** They are a fixed cost of about 13,780 flash bytes.
- **`FIL` objects and seek maps.** With over 12 KiB of SRAM free, compacting
  them wasn't worth the risk.

## Original plan

Reduce linked flash while preserving correctness, file throughput, bus behavior
and clarity. Remove redundant logic, data and buffers first. Keep the features
and guest interfaces. Leave FatFs and its disk adapter alone. Follow the shared
[priorities] and [flash budget].

The first ranking at `f115218` pointed to four experiments in the largest
modules:

| Experiment | Result |
| --- | --- |
| Separate directory scanning from slot selection in `cpmfs.c` | Accepted for `next_search_match`, rejected for `search_step` |
| Share regular file checks in `src/cpm.c` | Accepted |
| Share the random record reply in `bdos.c` | Rejected. GCC had already done it. |
| Share repeated usage text in `src/cli.c` | Accepted |

Savings were judged on the complete image, and changes that only moved bytes
between functions were to be dropped. Every change also had to pass the
affected tests and cause no repeatable slowdown on a common path. A warm
130-record transfer could gain no extra opens, stats, directory reads or syncs.
The compiler settings were to be [rechecked on the final code]. They stayed the
same.

## Linked image

Flash by library, from the [module totals]. Compare rows with care, since LTO
can charge inlined code to its caller.

| Directory under `firmware/` | `f115218` | `2cb86d8` | Final | Final static SRAM |
| --- | ---: | ---: | ---: | ---: |
| `lib/emulation/` | 22,929 | 22,967 | 22,203 | 2,226 |
| `src/` and `include/` | 20,188 | 21,326 | 20,264 | 167 |
| `lib/util/` | 11,004 | 11,268 | 11,151 | 664 |
| `lib/bus/` | 5,688 | 7,333 | 7,147 | 63 |
| `lib/peripherals/` | 2,659 | 2,641 | 2,647 | 24 |
| `lib/avr/` | 1,744 | 1,740 | 1,740 | 433 |
| `lib/iox/` | 176 | 272 | 272 | 22 |
| `lib/fatfs/` (fixed) | 13,776 | 13,778 | 13,778 | 132 |
| Shared or ambiguous | 931 | 803 | 902 | 0 |
| Unattributed | 4,165 | 3,758 | 3,926 | 104 |
| **Whole image** | **83,260** | **85,886** | **84,030** | **3,835** |

Unattributed flash grew 168 bytes during this work, from the libc `puts_P` and
`fputs_P` routines and gaps in the merged string section.

`avr-nm -l` on the stock image finds only compiler runtime routines, and
linking with debug information changes the image. Building with
`-ffat-lto-objects` keeps the HEX identical and identifies most symbol owners.
The size report relies on this. It now skips strings the linker has folded into
a longer one.

### Evidence

- [Module totals] cover six builds. `2cb86d8-codesize`, `-p2` and `-p3` are the
  three passes. Filter by revision before adding rows.
- [Symbols] cover `f115218`. Symbols that share an address range occupy one
  row. Blank names mark gaps. Add `.text` and `.data` for flash, `.data` and
  `.bss` for static SRAM.
- [Helper trials] repeat the whole build's flash and SRAM on each function row.
  Group them by build and trial, because the same trial name has different
  results on different builds. An entry size of `?` means the prologue didn't
  match the frame calculation. Disassembly lines measure neither bytes nor
  cycles.
- [Board comparison] has the final smoke and application timings.
- [Firmware images] and the [run log] are shared by the series.

## Helper trials

These builds predate fast seek. The deltas are against 82,314 bytes with
uniform `-Os` and 82,636 with `-O2` on `bus/io.c` and `bus/z80.c`. All used
3,867 bytes of static SRAM. None was timed. The best pair became the first
change in Pass 1.

| Kept out of line | Trial in CSV | `-Os` | Local `-O2` | `bdos_execute` frame |
| --- | --- | ---: | ---: | ---: |
| Nothing | `stock` | +0 | +0 | 188 |
| `submit_present` in `bdos.c` | `submit` | −70 | −80 | 188 |
| `cpmfs_submit_present` in `cpmfs.c` | `pres` | +32 | +32 | 188 |
| `cpmfs_set_mtime` | `time` | −242 | −242 | 138 |
| `search_files` | `search` | −56 | −56 | 187 |
| `write_record_fcb` | `fcb` | −10 | −10 | 188 |
| `record_transfer` | `transfer` | +18 | +18 | 188 |
| `submit_present` and `cpmfs_set_mtime` | `submit-time` | −508 | −518 | 76 |
| Both plus `search_files` | `submit-time-search` | −428 | −438 | 76 |

Moving the 128-byte buffer in `record_io` to `bdos_execute` (`caller`) cost 84
bytes, and a separate wrapper (`wrapper`) cost 30. Neither shortened the
transfer function, so both were dropped. The `swap` and `close` trials
reproduced the stock size. What they changed was not recorded.

Don't confuse these helpers with [`NOINLINE` on `bdos_execute`][inlining],
which keeps its whole frame out of every DMA request.

## Verification

- **Host.** Unit and integration tests passed, including 71 Python tests. The
  Clang check of AVR device headers was skipped because it was unavailable.
- **Doxygen 1.18.0.** All seven profiles passed with no warnings.
- **Rev 6.** Each pass completed three regular smoke tests, listed in the [run
  log], and three `--apps` runs. The application runs on 2026-12-20 are
  `025106`, `025318` and `025452` for Pass 1, `034210`, `034422` and `034554`
  for Pass 2, and `041224`, `041436` and `041610` for Pass 3.

| Workload (s, mean of three) | `83f411bbf2ad` | `b8e808f05828` | Change |
| --- | ---: | ---: | ---: |
| `MD0:` slice 0 / slice 3 | 2.8542 / 2.1820 | 2.8539 / 2.1819 | −0.0003 / −0.0001 |
| Altair `PIP` | 1.7722 | 1.7731 | +0.0009 |
| `seqread.com` | 0.1852 | 0.1856 | +0.0004 |
| `altcopy.com` | 1.1979 | 1.2023 | +0.0044 |
| Slice 0 K→A, first / repeat | 2.7414 / 2.7441 | 2.7539 / 2.7409 | +0.0125 / −0.0032 |
| Slice 0 A→K, first / repeat | 2.2992 / 2.3176 | 2.3133 / 2.2921 | +0.0141 / −0.0255 |
| Slice 3 K→A, first / repeat | 1.9464 / 1.9656 | 1.9666 / 1.9662 | +0.0202 / +0.0006 |
| Slice 3 A→K, first / repeat | 1.4847 / 1.1943 | 1.4765 / 1.1830 | −0.0082 / −0.0113 |
| All application builds | 87.996 | 88.762 | +0.766 |

The changes were judged free of repeatable slowdowns. Two small ones have
ranges that don't overlap: `seqread.com` (+0.2%) and the first slice 3 copy
from K (+1.0%). The repeat of that copy was level.

SD write stalls of about two seconds remain in the means. One struck slice 3
A→K in each set (2.0417 and 2.0477 s). Another raised the final `m80_l80` run 2
to 18.578 s against 16.444 for the other two, which accounts for the slower
application total.

[Measure flash and static SRAM by module]:
  ../../../measuring-performance.md#measure-flash-and-static-sram-by-module
[overview]: firmware-optimization.md#outcome
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/firmware/code-size-optimization.md
[priorities]: firmware-optimization.md#original-plan
[flash budget]: firmware-optimization.md#when-to-spend-flash-for-speed
[rechecked on the final code]:
  avr-compiler-flags.md#recheck-the-avr-settings-on-the-final-code
[module totals]: code-size-optimization/modules.csv
[Symbols]: code-size-optimization/symbols.csv
[Helper trials]: code-size-optimization/helpers.csv
[Board comparison]: code-size-optimization/final-board.csv
[Firmware images]: firmware-optimization/images.csv
[run log]: firmware-optimization/runs.csv
[inlining]: avr-compiler-flags.md#recheck-inlining-after-flag-changes
