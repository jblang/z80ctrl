# Code size optimization

**Open · 2026-12-17.** The regular build at `f115218` uses 83,260 flash
bytes and 4,103 bytes of static SRAM. The 44 ranked modules account for
64,388 flash bytes. The emulation library and monitor sources together
account for 67.0% of that code. Verify savings against the whole image.

**Next.** After the hot-path trials, refresh the ranking on the accepted
build. Inspect the largest functions in `cpmfs.c` and `bdos.c` together,
re-audit the `+588 B` net flash added in Order 2 (`cpmfs.c` `+280 B`, now
~5.98 KiB and still #1; `mcp23s17.c` `+184 B`; `diskimg.c` `+136 B`), and
review static `FIL` and CLMT SRAM usage if headroom gets tight (`22` static
`FIL`s ≈ `968 B` with `FF_USE_FASTSEEK=1`, including `8` in `acia.c`
`endpoints[4][2]` ≈ `352 B` and `8` in `diskimg.c` `slots[8]` plus `192 B`
for `maps[8][6]`). Keep the two-helper experiment as a separate follow-up.
No change to either helper has been accepted.

## Original plan

Reduce linked flash while preserving correctness, file throughput,
bus behavior and code clarity. Remove redundant logic, data and buffers
first. Keep the current features and guest interfaces. Apply the
[shared priorities](firmware-optimization.md#original-plan) and
[flash budget](firmware-optimization.md#when-to-spend-flash-for-speed).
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

Run the [module report](../../firmware-build.md#measure-flash-and-static-sram-by-module)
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
the [linked images](firmware-optimization/images.csv).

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
| 1 | [lib/emulation/cpmfs.c](../../../../firmware/lib/emulation/cpmfs.c) | 5,704 | 443 |
| 2 | [lib/emulation/bdos.c](../../../../firmware/lib/emulation/bdos.c) | 5,655 | 44 |
| 3 | [src/cli.c](../../../../firmware/src/cli.c) | 4,476 | 0 |
| 4 | [src/cpm.c](../../../../firmware/src/cpm.c) | 4,383 | 161 |
| 5 | [lib/util/zmodem.c](../../../../firmware/lib/util/zmodem.c) | 3,372 | 0 |
| 6 | [lib/util/ffwrap.c](../../../../firmware/lib/util/ffwrap.c) | 3,019 | 564 |
| 7 | [lib/emulation/fat.c](../../../../firmware/lib/emulation/fat.c) | 2,700 | 234 |
| 8 | [src/memory.c](../../../../firmware/src/memory.c) | 2,492 | 4 |
| 9 | [src/file.c](../../../../firmware/src/file.c) | 2,426 | 0 |
| 10 | [src/z80.c](../../../../firmware/src/z80.c) | 2,219 | 0 |
| 11 | [lib/emulation/dma.c](../../../../firmware/lib/emulation/dma.c) | 2,115 | 40 |
| 12 | [lib/emulation/diskimg.c](../../../../firmware/lib/emulation/diskimg.c) | 2,075 | 568 |
| 13 | [lib/util/disasm.c](../../../../firmware/lib/util/disasm.c) | 1,748 | 0 |
| 14 | [src/z80ctrl.c](../../../../firmware/src/z80ctrl.c) | 1,655 | 0 |
| 15 | [lib/bus/z80.c](../../../../firmware/lib/bus/z80.c) | 1,600 | 52 |
| 16 | [lib/util/ihex.c](../../../../firmware/lib/util/ihex.c) | 1,515 | 2 |
| 17 | [lib/avr/avr_uart.c](../../../../firmware/lib/avr/avr_uart.c) | 1,491 | 432 |
| 18 | [lib/bus/memory.c](../../../../firmware/lib/bus/memory.c) | 1,360 | 4 |
| 19 | [lib/emulation/acia.c](../../../../firmware/lib/emulation/acia.c) | 1,211 | 404 |
| 20 | [lib/peripherals/tms9918.c](../../../../firmware/lib/peripherals/tms9918.c) | 1,128 | 16 |
| 21 | [lib/emulation/floppy.c](../../../../firmware/lib/emulation/floppy.c) | 1,032 | 150 |
| 22 | [lib/bus/memstream.c](../../../../firmware/lib/bus/memstream.c) | 1,026 | 0 |
| 23 | [src/io.c](../../../../firmware/src/io.c) | 1,005 | 0 |
| 24 | [lib/bus/io.c](../../../../firmware/lib/bus/io.c) | 922 | 260 |
| 25 | [src/hardware.c](../../../../firmware/src/hardware.c) | 824 | 0 |
| 26 | [lib/bus/bus.c](../../../../firmware/lib/bus/bus.c) | 780 | 1 |
| 27 | [lib/peripherals/mmc.c](../../../../firmware/lib/peripherals/mmc.c) | 755 | 8 |
| 28 | [lib/emulation/cpnet.c](../../../../firmware/lib/emulation/cpnet.c) | 730 | 321 |
| 29 | [lib/util/strutil.c](../../../../firmware/lib/util/strutil.c) | 724 | 0 |
| 30 | [lib/emulation/control.c](../../../../firmware/lib/emulation/control.c) | 600 | 14 |
| 31 | [lib/emulation/fcb.c](../../../../firmware/lib/emulation/fcb.c) | 581 | 0 |
| 32 | [lib/util/term.c](../../../../firmware/lib/util/term.c) | 578 | 98 |
| 33 | [lib/peripherals/rtc.c](../../../../firmware/lib/peripherals/rtc.c) | 524 | 0 |
| 34 | [src/term.c](../../../../firmware/src/term.c) | 500 | 2 |
| 35 | [lib/emulation/msxkey.c](../../../../firmware/lib/emulation/msxkey.c) | 346 | 2 |
| 36 | [src/coleco.c](../../../../firmware/src/coleco.c) | 208 | 0 |
| 37 | [lib/emulation/cpmclock.c](../../../../firmware/lib/emulation/cpmclock.c) | 180 | 0 |
| 38 | [lib/iox/mcp23s17.c](../../../../firmware/lib/iox/mcp23s17.c) | 176 | 22 |
| 39 | [lib/peripherals/rtc_ds1302.c](../../../../firmware/lib/peripherals/rtc_ds1302.c) | 152 | 0 |
| 40 | [lib/avr/avr_spi.c](../../../../firmware/lib/avr/avr_spi.c) | 132 | 0 |
| 41 | [lib/avr/avr_timer.c](../../../../firmware/lib/avr/avr_timer.c) | 121 | 17 |
| 42 | [lib/peripherals/sn76489.c](../../../../firmware/lib/peripherals/sn76489.c) | 84 | 4 |
| 43 | [lib/util/xmodem.c](../../../../firmware/lib/util/xmodem.c) | 48 | 0 |
| 44 | [lib/peripherals/chipsel.c](../../../../firmware/lib/peripherals/chipsel.c) | 16 | 0 |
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
| 5 | Optional compile-time fixed I/O ports (`FEAT_SOFT_PORTS=0`) | Reclaims `256 B` static SRAM (`ports[256]`) and ~350–500 B flash (`device_read[]`, `device_write[]`, `iorq_assign`, `assign` CLI), plus ~11–18 AVR cycles/dispatch (~2.5–4% Altair `PIP`) | Moderate. Gate `assign`, keep dynamic `acia` attach and `tms_detect` working. |

### Targeted investigations

1. **Directory search.** If `search_step` was inlined into `next_slot`,
   try keeping it out of line. Compare saved registers and peak stack
   across both frames. Check stamped and plain directories, labels,
   partial sectors, extent filtering, cursor position and error returns.
   Time a full directory scan. Keep the
   [two-helper follow-up](#helper-trials) separate.
2. **Program launch.** In [cli_runcom](../../../../firmware/src/cpm.c),
   share the `f_stat` success and non-directory test across the explicit
   COM path, utility search and two `zsdos.bin` locations. Keep the
   caller's `FILINFO` and compare lookup counts. Verify search order,
   missing or oversized files, the command tail, FCBs and boot behavior.
   Check `load_cpm_image` (516 bytes) and `cli_path` (440) for any
   remaining duplicate path logic.
3. **BDOS metadata.** Check whether [file_metadata](../../../../firmware/lib/emulation/bdos.c)
   already shares the `mem_write16` call for `F_RANDREC` and `F_SIZE`.
   If the calls are separate, try one common write of the three bytes
   starting at `r0`. Keep `F_RANDREC` free of file lookups. Verify failed
   size requests leave the FCB untouched and guard the adjacent bytes.
4. **Monitor commands.** Count duplicate usage and help bytes in the
   [command definitions](../../../../firmware/src/cli_commands.h) with the
   selected features. If the saving can cover the index, try sharing
   identical usage strings such as `<filename>` for `del` and `era`.
   Keep `<path>` for `rm` even though it uses the same handler.
   Compare alias errors and help output byte for byte. Check
   arity and handler selection in the command mock and integration tests.
5. **Optional fixed I/O ports.** In [lib/bus/io.c](../../../../firmware/lib/bus/io.c)
   and [src/io.c](../../../../firmware/src/io.c), `ports[256]` uses `256 B`
   of static SRAM (6.2% of the `8631492` total) and `device_read[]`,
   `device_write[]`, `block_width[]`, `device_name[]` and `iorq_assign`
   total `479 B` of flash before `iorq_list` and the `assign` command.
   Dispatching internal ports through `ports[addr]` and PROGMEM pointers
   costs 25 AVR cycles per read or write (10 cycles on external ports).
   Evaluate a compile-time switch (e.g. `FEAT_SOFT_PORTS=0`) that replaces
   table lookup with a fixed `switch (addr)` and drops runtime `assign`.
   Keep `acia` dynamic attach/detach and runtime `tms_detect` working,
   avoid inlining large handlers into `iorq_dispatch` (see the
   [Trial 5b branch-range finding](../complete/firmware/iorq-optimization.md#rejected-trials-deviations-and-skipped-checks)),
   and measure both the net flash/SRAM savings and Altair `PIP` speedup.

Review the linked callers around `bdos_execute` (2,784 bytes),
`record_io` (1,128), `file_metadata` (1,052) and `cpmfs_metadata` (870).
Keep the warm 130-record transfer free of extra opens, stats, directory
reads and syncs. Verify aliases, permissions, timestamps and failed-close
retries.

Further down the ranking, `receive_batch` (1,054) and `send_batch` (880)
in `zmodem.c` already benefit from earlier work. See the completed
[receiver stack measurements](../complete/firmware/zmodem-stack-use.md)
for stack headroom. Check the linked body attributed to `ffw_write_exact` (866)
and `path_op` (1,312) for duplicated error handling. Preserve short
writes, read-only errors and data after remount.

For every candidate, build a matched pair with unchanged flags and
features. Report signed flash and static SRAM deltas. Inspect saved
registers, local frames and nested calls. Run the relevant mocks, host
integration and [affected hardware workloads](firmware-optimization.md#schedule-the-comparisons).
Reject repeatable slowdowns on common paths. Re-rank after accepting a
change and [recheck the compiler settings](avr-compiler-flags.md#recheck-the-avr-settings-on-the-final-code)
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
[`NOINLINE` on `bdos_execute`](avr-compiler-flags.md#recheck-inlining-after-flag-changes),
which pushed the large frame into every DMA request.

### Review large local buffers

Look for functions where a large local array makes AVR-GCC repeatedly
adjust the frame pointer to reach small variables. Try allocating the
array on the caller's stack and passing it to a `NOINLINE` helper, as in
[`zm_receive`](../../../../firmware/lib/util/zmodem.c). In isolation, this change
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

The [size report](../../firmware-build.md#measure-flash-and-static-sram-by-module)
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
