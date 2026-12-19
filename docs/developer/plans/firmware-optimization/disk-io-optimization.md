# Disk I/O optimization

**Open · 2026-12-19.** Ranks 1–6 are complete (`7c3f622`, `4f7bf1d`,
`efad9d5`, `0e51361`, and `e469503`), keeping the bounded fast-seek maps,
per-block sync baseline, and `FEAT_TIMER_IRQ=0`. Regular Rev 6 `e469503`
(`24547a9e20ba`, 83,682 flash and 4,123 static SRAM bytes) is installed on
`/dev/ttyUSB0`. Reopened at `9db03ea` for follow-up work on fixed disk image
sizing, write and monitor-return sync, and `cpmfs.c` open/size cleanup.

**Next.** Implement Milestone 1 (`zero` monitor command and fixed-size
`mount` validation), Milestone 2 (`CTRL_SYNC` on RomWBW block writes plus
`diskimg_sync_all()` on monitor return), and Milestone 3 (`cpmfs.c`
single-walk `op_open()` and `op_file_size()` sync cleanup). Verify on host
and Rev 6 hardware, comparing regular RomWBW `K→A` copy times and `--apps`
toolchain timings against `e469503`.

## Open follow-up work

**Problem.** Three remaining disk and FAT inefficiencies share the same
file-handling paths:

1. **Per-block `f_sync()` on RomWBW images.**
   [diskimg_write_block()](../../../../firmware/lib/emulation/diskimg.c) calls
   `f_sync(&slot->fp)` on every 512-byte write even though `f_write()` already
   writes aligned 512-byte blocks directly to the SD card via `disk_write()`
   and fixed-size images never change FAT allocation or file length. Each
   `f_sync()` reads `HD0.IMG`'s FAT directory sector, reads the RTC to bump
   `DIR_ModTime`, rewrites that same directory sector, and waits for
   `CTRL_SYNC`, costing ~290–830 ms per 16 KiB `K→A` copy and triggering
   multi-second SD write stalls.
2. **Dynamic image creation and missing monitor-return sync.**
   [floppy_mount()](../../../../firmware/lib/emulation/floppy.c) still creates
   0-byte files on typos (`DISKIMG_MNT_CREATE`) and grows Altair images
   dynamically, while returning from `z80_run()` or `z80_debug()` to the
   monitor does not flush or sync mounted disk images.
3. **Redundant directory walks and syncs in `cpmfs.c`.** `op_open()` calls
   `stat_file()` (`f_stat()`) and then `open_cached()` (`f_open()`) on
   non-wildcard opens, walking the FAT directory twice (~12.6 ms/open in Rank 5
   diagnostics vs ~7.5 ms for one walk). `op_file_size()` also calls
   `f_sync(&slot->file)` before reading `f_size(&slot->file)`, even though
   `f_size()` is already live in RAM.

**Goals.**

1. Add a `zero` monitor command to create pre-sized zeroed (or custom-filled)
   files on FAT for blank disk images and general use.
2. Restrict `mount` to existing disk images of exact recognized sizes, never
   creating missing files or extending images past EOF.
3. Commit each 512-byte RomWBW block write to SD flash with `CTRL_SYNC` without
   rewriting the image's FAT directory entry on every block.
4. Flush any pending Altair sector write and run a full `f_sync()` on every
   mounted writable disk image when returning to the monitor from `z80_run()`
   or `z80_debug()` (as well as on `unmount`).
5. Avoid the redundant second directory walk in `cpmfs.c:op_open()` and remove
   the redundant `f_sync()` in `cpmfs.c:op_file_size()`.

**Out of scope.**

- Changing FatFs `ff.c` implementation.
- Changing close-time sync semantics for regular FAT files (`fat.c`, `acia.c`,
  and `cpmfs.c` `record_io()`), which already follow normal FAT semantics on
  the hot path.
- Removing `cpmfs_sync()` before `f_readdir()` in `cpmfs_search_first()`.

### Sizing and sync policy

#### Recognized fixed image sizes

`mount` opens existing files only (`FA_OPEN_EXISTING`, removing
`DISKIMG_MNT_CREATE`) and rejects 0-byte files and any length outside these
layouts:

| Format | Allowed lengths (bytes) | Bounds and collision notes |
| --- | --- | --- |
| Altair / SIMH 137-byte sectors (`DISKIMG_FMT_SIMH`, `DISKIMG_FMT_ALTAIR`) | Exact 77-track (`337,568`) or 254-track (`1,113,536`) only | Neither is a multiple of 512, eliminating collisions with 512-byte block images. Fixed bounds: `RAW137_OFFSET(track, sector) + DISKIMG_RAW137_SIZE <= f_size(&slot->fp)`; no EOF extension. |
| RomWBW 512-byte floppies (`DISKIMG_FMT_RAW512_FD`) | Exact lengths in `floppy_geoms[]`: `368,640`, `737,280`, `1,182,720`, `1,228,800`, `1,474,560` | Matched before hard disk images. |
| RomWBW 512-byte hard disks (`DISKIMG_FMT_RAW512_HD`) | Non-zero multiples of 512 up to `DISKIMG_MAX_BLOCKS` | Excludes the five floppy geometries above. |

#### Write and sync behavior across storage paths

| Path | During writes | On close / unmount | On return to monitor |
| --- | --- | --- | --- |
| RomWBW 512 B block images (`diskimg_write_block`) | `ffw_write_exact()` direct SD write + `disk_ioctl(pdrv, CTRL_SYNC, NULL)` (no per-block FAT dir rewrite) | `diskimg_unmount()` runs `floppy_flush()` + `ffw_close()` (which calls `f_sync()`) | `diskimg_sync_all()` runs `f_sync(&slot->fp)` on exit from `z80_run()` / `z80_debug()` |
| Altair / SIMH 137 B floppies (`diskimg_write_raw137`) | Lazy `fs->win` buffering (unchanged; no per-sector `f_sync()`) | `diskimg_unmount()` runs `floppy_flush()` + `ffw_close()` | `diskimg_sync_all()` runs `floppy_flush()` + `f_sync(&slot->fp)` on exit from `z80_run()` / `z80_debug()` |
| CP/M-over-FAT (`cpmfs.c`) | No per-record `f_sync()` (unchanged) | `F_CLOSE` / eviction closes slot; keep `cpmfs_sync()` before `f_readdir()` in `cpmfs_search_first()`; drop redundant `f_sync()` in `op_file_size()` | `cpmfs_close_all()` |
| Direct FAT and ACIA files (`fat.c`, `acia.c`) | No per-write `f_sync()` (unchanged) | `FAT_CMD_CLOSE` / explicit `FAT_CMD_SYNC` / detach | `fat_close_all()` and `acia_reset()` |

### Milestone 1 — `zero` command and fixed-size `mount`

**Design.**

- **`zero <file> <size>[K|M] [fill]`:**
  - `size`: positive decimal byte count with optional case-insensitive `K`
    (×1,024) or `M` (×1,048,576) suffix, validated against overflow and zero.
  - `fill`: optional hex byte (matching `fill` / `poke` monitor conventions),
    defaulting to `0x00` (e.g., `e5` for blank CP/M images).
  - Safety: refuse to overwrite an existing file (`FA_CREATE_NEW`) and guard
    against mounted or open files via `fat_guard_mutation()`. Write in chunks
    using a small buffer to keep AVR stack use bounded. Evaluate
    `FF_USE_EXPAND` / `f_expand()` only if flash cost is justified; otherwise
    plain sequential writes allocate contiguously on fresh FAT32 space and
    produce a 1-extent CLMT.
- **Fixed-size `mount`:** Remove `DISKIMG_MNT_CREATE` so `open_image()` always
  uses `FA_OPEN_EXISTING`. Enforce the recognized fixed sizes above at mount
  time, enforce fixed bounds in `diskimg_can_write_raw137()` for all formats,
  and remove the Rank 6 `cltbl = NULL` EOF-extension path in `raw137_seek()`.

**Changes.**

- **Firmware:** Implement `cli_zero` in
  [file.c](../../../../firmware/src/file.c), register it in
  [cli_commands.h](../../../../firmware/src/cli_commands.h), and update
  [cpm.c](../../../../firmware/src/cpm.c),
  [diskimg.c](../../../../firmware/lib/emulation/diskimg.c),
  [diskimg.h](../../../../firmware/lib/emulation/diskimg.h), and
  [floppy.c](../../../../firmware/lib/emulation/floppy.c).
- **Tests:** Update
  [cli_mock_test.c](../../../../firmware/test/cli_mock_test.c),
  [floppy_mock_test.c](../../../../firmware/test/floppy_mock_test.c),
  [cpnet_fat_image_test.c](../../../../firmware/test/cpnet_fat_image_test.c)
  (replace `verify_floppy_fast_seek_and_extend` with fixed-size rejection and
  fast-seek coverage), and
  [guests.py](../../../../firmware/test/integration/guests.py)
  (`dsktest-short-floppy` verifies `mount` rejects short and 0-byte images and
  leaves their bytes unchanged).
- **Docs:** Update
  [monitor-commands.md](../../../reference/monitor-commands.md),
  [altairz80-disk-images.md](../../../guides/altairz80-disk-images.md),
  [monitor.md](../../../guides/monitor.md),
  [guest-tests.md](../../guest-tests.md), and
  [host-integration.md](../../host-integration.md).

**Acceptance.** `pio run -e rev6`, `pio run -e host -t check`,
`pio run -e host -t integration`, `audit-doxygen`, and `check_links.py` all
pass.

### Milestone 2 — Per-block `CTRL_SYNC` and monitor-return `diskimg_sync_all()`

**Design.**

- In `diskimg_write_block()`, replace `f_sync(&slot->fp)` after
  `ffw_write_exact()` with `disk_ioctl(slot->fp.obj.fs->pdrv, CTRL_SYNC, NULL)`.
  Confirm `f_write()` always takes the direct-write path on 512-byte aligned
  writes under `FF_FS_TINY=1`, and that FAT32 / exFAT metadata is unaffected
  because file size and cluster chains never change. Keep `BENCH_SYNC`
  measuring the `CTRL_SYNC` wait (updating labels or semantics in
  [benchmark.c](../../../../firmware/src/benchmark.c) only if needed) so
  diagnostic tables remain directly comparable.
- Add `diskimg_sync_all()` to flush any pending Altair sector buffer
  (`floppy_flush()`) and call `f_sync(&slot->fp)` on every mounted writable
  disk image, reporting any error. Call it on monitor return from both
  `z80_run()` and `z80_debug()` in
  [z80.c](../../../../firmware/lib/bus/z80.c) alongside `acia_reset()`,
  `cpmfs_close_all()`, and `fat_close_all()`.

**Changes.**

- **Firmware:** Update
  [diskimg.c](../../../../firmware/lib/emulation/diskimg.c),
  [diskimg.h](../../../../firmware/lib/emulation/diskimg.h),
  [z80.c](../../../../firmware/lib/bus/z80.c), and (if needed)
  [benchmark.c](../../../../firmware/src/benchmark.c).
- **Tests:** Confirm the host disk mock implements `CTRL_SYNC` and propagates
  failures as `DISKIMG_ERR_IO`. Add unit and mock tests verifying that
  `diskimg_write_block()` calls `CTRL_SYNC` without rewriting the FAT
  directory entry, `CTRL_SYNC` failure returns `DISKIMG_ERR_IO`, and
  `diskimg_sync_all()` flushes staged Altair writes and syncs modified images
  on monitor return.

**Acceptance.** Host checks, integration tests, Doxygen audit, and 3× regular
plus 3× diagnostic Rev 6 hardware runs pass readback, RTC, `MD0:`, and
cleanup. Record linked flash/SRAM deltas and RomWBW `K→A` / `sync` timing
improvements against `e469503` (`24547a9e20ba`) using the
[shared comparison procedure](firmware-optimization.md#schedule-the-comparisons).

### Milestone 3 — `cpmfs.c` single-walk `op_open()` and `op_file_size()` sync cleanup

**Design.**

- Refactor non-wildcard opens in
  [cpmfs.c](../../../../firmware/lib/emulation/cpmfs.c) `op_open()` to open
  once and obtain attributes from the `FIL`, falling back to `FA_READ` on
  read-only or write-protected files while preserving exact error and
  attribute semantics.
- Remove the redundant `f_sync(&slot->file)` before reading
  `f_size(&slot->file)` in `op_file_size()`, keeping `cpmfs_sync()` in
  `cpmfs_search_first()`.

**Changes.**

- **Firmware:** Update [cpmfs.c](../../../../firmware/lib/emulation/cpmfs.c)
  (`op_open()` and `op_file_size()` only).
- **Tests:** Update and run
  [cpmfs_mock_test.c](../../../../firmware/test/cpmfs_mock_test.c) and
  [cpnet_fat_image_test.c](../../../../firmware/test/cpnet_fat_image_test.c)
  for read-only fallback, aliases, cached open/size semantics, and directory
  visibility.

**Acceptance.** Host checks, integration tests, Doxygen audit, `BDOSTEST`, and
3× Rev 6 `--apps` (`M80`/`L80`, `Z80ASM`/`SLRNK`, HI-TECH C) runs pass with
expected outputs. Record open latency and toolchain timing deltas.

### Deferred RomWBW startup experiment

Revisit map creation only if startup becomes a problem with multiple
images. The [three-image fixture](#evaluate-fatfs-fast-seek) took 197
sector reads per image, even on fallback. Trace the first block request
per unit through the first prompt and both copies. If the guest touches
every drive at startup, deferral just shifts the wait.

If some images stay idle, compare mapping at [mount](../../../../firmware/lib/emulation/diskimg.c)
with mapping on the first valid block access for automatic mounts.
Attempt once per mount, including fallback, and clear state on remount.
Check the drive mask, later reads and writes on an idle drive, read-only
media and injected map errors. Only an undersized table permits fallback.
Reject a change that hides a media error or just improves menu time.

## Outcome

| Rank | Result | Commit | Regular flash (Δ) | Static SRAM (Δ) | Primary Rev 6 gain |
| ---: | --- | --- | ---: | ---: | --- |
| 1 | `SPI2X=1` (`10 MHz`) + pipelined SPI buffers | `7c3f622` | 83,092 (−2 vs `8631492`) | 4,099 (+0) | `read512` −8.4% to −9.0%, `write512` −16.9% |
| 2 | `mcp23s17.c` streamline, shadow skip, `iox0_write16` coalescing, `always_inline` | `7c3f622` | 83,278 (+184 vs `8631492`) | 4,099 (+0) | RomWBW copies −7.1% to −10.0%, Altair `PIP` −12.8%, `bdostest` −19.0% |
| 3 | `stop = end + 1` in `DEFINE_MEM_WRITE_PAGE` and `mem_read_page` | `4f7bf1d` | 83,266 (−12 vs `7c3f622`) | 4,099 (+0) | `write-block` −23.0%, 128 B reads −21.5% to −23.3%, `loadbin` −4.3% |
| 4 | Repeated-mount, standalone BDOS & `--apps` benchmarks (`FF_FS_TINY=0` ruled out; `512 B` read cache reverted) | `efad9d5` | +0 (bench only) | +0 (bench only) | Automated coverage; rejected `+466 B` / `+520 B` cache (<0.5% on real toolchains) |
| 5 | Warm-hit direct slot lookup in `cpmfs.c:open_record` + `NOINLINE open_record_slow` | `0e51361` | 83,546 (+280 vs `4f7bf1d`) | 4,123 (+24) | −2,248 to −2,314 cyc/rec (−11% to −12%), `seqread` −6.4%, `--apps` −0.483 s |
| 6 | Reuse `diskimg.c` fast-seek CLMT for floppy/SIMH/Altair images + `raw137_seek` skip | `e469503` | 83,682 (+136 vs `0e51361`) | 4,123 (+0) | `floppy-read` −35.5%, `floppy-write` −58.9%, Altair `PIP` −24.7%, `check_simh` −15.5% |

- **Net change vs `8631492` (start of Order 2):** `+588 B` flash (`83,094 → 83,682 B`), `+24 B` static SRAM (`4,099 → 4,123 B`), `record_io` stack frame `−51 B` (`204 → 153 B`).
- **Deferred item:** [Deferred RomWBW startup experiment](#deferred-romwbw-startup-experiment) (map creation on idle images) remains optional; current startup delay is acceptable.
- **Verification & limitations:** All accepted commits passed `pio run -e rev6`, `pio run -e host -t check` (all C mocks + 70 Python tests; Clang AVR device-header check skipped as unavailable on this host), `pio run -e host -t integration`, and repeated Rev 6 hardware smoke/diagnostic runs (plus `--apps` for Ranks 4–5). All slow SD card write stalls were retained in reported means and ranges. The temporary `floppy-read-first` / `floppy-read-buf` probe used to diagnose Rank 6 was reverted rather than added to `bench floppy` because `floppy-control` already matches `floppy-read-buf` within ~1%.

## Current baseline

The regular `e469503` image (Trial 6a) uses 83,682 flash (+136 B vs
`0e51361`, +588 B vs `8631492`) and 4,123 static SRAM bytes (+0 B vs
`0e51361`, +24 B vs `8631492`) with `FEAT_TIMER_IRQ=0`. Use the
[same setup and flags](firmware-optimization.md#schedule-the-comparisons)
for each comparison. Keep uniform `-Os`, shared prologues, relaxation
and LTO. The regular HEX SHA-256 prefix is `24547a9e20ba`.

These are hardware means in seconds from three regular Rev 6 runs with
`24547a9e20ba`. The menu, first prompt and session all start at `romwbw`.
The session ends after the second 130-record PIP copy. K is the CP/NET
drive and A is the image.

| Slice | Boot menu | CP/M prompt | K to A | A to K | Both copies | Session |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 2.044 | 3.691 | 2.917 | 2.290 | 5.207 | 12.395 |
| 3 | 2.044 | 3.826 | 2.107 | 1.185 | 3.292 | 9.601 |

BDOSTEST averaged 0.471 s (`0.466–0.481 s`), `boot CPMTEST.DSK` 0.640 s
(`0.640–0.641 s`), Altair PIP 1.802 s (`1.802–1.803 s`), `TYPE B:CHECK.TXT`
0.554 s (`0.554–0.554 s`), `check_simh` total 6.598 s (`6.590–6.603 s`),
`loadbin 2000 DATA.BIN` 0.076 s (`0.076–0.076 s`), `copy DATA.BIN COPY.BIN`
0.287 s (`0.262–0.311 s`), `seqread.com` 0.191 s (`0.191–0.191 s`),
`pip.com PIPCOPY.BIN=DATA.BIN[O]` 0.516 s (`0.503–0.531 s`),
`altcopy.com` 1.187 s (`1.176–1.194 s`), and SD-free RomWBW `MD0:`
464-record RAM-disk copies 2.858 s on slice 0 and 2.185 s on slice 3.
Before Rank 6, `0e51361` (`83,546 B` / `4,123 B`, `15d54e1314e5`)
averaged `2.898` / `2.320 s` on slice 0, `2.141` / `1.205 s` on slice 3,
`0.491 s` for BDOSTEST, `0.755 s` for `boot CPMTEST.DSK`, `2.393 s` for
Altair PIP, `0.697 s` for `TYPE B:CHECK.TXT`, `7.811 s` for `check_simh`,
`0.191 s` for `seqread.com`, `0.523 s` for `pip.com`, `1.833* s` for
`altcopy.com`, and `88.310 s` for `--apps` `all_builds` (`m80_l80`
16.489 s, `z80asm_slrnk` 4.380 s, `hitechc_build` 67.441 s). Before
Rank 5, `4f7bf1d` (`83,266 B` / `4,099 B`, `0b3535041619`)
averaged `2.931` / `2.582* s` on slice 0 (`3.1421 s` write stall on
run 1), `2.145` / `1.182 s` on slice 3, `0.472 s` for BDOSTEST,
`2.393 s` for Altair PIP, `0.076 s` for `loadbin`, `0.275 s` for
`copy DATA.BIN COPY.BIN`, and `2.858` / `2.185 s` on `MD0:`. Before Rank 3, `7c3f622` (`83,278 B` / `4,099 B`, `227d371e10e4`)
averaged `2.952` / `2.348 s` on slice 0, `2.156` / `1.204 s` on slice 3,
`2.864` / `2.185 s` on `MD0:`, `0.079 s` for `loadbin`, and `0.257 s` for
`copy DATA.BIN COPY.BIN` (`20261218-131129..131501`). Before Rank 1–2,
`8631492` (`83,094 B` / `4,099 B`, `9dc7de36025a`) averaged `3.076 s` for
Altair PIP (`3.071–3.086 s`), `0.594 s` for BDOSTEST (`0.588–0.599 s`),
`3.199` / `2.551 s` on slice 0, `2.321` / `1.329 s` on slice 3 and
`2.907` / `2.184 s` on `MD0:`. Earlier
[FatFs baseline timings](../complete/guest-software-and-storage/fatfs-upgrade.md#hardware-timings)
at `f115218` (`83,260 B` / `4,103 B`, `4ce8bc49d0f2`) averaged `3.311 s` for
Altair PIP and `0.604 s` for BDOSTEST. The single standalone PIP check at
`f115218` took 0.648 s for 16,640 bytes and verified data and timestamps.
Get repeated measurements before using standalone PIP as a throughput
baseline.

### Supporting evidence

The [fast seek comparison](disk-io-optimization/fast-seek.csv) covers
`016ca8e` to `a22d0cd`. The [FatFs comparison](../complete/guest-software-and-storage/fatfs-upgrade/comparison.csv)
covers `a22d0cd` to `f115218`. Both give three samples in seconds per
build and workload. Use the regular board rows for throughput. The
diagnostic subtotals overlap. See the [standalone PIP checks](../complete/guest-software-and-storage/fatfs-upgrade/standalone.csv)
for the separate timestamp and data verification.

| Data | What it covers |
| --- | --- |
| [Diagnostic batches](disk-io-optimization/diagnostics.csv) | File calls, block requests, record DMA and floppy operations. Join to the [run log](firmware-optimization.md#supporting-evidence) for build and input details. |
| [Isolated file calls](disk-io-optimization/primitives.csv) | Three early host and board measurements per call. The raw columns give nanoseconds or cycles per operation. |
| [Block timing](disk-io-optimization/block-timing.csv) | The separate host and board trials before fast seek. Seek and sync times fall within the block totals. |
| [Original host seeks](disk-io-optimization/host-seeks.csv) | Sector traffic by command, with reads for each backward seek in order. |
| [Mapped host seeks](disk-io-optimization/mapped-seeks.csv) | Offsets, sector reads, map size, status and duration for each call. Offset 4294967295 requests map creation. Empty copy fields identify calls outside the four timed copies. |

### Where the current copies spend time

Three diagnostic board runs on `f115218` gave these mean milliseconds
per copy. Each local block request includes dispatch, positioning, file
access and memory transfer. Sync is part of write time. The last column
covers 130 successful CP/NET records on K. Guest execution and file
metadata also contribute to the [whole command](#current-baseline).

| Slice, copy | Block reads | Block writes | Sync within writes | Backward seeks | Forward seeks | CP/NET records |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0, K to A | 718.52 | 903.75 | 832.42 | 0.76 | 0.36 | 180.68 |
| 0, A to K | 662.19 | 0 | 0 | 0.28 | 0.36 | 255.81 |
| 3, K to A | 331.12 | 360.47 | 289.41 | 0.49 | 0.24 | 182.61 |
| 3, A to K | 227.07 | 0 | 0 | 0.18 | 0.12 | 203.34 |

**Keep the long sync samples.** In the `f115218` diagnostic slice 0 K to A
runs, the same 37 sync calls took 1.914, 0.309 and 0.274 s in total.
Including the slow run, the diagnostic pair averaged 9.83% longer than
on `a22d0cd`. The cause is unresolved. Report sync within write time,
retain sync after every block write and [repeat both builds](firmware-optimization.md#repeat-and-resume)
if variation could change the decision.

The four copies still issued 240, 221, 114 and 77 block reads.
At 20 MHz, a saving of one AVR cycle per byte would be smaller than
the observed spread in [regular copy times](firmware-optimization/runs.csv).

| Slice | Block reads per pair | Potential saving at one cycle per byte | Slowest minus fastest pair |
| --- | ---: | ---: | ---: |
| 0 | 461 | 11.8 ms | 16.4 ms |
| 3 | 191 | 4.9 ms | 34.4 ms |

The isolated 512-byte file reads averaged 1.924 and 1.931 ms on the
two slices. Subtracting those times from whole block requests does
not isolate DMA overhead.

### Isolate the 512-byte guest write

The original [host traces](../complete/firmware/iorq-optimization/transfers.csv) show that
each of the 652 block reads per four-copy run wrote one full page and
two partial pages. Confirm the offsets and page counts on the current
host build. Measure the file read and guest write separately in
[block_io](../../../../firmware/lib/emulation/dma.c).

1. Add two cases to the [bus benchmark](../../hardware-validation.md#time-bus-operations).
   Time only `mem_write16` from a prepared 512-byte RAM buffer to
   guest addresses 4064h and 406Ch. Their low bytes are 100 and 108
   decimal. Report each offset separately. The existing `write512`
   case in `bench micro` measures a file write.
2. The [transfer helper](../../../../firmware/src/benchmark.c) uses
   eight-bit lengths and buffers for one 128-byte record plus guards.
   Allow for a 514-byte span and check stack use. Save the
   original range, verify every byte and both guards outside the timed
   interval, then restore and verify the range even after a failure.
3. Update the [expected rows](../../../../firmware/test/integration/guests.py)
   and [runner tests](../../../../firmware/test/test_board.py) together.
   Check 256 writes per offset on the host first. On the board compare
   mean cycles per write for the baseline and candidate using the
   [repeat procedure](firmware-optimization.md#repeat-and-resume).
   Use identical instrumentation in both builds.
4. If the cycle saving repeats, run the four regular PIP copies and
   verify readback and cleanup. Report the isolated and whole-copy
   results separately. If copy times remain inconclusive, report that
   uncertainty and weigh the measured cycle saving against flash cost.

### Repeatable file workloads

- Each regular board run copied `DATA.BIN` to `A:LOCAL.BIN` and returned
  it to `K:NET0.BIN` or `K:NET3.BIN`. All six returned files matched.
  The pair took 5.804–5.821 s on slice 0 and 3.693–3.727 s on slice 3.
- In the original host traces each K to A copy issued 131 sequential
  reads including EOF. Each return issued 130 writes and used a
  temporary filename before rename. Check the FCB, EOF, final name,
  exact length and contents. The timed counters omit EOF and metadata.
- Boot the two SIMH disks, copy `A:EX.SUB` to `B:CHECK.TXT`, unmount
  both and boot again. Compare the text on B with the source, check
  that no copy appeared on A and remove the test file.

### PIP automation still needed

The [smoke runner](../../../../firmware/test/rev6/checks.py) handles one
copy pair per slice. `--repeat` restarts the entire smoke test. The
first block DMA trial can use that runner as it stands. Automate the
following workloads before using them for comparisons.

- **Repeated copies on one mount.** Keep the image mounted and remove
  `A:LOCAL.BIN` before timing the second pair. Use `K:RPT0.BIN` or
  `K:RPT3.BIN` for the second return. Time each pair separately and
  compare both returned files with the original after close. For
  diagnostic runs, extend the [record counters](../../../../firmware/src/benchmark.c)
  to recognize the second pair and its filenames.
- **Standalone BDOS.** Reproduce the [standalone check](../complete/guest-software-and-storage/fatfs-upgrade/standalone.csv).
  Time a sequential read of all 130 records through standalone BDOS
  separately from the alternating reads and writes in PIP. Use the same
  input for both tests and include the final close in each total.
  Copy `PIP.COM` from slice 0 through CP/NET. In the disposable work
  directory, time `pip.com PIPCOPY.BIN=DATA.BIN[O]` through the next
  prompt. Compare the closed file with the original on the PC. On the
  board use ZMODEM for readback and check the `FAT_CMD_STAT` timestamp
  against the RTC and PC clock. The host fixture uses a fixed FAT date.

For both workloads, check that scratch names are free before starting.
Extend readback and cleanup to cover every new output, including the
temporary copy of `PIP.COM`. Rehearse success and failure on the host.
Exclude any run that fails verification or leaves scratch files behind.

## Ranked experiments

Rank by likely time saved across a typical session relative to implementation
and testing effort. Give repeated transfers more weight than startup.
Only a comparison on regular firmware establishes a saving.

| Rank | Experiment | Potential payoff | Effort |
| ---: | --- | --- | --- |
| 1 | Restore `SPI2X=1` (`10 MHz` SPI) and pipeline SPI buffer loops in `avr_spi.c` | High across SD transfers, DMA bus setup and debugger reads (`b712f96` halved classic SPI to `5 MHz`; `~0.41 ms/sector` wire saving = ~250–400 ms on slice 0, ~150–200 ms on slice 3, plus −48 cycles per MCP23S17 access) | Low. Single-bit change plus mock update and Rev 6 hardware check. |
| 2 | Streamline `iox0_write`, shadow-skip unchanged writes and coalesce Port A/B pairs | High on DMA (`SYS_INFO` −35–45% combined with `SPI2X`), `write-byte` (−50%), RomWBW/CP/NET/BDOS setup and debugger reads (`bus_request` + `bus_release` drop from 5 SPI calls to 2; `iox0_write` 220 → ~85–105 cyc) | Low–Moderate. Localized to `mcp23s17.c`, `bus.c` and `memory.c`. |
| 3 | Shorten the RomWBW block transfer loop | Moderate across both slices. Slice 0 makes 461 block reads per pair, each followed by a 512-byte transfer to guest RAM. | Low to inspect and try one loop change |
| 4 | Reduce FAT traffic in standalone BDOS copies | Potentially high on long alternating reads and writes if the shared sector window changes files on every record. | Low to measure, higher if extra buffering is needed |
| 5 | Reuse validated record lookups in BDOS and CP/NET | Moderate if path handling is significant. Each network copy moves 130 records through the shared code. | Moderate because aliases, permissions and remounts matter |
| 6 | Shorten Altair byte reads | Lower priority. The boot and copy issued 68,089 data reads. Only part of that time is byte handling. | Low to isolate, moderate to verify device behavior |

1. **SPI clock and buffered transfers.** In
   [avr_spi.c](../../../../firmware/lib/avr/avr_spi.c), commit `b712f96`
   cleared `SPI2X` on classic AVR for both `SPI_SLOW` and `SPI_FAST`,
   halving ATmega1284P SPI speed from `10 MHz` (`F_CPU/2`, as in `f5725d9`)
   to `5 MHz` (`F_CPU/4`) while AVR128DB64 kept `SPI_CLK2X_bm`. Set `SPI2X=1`
   for `SPI_FAST` and keep `SPI2X=0` for `SPI_SLOW` (`rtc_ds1306.c`, SD card
   init and user DMA SPI already switch to `SPI_SLOW`), and update
   [avr_spi_mock_test.c](../../../../firmware/test/avr_spi_mock_test.c). As
   a separate trial, pipeline `spi_receive_buf` and `spi_send_buf` so the
   next `SPDR` write starts before storing `*buf++`, overlapping loop overhead
   with the 16-cycle SPI shift. Verify SD readback, cleanup, `rtc`, MCP23S17
   stability and `bench` on Rev 6 hardware.
2. **MCP23S17 expander SPI overhead.** A single `iox0_write` currently takes
   220.5 AVR cycles (~124 cycles in call overhead across `iox_write`,
   `cs_activate` and `spi_exchange`). Inline chip-select and 3-byte `SPDR`
   polling in [mcp23s17.c](../../../../firmware/lib/iox/mcp23s17.c) to bring
   each write near 85–105 cycles with `SPI2X=1`. Add shadow skips on pure
   output/direction registers so `IOMR_HI` in
   [bus_request](../../../../firmware/lib/bus/bus.c) is free when already
   set and consecutive same-page transfers in
   [memory.c](../../../../firmware/lib/bus/memory.c) skip unchanged
   `ADDRHI_WRITE` calls. Use `iox0_write16` under the existing `BANK=0`,
   `SEQOP=1` pair-toggle mode to coalesce `IODIRA`+`IODIRB` in `bus_request`
   and `bus_release` (5 SPI calls down to 2) and test merging `MREQ_LO`
   (`GPIOA`) with `ADDRHI_WRITE` (`GPIOB`). Verify bus ownership, signal
   ordering, `bench`, `bus_status`, `MD0:` and all smoke copies on Rev 6.
3. **Block DMA.** Establish the [isolated write baseline](#isolate-the-512-byte-guest-write).
   The linked `mem_write_page` at `f115218` tests both the end address
   and wrap on every byte. Try a do-while loop that stops at the end
   address plus one modulo 256. Check both RAM and flash writers
   generated by [DEFINE_MEM_WRITE_PAGE](../../../../firmware/lib/bus/memory.c).
   Keep bus timing and direction changes intact. Check one byte, a full
   page, unaligned blocks, page and bank crossings and untouched guest
   RAM on failed reads. Drop it if the linked loop is unchanged, the
   isolated writes show no gain or regular copies slow down consistently.
4. **Standalone BDOS.** [Automate the standalone copy](#pip-automation-still-needed)
   and repeat it with the original input and a longer one
   across several CP/M extents. Repeat opens and searches in a directory
   with many entries. Count physical reads and writes per 128-byte
   record. Time close separately and include it in the total.
   The warm 130-record mock already
   avoids extra opens, directory reads, stats and syncs. If the trace
   shows repeated reloads, compare `FF_FS_TINY=1` with `0` in a separate
   host rehearsal build. Keep the [image regression test](../../../../firmware/test/cpnet_fat_image_test.c)
   on the stock build. It explicitly checks tiny mode and displacement
   of the shared window. Private buffers add 512 bytes per `FIL`, or 4,096
   bytes for eight image slots alone. Check linked SRAM and worst-case stack
   before any board trial. If the cost is prohibitive, use the result
   only to estimate the value of narrower buffering.
5. **BDOS and CP/NET.** Measure `exact_path` and `open_cached` inside
   [open_record](../../../../firmware/lib/emulation/cpmfs.c) on warm hits.
   If worthwhile, compare a direct match against the open slot with
   rebuilding the path each time. Fall back on any uncertainty. Verify
   aliases, changes of drive or user, access mode, stale handles, EOF,
   FCB updates and exact length after remount. Repeat both directions
   with CPNETLDR on slice 0 and NDOS3 on slice 3. Keep open, search
   and close costs separate.
6. **Altair.** Split [floppy reads](../../../../firmware/lib/emulation/floppy.c)
   into first byte of a sector and remaining buffered bytes. If the
   latter dominate, try a shorter common path. Compare with the
   [isolated 137-byte reads](#isolated-file-calls). Preserve the 137-byte
   boundary, padding, failed flush retry and status transitions. Repeat
   the two-disk copy and verify it after remount and reboot.

Run each experiment on the host first. Share unchanged fixtures and
baselines. Take promising candidates to hardware and compare means
from at least three runs. If fewer calls or faster byte transfers leave
the regular workload unchanged, stop before adding more buffering or
special cases. Retain the slow sync samples and include final close.
Keep [guest wait measurements](../complete/firmware/iorq-optimization.md#optional-follow-up-on-guest-wait-times)
optional. No logic analyzer is needed for these trials.

### Rank 1 and Rank 2 results

Trials 1a–1b (`avr_spi.c`, `avr_spi.h`, `avr_spi_mock_test.c`) and 2a–2c
(`mcp23s17.c`, `mcp23s17.h`, `bus_rev56.h`, `bus_rev34.h`, `bus.c`, `memory.c`,
plus host mocks) all passed `pio run -e host -t check` (64 Python tests and
all register/unit mocks) and `pio run -e host -t integration` (Trials 2a–2c).
All Rev 6 hardware batches passed readback, RTC, `MD0:`, and cleanup checks;
regular Trial 2c (`227d371e10e4`) is currently installed on `/dev/ttyUSB0`.

| Build | Regular flash (Δ vs `8631492`) | Static SRAM | Regular HEX | Diagnostic flash / SRAM | Diagnostic HEX |
| --- | ---: | ---: | --- | ---: | --- |
| Baseline (`8631492`) | 83,094 (0) | 4,099 (0) | `9dc7de36025a` | 96,318 / 4,282 | `52c89a3ed40d` |
| Trial 1a (`SPI2X=1`, `10 MHz`) | 83,094 (+0) | 4,099 (+0) | `e74db740974b` | 96,318 / 4,282 | `edbff60aca0a` |
| Trial 1b (+ pipelined SPI buffers) | 83,092 (−2) | 4,099 (+0) | `06e424e4c822` | 96,316 / 4,282 | `0d875ffc1d0c` |
| Trial 2a (+ `mcp23s17.c` streamline & shadow) | 83,166 (+72) | 4,099 (+0) | `02f6893a7df2` | 96,390 / 4,282 | `fdc56be4bc36` |
| Trial 2b (+ `iox0_write16` coalescing) | 83,264 (+170) | 4,099 (+0) | `7ca1e75edc8e` | 96,488 / 4,282 | `e353e887ed3a` |
| Trial 2c (+ `always_inline` CS/SPI helpers) | 83,278 (+184) | 4,099 (+0) | `227d371e10e4` | 96,502 / 4,282 | `45cfd31a9f59` |

Disassembly (`avr-objdump`) confirmed `spi_init` sets `SPI2X=1`, Trial 1b's
`mmc_disk_read` and `xmit_datablock` overlap buffer/loop work with the
16-cycle SPI shift (`in r24, SPDR` strictly before next `out SPDR`), and
Trial 2c eliminates `push`/`pop` and `rcall` SPI/CS overhead in `iox_write`,
`iox_read`, `iox0_write16`, and `bus_status`. Forcing `always_inline` on the
four ATmega1284P CS/SPI helpers in Trial 2c resolved the +22–40 cycle call
regression seen in Trial 2b on `addrhi-read`, `mreq-pair`, and single-page
bus operations.

**Diagnostic `--benchmark` and `--timed-smoke` means (AVR cycles at 20 MHz, 3 runs each):**

- `read512-0` / `read512-3` / `write512`: `30,116` / `30,203` / `19,265` (1a) → `27,595` / `27,481` / `16,009` (1b, −8.4% / −9.0% / −16.9%) → `27,636` / `27,500` / `15,971` (2c).
- `port-in` / `port-out`: `619.4` / `646.4` (1a) → `400.6` / `427.4` (2a) → `440.4` / `467.4` (2b) → `334.2` / `361.8` (2c, −46.0% / −44.0% vs 1a).
- `read-byte` / `write-byte`: `722.6` / `677.6` (1a) → `503.8` / `458.1` (2a) → `548.4` / `484.4` (2b) → `423.5` / `359.6` (2c, −41.4% / −46.9% vs 1a).
- `sys-info`: `4,118.9` (1a) → `3,614.7` (2a) → `3,467.0` (2b) → `3,219.8` (2c, −21.8% vs 1a).
- `addrhi-read` / `addrhi-write` / `mreq-pair`: `162.0` / `172.6` / `364.1` (1b) → `94.6` / `19.6` / `231.7` (2c, −41.6% / −88.7% / −36.4%).
- `debug-step` / `debug-break` / `debug-watch`: `1,528.0` / `702.0` / `9,213.9` (1b) → `882.5` / `559.6` / `8,545.2` (2c, −42.2% / −20.3% / −7.3%).
- `slice-0-ka-read` / `ak-read` / `slice-3-ka-read` / `ak-read`: `49,952` / `50,156` / `48,144` / `46,697` (1a) → `47,392` / `47,584` / `45,397` / `43,984` (1b) → `45,826` / `46,035` / `43,841` / `42,379` (2c).
- `floppy-read` / `floppy-write`: `732.3` / `526.8` (1a) → `692.2` / `512.9` (2c).

**Regular Rev 6 hardware smoke means (seconds, 3 runs each; all stall samples retained):**

| Workload | `8631492` | Trial 1a | Trial 1b | Trial 2a | Trial 2b | Trial 2c [range] | Δ (2c vs `8631492`) |
| --- | ---: | ---: | ---: | ---: | ---: | --- | ---: |
| `check_simh` | 8.873 | 8.065 | 7.826 | 7.819 | 7.826 | 7.821 [7.820–7.822] | −1.052 s (−11.9%) |
| Altair `PIP` | 3.076 | 2.771 | 2.684 | 2.681 | 2.688 | 2.683 [2.683–2.684] | −0.393 s (−12.8%) |
| `bdostest` | 0.594 | 0.524 | 0.642* | 0.481 | 0.476 | 0.481 [0.468–0.490] | −0.113 s (−19.0%) |
| Slice 0 menu / prompt | 2.729 / 4.433 | 2.335 / 3.960 | 2.218 / 3.822 | 2.206 / 3.804 | 2.205 / 3.802 | 2.195 / 3.787 | −0.534 s / −0.646 s |
| Slice 0 K→A / A→K | 3.199 / 2.551 | 3.602* / 2.460 | 2.999 / 2.386 | 2.992 / 2.342 | 2.968 / 2.340 | 2.962 [2.935–2.991] / 2.332 [2.323–2.342] | −7.4% / −8.6% |
| Slice 0 session | 13.858 | 13.591 | 12.747 | 12.669 | 12.638 | 12.602 [12.575–12.620] | −1.256 s (−9.1%) |
| Slice 3 menu / prompt | 2.729 / 4.561 | 2.334 / 4.090 | 2.218 / 3.956 | 2.206 / 3.937 | 2.205 / 3.934 | 2.195 / 3.920 | −0.534 s / −0.641 s |
| Slice 3 K→A / A→K | 2.321 / 1.329 | 2.758* / 1.915* | 2.188 / 1.218 | 2.178 / 1.211 | 2.161 / 1.212 | 2.156 [2.147–2.162] / 1.196 [1.183–1.203] | −7.1% / −10.0% |
| Slice 3 session | 10.743 | 11.266 | 9.855 | 9.817 | 9.796 | 9.759 [9.753–9.766] | −0.984 s (−9.2%) |
| `MD0:` slice 0 / 3 | 2.907 / 2.184 | 2.877 / 2.185 | 2.869 / 2.185 | 2.867 / 2.185 | 2.866 / 2.185 | 2.865 / 2.185 | −0.042 s / +0.001 s |

\*Retained SD card stall samples: Trial 1a regular run 2 `s3_A to K` (3.083 s) and run 3 `s0_K to A` / `s3_K to A` (4.716 s / 3.847 s); Trial 1b regular run 2 `bdostest` (0.942 s vs 0.508 / 0.476 s).

Rev 6 run IDs under `~/.local/state/z80ctrl/rev6/E94E-A264/runs/`:
- Trial 1a: `--benchmark` `20261218-084608`..`084617`; `--timed-smoke` `20261218-084634`..`084837`; regular `20261218-085020`..`085353`.
- Trial 1b: `--timed-smoke` `20261218-085912`..`090250`; regular `20261218-090529`..`090859`.
- Trial 2a: `--benchmark` `20261218-091558`..`091606`; `--timed-smoke` `20261218-091622`..`092000`; regular `20261218-092235`..`092605`.
- Trial 2b: `--benchmark` `20261218-093113`..`093121`; `--timed-smoke` `20261218-093142`..`093520`; regular `20261218-093749`..`094118`.
- Trial 2c: `--benchmark` `20261218-094559`..`094607`; `--timed-smoke` `20261218-094627`..`095004`; regular `20261218-095235`..`095604`.

Trial 2c is recorded under `7c3f622` in
[Firmware images](firmware-optimization/images.csv), the
[Run log](firmware-optimization/runs.csv), and the three
[diagnostic tables](firmware-optimization.md#supporting-evidence).

### Rank 3 results

Phase A added `BLOCK = 512` and the two guarded 514-byte `write-block-4064`
and `write-block-406c` cases to [benchmark.c](../../../../firmware/src/benchmark.c)
(diagnostic `transfer()` stack frame `0x0636` = 1,590 bytes before saved
registers and nested calls), [guests.py](../../../../firmware/test/integration/guests.py),
[test_board.py](../../../../firmware/test/test_board.py), and
[hardware-validation.md](../../hardware-validation.md#time-bus-operations).
[memory_transfer_mock_test.c](../../../../firmware/test/memory_transfer_mock_test.c)
was extended with `data_output` direction assertions, unaligned 512-byte,
single-byte, and full-page RAM/flash checks, and a failed `f_read` test
leaving guest RAM untouched.

Trials 3a (`DEFINE_MEM_WRITE_PAGE`) and 3b (`mem_read_page`, keeping both
`_NOP()`s) replaced `while (start <= end && start != 0)` in
[memory.c](../../../../firmware/lib/bus/memory.c) with
`uint8_t stop = end + 1; do { ... start++; } while (start != stop);`.
All builds passed `pio run -e host -t check` (68 Python tests and all C
mocks) and `pio run -e host -t integration` (plus `Z80CTRL_SUITE=benchmark`
for Phase A). Regular Trial 3b (`0b3535041619`) is currently installed on
`/dev/ttyUSB0`.

| Build | Regular flash (Δ vs `7c3f622`) | Static SRAM | Regular HEX | Diagnostic flash / SRAM | Diagnostic HEX |
| --- | ---: | ---: | --- | ---: | --- |
| Phase A (`7c3f622` + bench) | 83,278 (0) | 4,099 (0) | `227d371e10e4` | 96,692 / 4,282 | `ebd3ea911224` |
| Trial 3a (`DEFINE_MEM_WRITE_PAGE`) | 83,272 (−6) | 4,099 (0) | `7f0c04e24389` | 96,686 / 4,282 | `2cd434405d1f` |
| Trial 3b (+ `mem_read_page`) | 83,266 (−12) | 4,099 (0) | `0b3535041619` | 96,680 / 4,282 | `044c70bc5f26` |

Disassembly (`avr-objdump`) confirmed both loops shed four cycles per byte:
`mem_write_page` dropped from **16 → 12 cycles/byte** and `mem_read_page`
dropped from **14 → 10 cycles/byte**. (`mem_write_page_P` is unreferenced in
`rev6` and covered by `memory_transfer_mock_test.c`.)

**Diagnostic `--benchmark` means (AVR cycles/op at 20 MHz, 3 runs each):**

| Operation | Phase A | Trial 3a | Trial 3b | Δ (3b vs Phase A) |
| --- | ---: | ---: | ---: | ---: |
| `write-block-4064` | 8,906.4 | 6,861.3 | 6,860.2 | −2,046.2 (−23.0%) |
| `write-block-406c` | 8,906.1 | 6,859.2 | 6,860.6 | −2,045.5 (−23.0%) |
| `write-record` | 2,385.0 | 1,876.7 | 1,876.1 | −508.9 (−21.3%) |
| `write-page` / `write-bank` | 2,625.6 / 2,624.9 | 2,117.0 / 2,116.4 | 2,116.2 / 2,116.2 | −509.4 / −508.8 (−19.4%) |
| `write-window` | 4,080.1 | 3,571.8 | 3,571.3 | −508.8 (−12.5%) |
| `read-record` | 2,198.0 | 2,195.9 | 1,686.5 | −511.5 (−23.3%) |
| `read-page` / `read-bank` | 2,361.3 / 2,361.4 | 2,361.6 / 2,361.8 | 1,853.2 / 1,853.1 | −508.1 / −508.2 (−21.5%) |
| `read-window` | 3,828.0 | 3,828.0 | 3,319.5 | −508.5 (−13.3%) |
| `sys-info` | 3,219.8 | 3,183.1 | 3,183.0 | −36.8 (−1.1%) |

**Regular Rev 6 hardware smoke means (seconds, 3 runs each vs `7c3f622` runs `20261218-131129..131501`; all stall samples retained):**

| Workload | `7c3f622` | Trial 3b [range] | Δ |
| --- | ---: | --- | ---: |
| `loadbin 2000 DATA.BIN` | 0.0791 | 0.0757 [0.0757–0.0758] | −0.0034 s (−4.3%) |
| `loadhex RAM.HEX` / `savehex` | 1.7027 / 1.8434 | 1.6995 / 1.8398 | −0.0032 / −0.0035 s |
| `savebin 2000 60ff RAM.BIN` | 0.2134 | 0.2146 [0.1759–0.2518] | +0.0012 s |
| `copy DATA.BIN COPY.BIN` | 0.2568 | 0.2746 [0.2471–0.3127] | +0.0178 s |
| `boot CPMTEST.DSK` / Altair `PIP` | 0.7598 / 2.4020 | 0.7552 / 2.3927 | −0.0046 / −0.0093 s |
| `bdostest` | 0.4709 | 0.4717 [0.4680–0.4787] | +0.0008 s |
| RomWBW menu / prompt (slice 0 / 3) | 2.124 / 3.788, 3.922 | 2.042 / 3.689, 3.824 | −0.081 / −0.099, −0.098 s |
| Slice 0 K→A / A→K | 2.9522 / 2.3482 | 2.9313 [2.9006–2.9523] / 2.5822* [2.3015–3.1421] | −0.0209 / +0.2340* s |
| Slice 3 K→A / A→K | 2.1555 / 1.2036 | 2.1448 [2.1373–2.1551] / 1.1823 [1.1709–1.1958] | −0.0107 / −0.0212 s |
| Slice 0 / 3 session | 12.609 / 9.769 | 12.700* / 9.633 | +0.091* / −0.136 s |
| `MD0:` slice 0 / 3 (total `md0` check) | 2.8644 / 2.1845 (49.055) | 2.8577 [2.8575–2.8579] / 2.1845 (48.797) | −0.0066 / 0.0000 (−0.258 s) |

\*Trial 3b regular run 1 hit an SD card write stall on slice 0 A→K (`3.1421 s` vs `2.3015` / `2.3029 s` on runs 2–3).

All three Trial 3b regular runs passed readback (`COPY.BIN`, `RAM.BIN`,
`NET0.BIN`, `NET3.BIN` SHA-256 `8ffb2b1a61d8...`, `RAM.HEX` decoded), RTC,
`MD0:`, and cleanup.

Rev 6 run IDs under `~/.local/state/z80ctrl/rev6/E94E-A264/runs/`:
- Phase A `--benchmark`: `20261218-152944`..`152953`.
- Trial 3a `--benchmark`: `20261218-153157`..`153207`.
- Trial 3b `--benchmark`: `20261218-153400`..`153410`.
- Trial 3b regular: `20261218-153529`..`153900`.

Trial 3b is recorded under `4f7bf1d` in
[Firmware images](firmware-optimization/images.csv) and the
[Run log](firmware-optimization/runs.csv).

### Rank 4 results

`FF_FS_TINY=0` adds 512 bytes per `FIL` instance. Rev 6 carries 22
static `FIL`s (`diskimg.c` `slots[8]`, `acia.c` `endpoints[4][2]`,
`fat.c` `file_slots[4]` and `cpmfs.c` `files[2]`), adding 11,264 static
SRAM bytes (~15,363 B used out of 16,384 B, leaving only ~1,021 B free
for stack and heap on regular builds and ~838 B on diagnostic builds).
Stack-local `FIL`s also grow by 512 B each, which overflows stack on
ZMODEM, XMODEM, `f_copy`, `cpmfs` alias probes and diagnostic
`transfer()`. `FF_FS_TINY=0` was therefore ruled out without a board
trial and used only as a host sector-count reference.

To measure Rank 4 cleanly, the runner gained:

- Repeated-mount `RPT0.BIN`/`RPT3.BIN` copies in
  [checks.py](../../../../firmware/test/rev6/checks.py) with matching
  `rpt-*` diagnostic counters in
  [benchmark.c](../../../../firmware/src/benchmark.c) (`#ifdef BENCHMARK`
  only; regular Rev 6 unchanged at `83,266 B` / `4,099 B`).
- Standalone BDOS checks in `/TESTS/WORK`: `SEQREAD.COM` (130-record
  sequential read), `PIP.COM` (`PIPCOPY.BIN=DATA.BIN[O]` plus
  `FAT_CMD_STAT` size and RTC/PC timestamp verification) and
  `ALTCOPY.COM` (1-for-1 alternating read/write copy).
- Real-world `--apps` benchmarks in
  [apps.py](../../../../firmware/test/rev6/apps.py) and
  [run_board.py](../../../../firmware/test/run_board.py), staging
  Microsoft `M80`/`L80`, SLR `Z80ASM`/`SLRNK` and HI-TECH C v3.09
  (`CPP`, `P1`, `CGEN`, `OPTIM`, `ZAS`, `LINQ` against `LIBC.LIB`) from
  `guest/RomWBW/Source/Images/` at runtime.

Trial 4a tested a single 512-byte sector-aligned `read_cache` in
`cpmfs.c` (keeping `FF_FS_TINY=1`):

| Build | Regular flash (Δ vs `4f7bf1d`) | Static SRAM (Δ) | Regular HEX | Diagnostic flash / SRAM | Diagnostic HEX |
| --- | ---: | ---: | --- | ---: | --- |
| Baseline (`4f7bf1d`) | 83,266 (0) | 4,099 (0) | `0b3535041619` | 96,792 / 4,378 | `8f2f08137241` |
| Trial 4a (`+512 B` read cache) | 83,732 (+466) | 4,619 (+520) | `41e53404ab98` | 97,258 / 4,898 | `9e90d7c2ae4f` |

On the host 8 MiB FAT16 probe (`1 KiB` clusters,
`scratch/disk-io-opt/profile_rank4.c`), Trial 4a reduced physical sector
counts substantially:

| Workload | `FF_FS_TINY=1` base | Trial 4a (`+520 B`) | `FF_FS_TINY=0` ref |
| --- | ---: | ---: | ---: |
| `seq read 130 rec` | 53 R / 0 W | 38 R / 0 W (−28.3% R) | 38 R / 0 W |
| `seq read 512 rec` | 195 R / 0 W | 133 R / 0 W (−31.8% R) | 133 R / 0 W |
| `burst-130 copy 130 rec` | 73 R / 69 W | 58 R / 69 W (−20.5% R) | 41 R / 37 W |
| `1-for-1 alt copy 130 rec` | 267 R / 166 W | 58 R / 69 W (−78.3% R / −58.4% W) | 41 R / 37 W |
| `burst-256 copy 512 rec` | 262 R / 258 W | 199 R / 258 W (−24.0% R) | 136 R / 132 W |
| `1-for-1 alt copy 512 rec` | 1,032 R / 644 W | 257 R / 260 W (−75.1% R / −59.6% W) | 249 R / 248 W |

**Rev 6 hardware results (seconds, n=3 each; all SD stall samples retained):**

| Workload | `4f7bf1d` [range] | Trial 4a [range] | Δ |
| --- | --- | --- | ---: |
| `altcopy.com DATA.BIN ALTCOPY.BIN` | 1.2477 [1.2388–1.2650] | 0.4084 [0.3931–0.4184] | −0.8393 (−67.3%) |
| `seqread.com DATA.BIN` | 0.2042 [0.2010–0.2059] | 0.1997 [0.1996–0.1998] | −0.0045 (−2.2%) |
| `pip.com PIPCOPY.BIN=DATA.BIN[O]` | 0.5339 [0.5215–0.5424] | 0.5353 [0.5156–0.5518] | +0.0014 (+0.3%) |
| `bdostest` | 0.4890 [0.4691–0.5135] | 0.4692 [0.4686–0.4697] | −0.0199 (−4.1%) |
| Slice 0 K→A / A→K | 2.9071 / 2.3374 | 2.9319 / 2.3230 | +0.0249 / −0.0143 |
| Slice 0 repeat K→A / A→K | 2.9360 / 2.3339 | 2.9167 / 2.3102 | −0.0193 / −0.0236 |
| Slice 3 K→A / A→K | 2.1378 / 1.2078 | 2.6849\* / 1.2460 | +0.5472\* / +0.0382 |
| Slice 3 repeat K→A / A→K | 2.1272 / 1.4876\* | 2.1515 / 1.2019 | +0.0243 / −0.2857\* |
| `--apps` `m80_l80` | 16.623 [16.562–16.709] | 16.594 [16.564–16.634] | −0.029 (−0.2%) |
| `--apps` `z80asm_slrnk` | 4.493 [4.467–4.522] | 4.475 [4.452–4.491] | −0.019 (−0.4%) |
| `--apps` `hitechc_build` | 67.677 [67.598–67.737] | 68.420\* [67.647–69.902] | +0.743\* (+1.1%) |
| `--apps` `all_builds` | 88.793 [88.627–88.968] | 89.489\* [88.663–91.016] | +0.695\* (+0.8%) |

\*Retained SD card stalls: `4f7bf1d` regular run 2 `slice-3 repeat A→K` (`2.0377 s`); Trial 4a regular run 2 `slice-3 K→A` (`3.7901 s`) and Trial 4a `--apps` run 1 `linq.com` (`20.509 s`).

Diagnostic `--timed-smoke` confirmed `altcopy-bdos-read` fell from
`858.80 → 160.70 ms` (−81.3%), `altcopy-bdos-write` from
`259.57 → 128.94 ms` (−50.3%), and `seqread-bdos-read`, `pip-bdos-read`
and all four CP/NET `dma-read` totals each dropped ~5.9–6.0 ms
(−4.4% to −4.7%, skipping 97 `f_read` calls per 130 records). However,
real-world CP/M assemblers, linkers and HI-TECH C already buffer
internally and are Z80-CPU-bound, saving under 0.5% on every toolchain
(< 0.1 s out of 88.6 s on the fastest runs). **Decision:** reverted the
`cpmfs.c` read cache and cache-only tests, keeping the Rank 4 benchmark
automation. Regular `4f7bf1d` (`83,266 B` / `4,099 B`, `0b3535041619`)
remains installed on `/dev/ttyUSB0`.

Rev 6 run IDs under `~/.local/state/z80ctrl/rev6/E94E-A264/runs/`:
- `4f7bf1d` regular: `20261218-160856`, `161104`, `161552` (prior attempt `161314` timed out waiting for CP/M 2.2 `A>` prompt).
- `4f7bf1d` diagnostic (`rank4-base-diag`): `20261218-161914`, `162127`, `162343`.
- Trial 4a diagnostic (`trial4a-diag`): `20261218-162918`, `163130`, `163343`.
- Trial 4a regular (`trial4a-regular`): `20261218-163651`, `163858`, `164109`.
- Trial 4a `--apps`: `20261218-172452`, `172707`, `172840`.
- `4f7bf1d` `--apps`: `20261218-195018`, `195231`, `195404`.

### Rank 5 results

Trial 5a (`0e51361`) added canonical uppercase 7-bit `fn[11]` and
`dir_len` to `file_slot_t` in
[cpmfs.c](../../../../firmware/lib/emulation/cpmfs.c) (reordered so
`cdir`, `fn`, `dir_len`, `valid` and `path[0]` stay within AVR's
63-byte `ldd` displacement), checked warm hits directly via
`slot_matches()` inside `open_record()`, and moved the fallback
`exact_path()` + `open_cached()` path into `NOINLINE open_record_slow()`.
[cpmfs_mock_test.c](../../../../firmware/test/cpmfs_mock_test.c) and
[cpnet_fat_image_test.c](../../../../firmware/test/cpnet_fat_image_test.c)
added tests for attribute bits, fallback spellings, invalid names, root
boundaries, access upgrades, `f_chdir` across relative `"."` slots and
volume remounts. All host checks (C mocks + 70 Python tests) and
integration tests passed.

| Build | Regular flash (Δ vs `4f7bf1d`) | Static SRAM (Δ) | Regular HEX | Diagnostic flash / SRAM | Diagnostic HEX |
| --- | ---: | ---: | --- | ---: | --- |
| Baseline (`4f7bf1d`) | 83,266 (0) | 4,099 (0) | `0b3535041619` | 96,792 / 4,378 | `8f2f08137241` |
| Trial 5a (`0e51361`) | 83,546 (+280) | 4,123 (+24) | `15d54e1314e5` | 97,074 / 4,402 | `fb83b9a17ae8` |

`record_io()` stack frame shrank from **204 B (`0xCC`) → 153 B
(`0x99`, −51 B)**; `open_record_slow()` holds the 53-byte `path`
buffer. Disassembly confirmed zero calls to `exact_path()`,
`open_cached()`, `strcasecmp()` or `strchr_P()` on the warm path.

**Diagnostic `--timed-smoke` (n=3, 20 MHz AVR cycles/op):**

| Counter | Count | `4f7bf1d` (ms, cyc/op) | Trial 5a (ms, cyc/op) | Δ (cyc/op, %) |
| --- | ---: | ---: | ---: | ---: |
| `seqread-bdos-read` | 131 | 125.24 (`19,119.9`) | 110.51 (`16,872.1`) | −2,247.8 (−11.8%) |
| `pip-bdos-read` | 131 | 126.68 (`19,341.0`) | 111.52 (`17,026.6`) | −2,314.4 (−12.0%) |
| `pip-bdos-write` | 130 | 144.63 (`22,250.7`) | 153.75\* (`23,653.9`) | +1,403.2\* (+6.3%) |
| `altcopy-bdos-read` | 131 | 858.80 (`131,114.8`) | 836.88 (`127,767.3`) | −3,347.5 (−2.6%) |
| `altcopy-bdos-write` | 130 | 259.57 (`39,934.2`) | 234.28 (`36,043.7`) | −3,890.5 (−9.7%) |
| `slice-0-dma-read` | 130 | 134.69 (`20,722.1`) | 120.02 (`18,464.7`) | −2,257.4 (−10.9%) |
| `slice-0-rpt-dma-read` | 130 | 134.82 (`20,741.9`) | 120.13 (`18,481.2`) | −2,260.7 (−10.9%) |
| `slice-3-dma-read` | 130 | 135.07 (`20,779.5`) | 120.10 (`18,476.8`) | −2,302.7 (−11.1%) |
| `slice-3-rpt-dma-read` | 130 | 134.78 (`20,735.5`) | 120.11 (`18,478.8`) | −2,256.7 (−10.9%) |
| `slice-0-dma-write` | 130 | 206.63\* (`31,789.8`) | 147.56 (`22,700.8`) | −9,089.0\* (−28.6%) |
| `slice-0-rpt-dma-write` | 130 | 433.83\* (`66,742.6`) | 143.97 (`22,149.9`) | −44,592.7\* (−66.8%) |
| `slice-3-dma-write` | 130 | 272.66\* (`41,947.2`) | 136.03 (`20,927.5`) | −21,019.7\* (−50.1%) |
| `slice-3-rpt-dma-write` | 130 | 159.34 (`24,513.3`) | 142.84 (`21,975.3`) | −2,538.0 (−10.4%) |
| `bdos-open` / `search` / `close` | 12/10/10 | 76.79 / 26.59 / 33.50 | 76.42 / 26.39 / 37.02\* | −0.5% / −0.8% / +10.5%\* |
| `seqread` open / close | 1 / 1 | 12.58 / 0.30 | 12.62 / 0.30 | +0.3% / −0.4% |
| `pip` open / close | 2 / 1 | 24.76 / 22.81\* | 24.79 / 14.26 | +0.1% / −37.5%\* |
| `altcopy` open / close | 1 / 2 | 12.59 / 13.30 | 12.63 / 13.31 | +0.3% / +0.1% |

\*Retained SD write stalls: `pip-bdos-write` Trial 5a `[166.44, 135.24, 159.57 ms]` vs base `[137.76, 148.57, 147.56 ms]`; `bdos-close` Trial 5a `[44.08, 33.74, 33.24 ms]`; `pip-bdos-close` base run 3 (`40.6 ms`); `dma-write` base stalls on `slice-0` (`296.94 ms`), `slice-0-rpt` (`977.67 ms`) and `slice-3` (`433.63 ms`).

**Regular Rev 6 hardware smoke & `--apps` (seconds, n=3 each; all stall samples retained):**

| Workload | `4f7bf1d` [range] | Trial 5a [range] | Δ |
| --- | --- | --- | ---: |
| `seqread.com DATA.BIN` | 0.2042 [0.2010–0.2059] | 0.1911 [0.1910–0.1912] | −0.0131 (−6.44%) |
| `pip.com PIPCOPY.BIN=DATA.BIN[O]` | 0.5339 [0.5215–0.5424] | 0.5228 [0.5034–0.5560] | −0.0111 (−2.07%) |
| `altcopy.com DATA.BIN ALTCOPY.BIN` | 1.2477 [1.2388–1.2650] | 1.8327\* [1.1930–3.0961] | +0.5851\* (+46.9%) |
| `bdostest` | 0.4890 [0.4691–0.5135] | 0.4905 [0.4803–0.4956] | +0.0014 (+0.29%) |
| `check_simh` (total) | 7.8163 [7.8130–7.8230] | 7.8113 [7.8100–7.8120] | −0.0050 (−0.06%) |
| `MD0:` slice 0 / slice 3 | 2.8579 / 2.1844 | 2.8576 / 2.1845 | −0.0002 / +0.0001 |
| Slice 0 K→A / A→K | 2.9071 / 2.3374 | 2.8981 / 2.3198 | −0.0089 / −0.0175 |
| Slice 0 repeat K→A / A→K | 2.9360 / 2.3339 | 2.9359 / 2.3035 | −0.0001 / −0.0303 |
| Slice 3 K→A / A→K | 2.1378 / 1.2078 | 2.1406 / 1.2054 | +0.0029 / −0.0024 |
| Slice 3 repeat K→A / A→K | 2.1272 / 1.4876\* | 2.1182 / 1.2072 | −0.0090 / −0.2804\* |
| `--apps` `m80_l80` | 16.623 [16.562–16.709] | 16.489 [16.462–16.505] | −0.134 (−0.81%) |
| `--apps` `z80asm_slrnk` | 4.493 [4.467–4.522] | 4.380 [4.334–4.410] | −0.113 (−2.51%) |
| `--apps` `hitechc_build` | 67.677 [67.598–67.737] | 67.441 [67.380–67.507] | −0.236 (−0.35%) |
| `--apps` `all_builds` | 88.793 [88.627–88.968] | 88.310 [88.176–88.415] | −0.483 (−0.54%) |

\*Retained SD stalls: `altcopy.com` Trial 5a run 1 (`3.0961 s`; runs 2–3 were `1.1930` / `1.2091 s`); `slice-3 repeat A→K` baseline run 2 (`2.0377 s`). All three `--apps` ranges were strictly faster and non-overlapping (`linq.com` −0.165 s, `m80.com` −0.126 s, `z80asm.com` −0.104 s, `cpp.com` −0.040 s, `cgen.com` −0.031 s).

**Decision:** kept Trial 5a (`0e51361`) and installed regular `15d54e1314e5` on `/dev/ttyUSB0`.

Rev 6 run IDs under `~/.local/state/z80ctrl/rev6/E94E-A264/runs/`:
- Diagnostic (`trial5a-diag`): `20261218-201921`, `204026`, `204241` (`201612` failed in `md0` with an unexpected AVR reset; `202134` was interrupted by sleep).
- Regular smoke (`trial5a-regular`): `20261218-204536`, `204746`, `204954`.
- Regular `--apps`: `20261218-205221`, `205433`, `205606`.

Trial 5a is recorded under `0e51361` in
[Firmware images](firmware-optimization/images.csv) and the
[Run log](firmware-optimization/runs.csv).

### Rank 6 results

A temporary `#ifdef BENCHMARK` probe on `0e51361` (`boot CPMTEST.DSK` +
`PIP B:CHECK.TXT=A:EX.SUB`, both images 1,113,536 B) split the 75,213
`floppy-read` calls (2,599.6 ms) into:

- `floppy-read-first` (`load_sector()`): **549 calls, 2,157.4 ms
  (83.0%)**, `78,594.6 cyc/op` (3.93 ms/sector, ~7.8× slower than
  isolated `read137`).
- `floppy-read-buf` (cached byte reads): **74,664 calls, 442.2 ms
  (17.0%)**, `118.4 cyc/op`.

The probe was reverted after diagnosis because `floppy-control`
(`117.5 cyc/op`) already tracks the per-byte `iorq_dispatch` cost.
`diskimg_mount()` had only been creating FatFs fast-seek cluster link
maps (`cltbl`) for `DISKIMG_FMT_RAW512_HD`, leaving SIMH and Altair
images walking the FAT chain linearly on every backward seek.

Trial 6a (`e469503`) reused the existing `static DWORD
maps[DISKIMG_NUM_DRIVES][6]` in
[diskimg.c](../../../../firmware/lib/emulation/diskimg.c) for all
supported non-empty disk images (`+0 B` static SRAM), skipped redundant
`ffw_seek()` calls in `raw137_seek()` when `!f_error(fp) && f_tell(fp)
== offset`, and cleared `fp->cltbl` before extending past EOF on writes.
[floppy_mock_test.c](../../../../firmware/test/floppy_mock_test.c)
added `check_fast_seek_and_sequential()`,
[cpnet_fat_image_test.c](../../../../firmware/test/cpnet_fat_image_test.c)
added `verify_floppy_fast_seek_and_extend()` against real FatFs, and
[memory_transfer_mock_test.c](../../../../firmware/test/memory_transfer_mock_test.c)
was updated to handle `CREATE_LINKMAP` and keep `fp->fptr` current. All
host checks (all C mocks + 70 Python tests) and integration tests
(including `dsktest` and `dsktest-short-floppy`) passed.

| Build | Regular flash (Δ vs `0e51361`) | Static SRAM (Δ) | Regular HEX | Diagnostic flash / SRAM | Diagnostic HEX |
| --- | ---: | ---: | --- | ---: | --- |
| Baseline (`0e51361`) | 83,546 (0) | 4,123 (0) | `15d54e1314e5` | 97,074 / 4,402 | `fb83b9a17ae8` |
| Trial 6a (`e469503`) | 83,682 (+136) | 4,123 (+0) | `24547a9e20ba` | 97,210 / 4,402 | `f5e01ec6139b` |

**Diagnostic `--timed-smoke` (n=3, 20 MHz AVR cycles/op):**

| Counter | Count | `0e51361` (ms, cyc/op) | Trial 6a (ms, cyc/op) | Δ |
| --- | ---: | ---: | ---: | ---: |
| `floppy-read` | 68,089 | 2,359.13 (`693.0`) | 1,522.24 (`447.1`) | −836.88 ms (−35.5%) |
| `floppy-write` | 552 | 14.16 (`513.0`) | 5.83 (`211.1`) | −8.33 ms (−58.9%) |
| `floppy-control` | 80,143 | 470.26 (`117.4`) | 470.98 (`117.5`) | +0.72 ms (+0.2%) |
| `read137` | 32 | 15.73 (`9,831.3`) | 16.41 (`10,254.0`) | +0.68 ms (+4.3%) |

**Regular Rev 6 hardware smoke (seconds, n=3 each; all stall samples retained):**

| Workload | `0e51361` [range] | Trial 6a [range] | Δ |
| --- | --- | --- | ---: |
| `boot CPMTEST.DSK` | 0.7550 [0.7547–0.7554] | 0.6404 [0.6400–0.6409] | −0.1146 (−15.2%) |
| Altair `PIP B:CHECK.TXT=A:EX.SUB` | 2.3930 [2.3927–2.3934] | 1.8023 [1.8021–1.8025] | −0.5907 (−24.7%) |
| Altair `TYPE B:CHECK.TXT` | 0.6969 [0.6967–0.6972] | 0.5538 [0.5538–0.5539] | −0.1431 (−20.5%) |
| `check_simh` (total) | 7.8113 [7.8100–7.8120] | 6.5980 [6.5900–6.6030] | −1.2133 (−15.5%) |
| `bdostest` | 0.4905 [0.4803–0.4956] | 0.4708 [0.4657–0.4809] | −0.0197 (−4.0%) |
| `seqread.com DATA.BIN` | 0.1911 [0.1910–0.1912] | 0.1911 [0.1910–0.1911] | 0.0000 (0.0%) |
| `pip.com PIPCOPY.BIN=DATA.BIN[O]` | 0.5228 [0.5034–0.5560] | 0.5159 [0.5029–0.5309] | −0.0069 (−1.3%) |
| `altcopy.com DATA.BIN ALTCOPY.BIN` | 1.8327\* [1.1930–3.0961] | 1.1865 [1.1757–1.1935] | −0.6462\* (−35.3%) |
| `MD0:` slice 0 / slice 3 | 2.8576 / 2.1845 | 2.8575 / 2.1845 | −0.0001 / 0.0000 |
| Slice 0 K→A / A→K | 2.8981 / 2.3198 | 2.9174 / 2.2897 | +0.0193 / −0.0302 |
| Slice 3 K→A / A→K | 2.1406 / 1.2054 | 2.1068 / 1.1855 | −0.0339 / −0.0200 |

\*`0e51361` run 1 retained an SD stall on `altcopy.com` (`3.0961 s`).

**Decision:** kept Trial 6a (`e469503`) and installed regular `24547a9e20ba` on `/dev/ttyUSB0`.

Rev 6 run IDs under `~/.local/state/z80ctrl/rev6/E94E-A264/runs/`:
- Diagnostic (`trial6a-diag`): `20261218-212654`, `212907`, `213119`.
- Regular smoke (`trial6a-regular`): `20261218-213417`, `213625`, `213832`.

Trial 6a is recorded under `e469503` in
[Firmware images](firmware-optimization/images.csv) and the
[Run log](firmware-optimization/runs.csv).

## Original plan

**Leave FatFs implementation code and the disk adapter unchanged.**
Evaluate [configuration options](../../../../firmware/lib/fatfs/ffconf.h)
and targeted compiler or linker settings when they could save substantial
file operation time for the bytes spent. Measure the public calls from
z80ctrl and compare complete workloads, linked flash, static SRAM and
peak memory use. Preserve all required features and sequential I/O speed.

## File operation priorities

Rank changes by time saved across a verified workload. Give frequent
operations their full weight. Use mean elapsed time and throughput on
regular firmware for the decision. Use diagnostics to locate the cost.
Keep these workloads separate and work through them in order.

1. **RomWBW disk images.** Measure 512-byte reads and writes by unit
   and block number, including positioning and write sync. Compare
   sequential transfers with repeated directory access on both slices.
2. **Standalone BDOS on FAT.** Time opens, searches, sequential reads
   and writes, and close. Check file contents and the guest FCB after
   transfers. Start with [BDOSTEST](../../guest-tests.md#bdostest--fat-backed-bdos-calls).
3. **CP/NET.** Measure the exported drive separately from the local
   disk image in each [PIP copy](../../hardware-validation.md#time-a-cpm-file-copy).
   Check the complete transfer in both directions after close.
4. **Altair disk operations.** Measure sector selection, byte transfers
   and flushes with the two [SIMH images](../../hardware-validation.md#simh-floppy-disks).
   Reopen the second image and check the copied file.

Use normal execution and byte I/O as regression checks alongside DMA.
Keep the existing debugger checks. Defer debugger tuning until the
file workloads have been addressed.

## Earlier measurements

The stock timings below predate the maps. Use the [current baseline](#current-baseline)
for new work. The measurements explain why the first change targeted
image positioning instead of guest or compiler changes.

### Stock workload timings

Regular firmware `cbeb0bb5e55d` is the original reference for the final
comparison. Use the [current baseline](#current-baseline) for new trials.
Three [smoke tests](avr-compiler-flags.md#local-optimization-of-the-bus-modules) on the
board passed readback and cleanup. The runner recorded PIP times
in `report.json`. For the other commands, subtract the send timestamp
in `events.log` from the timestamp of the next prompt. The [stock samples](disk-io-optimization/stock.csv)
record these intervals in seconds. The numbers
below are mean seconds per command, including guest and UART work.

| Command interval | Slice 0 | Slice 3 |
| --- | ---: | ---: |
| `romwbw` to boot menu | 2.320 | 2.320 |
| Slice selection to first CP/M prompt | 1.590 | 3.026 |
| PIP from K to A | 3.462 | 4.613 |
| PIP from A to K | 2.726 | 2.197 |

BDOSTEST averaged 0.619 s. The Altair PIP copy averaged 3.308 s.
The same Altair command took 4.484 s with dispatch timing enabled.
Use the diagnostic runs to locate costs and regular builds to judge
speedups.

Include startup when comparing map strategies. Run each new image layout
or sequence of repeated copies on the accepted build first.

### Integrated benchmarks

The [timed smoke test](../../hardware-validation.md#time-debugger-operations-and-sequential-records)
now collects 71 rows in one diagnostic build. Three host rehearsals
and three board runs passed with all 12 copies per platform, readback
and cleanup. See the [integrated results](firmware-optimization/integrated-means.csv) for the counts,
ranges and means. Use regular firmware for final speed comparisons.

At `7e0fc5d` with the benchmark changes, diagnostic image `a09707dcb127`
used 95,554 flash bytes (+13,240) and 4,050 static SRAM bytes (+183).
The file test adds a 694-byte stack frame before saved registers and
nested calls. The regular HEX still matched `cbeb0bb5e55d` at 82,314
flash and 3,867 static SRAM bytes (+0 each).

**RomWBW and CP/NET.** Board means below are milliseconds per copy.
The local block totals include positioning and sync. The CP/NET column
counts 130 successful sequential requests on K, excluding open, EOF
and close. Guest execution and other requests also contribute to the
whole copy.

| Slice, copy | Whole copy | Local blocks | Backward seeks | Share of copy | Sync | CP/NET records |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0, K to A | 3,481.5 | 1,281.9 | 104.2 | 3.0% | 301.9 | 180.7 |
| 0, A to K | 2,741.7 | 796.6 | 56.4 | 2.1% | 0.0 | 218.2 |
| 3, K to A | 4,637.9 | 2,938.6 | 2,168.4 | 46.8% | 303.5 | 182.7 |
| 3, A to K | 2,243.3 | 1,068.3 | 813.3 | 36.3% | 0.0 | 232.1 |

Before [fast seek](#evaluate-fatfs-fast-seek), backward seeks on slice 3
were the largest measured opportunity. On slice 0, sync took longer than
all backward seeks combined during K to A.

**Standalone BDOS on FAT.** BDOSTEST averaged 618.3 ms including
guest execution and console output. Each row measures dispatch through
handoff, including failed calls and EOF. The guest makes few sequential
requests. Use a larger sequential transfer before estimating a sustained
rate.

| Operation | Calls | Total ms | ms per call |
| --- | ---: | ---: | ---: |
| Open | 12 | 100.09 | 8.34 |
| Close | 10 | 41.98 | 4.20 |
| Search | 10 | 34.52 | 3.45 |
| Read | 3 | 3.79 | 1.26 |
| Write | 2 | 17.18 | 8.59 |

**Altair floppy.** The first boot through the copy included
68,089 data reads (3,074.6 ms), 552 data writes
(16.7 ms) and 80,143 control or status accesses
(618.8 ms). These are aggregate dispatch times including any
disk work. They do not isolate flush latency. PIP alone averaged
4.484 s. The second boot verified the copy after remount.

**Isolated checks.** Backward seeks over 16 blocks averaged 10.89 and 222.44 ms
on slices 0 and 3. Aligned reads averaged 1.93 ms on both.
The difference between these isolated tests comes from positioning.

### RomWBW host profile

At `7e0fc5d` with the benchmark changes, three temporary host traces
of the smoke test gave identical counts below. Count from the PIP
command through the returning prompt, including loading PIP. Count
completed block requests at DMA handoff and 512-byte sectors at the
host image stream. Mark the interval around `f_lseek` in
[`prepare_block_io`](../../../../firmware/lib/emulation/diskimg.c) to
identify the subset of reads needed for positioning.

| Slice, copy | Block reads | Block writes | Seeks | Sectors read during seeks | Total sectors read |
| --- | ---: | ---: | ---: | ---: | ---: |
| 0, K to A | 240 | 37 | 20 | 92 | 423 |
| 0, A to K | 221 | 0 | 12 | 50 | 319 |
| 3, K to A | 114 | 37 | 12 | 831 | 1,036 |
| 3, A to K | 77 | 0 | 5 | 314 | 451 |

On slice 3, the first copy returned repeatedly to blocks 51,232
and 51,234. Eight backward seeks accounted for 808 of the 831 reads
during seeks. The return copy had three such seeks. On slice 0,
backward seeks took at most five sector reads each. The host image
layout can differ from the SD card. These counts identify where to
measure on hardware. They do not establish the fraction of elapsed
time spent seeking.

All three host traces had the same sequence of block requests.
During K to A on slice 3, PIP read blocks 51,232 through 51,245
six times in full. It wrote block 51,246 four times. The return copy
read the full range once. The [request sequence](disk-io-optimization/block-ranges.csv)
groups consecutive reads or writes into inclusive block ranges.

A cache hit on the first block alone would usually move the backward
seek to the second block. Holding the whole range uncompressed would
require 7,168 bytes before bookkeeping. A write to the adjacent block
can still force a seek. Evaluate changes by the seeks they eliminate
across both reads and writes. Preserve the on-disk layout and work
with fragmented images.

In the same trace, slice 0 read blocks 2,080–2,092 six times during
K to A and wrote block 2,092 four times. Both directions also included
two full reads of 2,080–2,143. Distinguish these local disk requests
from CP/NET record calls when counting repeated directory work.

### Evaluate FatFs fast seek

At `016ca8e`, stock disabled `FF_USE_FASTSEEK`. The option adds a
pointer to every `FIL`. FatFs clears the pointer on open. The
[disk image handler](../../../../firmware/lib/emulation/diskimg.c) supplies a
cluster map in `FIL.cltbl` and calls `f_lseek` with `CREATE_LINKMAP`
on each fixed-size hard disk mount. This walks the cluster chain once.
Ordinary files and floppy images retain normal seeks. Only the
[configuration](../../../../firmware/lib/fatfs/ffconf.h) changed in FatFs.

| Regular build | Flash bytes | Δ | Static SRAM bytes | Δ |
| --- | ---: | ---: | ---: | ---: |
| Stock `cbeb0bb5e55d` | 82,314 | 0 | 3,867 | 0 |
| Option alone `a1d3790a5771` | 83,018 | +704 | 3,911 | +44 |
| Option and maps `93d4c8909706` | 83,126 | +812 | 4,103 | +236 |

Each of eight slots reserves 24 bytes for two extent pairs, the length
and a terminator. With three or more extents, map construction still
walks the chain. The caller detaches the undersized map and uses
ordinary seeks. Other failures abort the mount. The linked `f_lseek`
local frame grew from 6 to 14 bytes. The mount frame stayed at 5 bytes.
These figures exclude saved registers and nested calls. With RomWBW
disabled, both HEX files matched at 80,908 flash and 3,803 static
SRAM bytes.

**Host.** Three traced runs used one extent and read 197 sectors to
build the map per discovery (mean 0.358 ms). The [stock request
counts](#romwbw-host-profile) and seek counts held. The 20, 12, 12
and 5 seeks during the four copies each required zero sector reads.
Stock had read 92, 50, 831 and 314 sectors respectively. Host copy
times showed no clear gain. Three more rehearsals per regular build
repeated both copies on the same mount and verified both returned
files for each slice.

An additional host test interleaved allocations on a FAT12 image.
It wrote and reread six blocks in reverse order across a remount for
one, two and three extents. The first two used maps and the third
fell back. Mock tests covered independent drives, read-only images,
fallback, remount and a map read error.

A FAT32 host test mounted three 51,380,224-byte images at once.
Each used four sectors per cluster. The images had one, two and
three extents respectively. Discovery read 197 sectors per image
to build the maps, including the image that fell back. Reading
blocks 51,232 and 51,230 took two sector reads on each mapped
image and 204 on the third. Writes to three positions in each
image survived rediscovery. An unused image still incurs the
entire scan during discovery.

**Hardware.** Three regular runs per build passed all copies,
readback and cleanup on the prepared card. Times are arithmetic
means in seconds. The prompt and session intervals start with
`romwbw`. They include the runner's 0.2 s menu delay. A session
ends when the second PIP command returns, before deleting the
local copy. PIP timings start when the runner sends Enter.

| Interval | Stock slice 0 | Mapped slice 0 | Stock slice 3 | Mapped slice 3 |
| --- | ---: | ---: | ---: | ---: |
| Boot menu | 2.320 | 2.737 | 2.320 | 2.737 |
| First CP/M prompt | 4.110 | 4.465 | 5.546 | 4.603 |
| K to A | 3.462 | 3.256 | 4.613 | 2.363 |
| A to K | 2.726 | 2.578 | 2.197 | 1.351 |
| Both copies | 6.188 | 5.834 | 6.810 | 3.714 |
| Session | 14.185 | 14.011 | 16.053 | 10.904 |

Slice 3 (CP/M 3) reached the first prompt 0.943 s sooner despite the
menu delay. K to A took 48.8% less time and A to K took 38.5% less.
The session took 32.1% less time. Across three runs, the two copies
together took 3.692–3.745 s with the map and 6.786–6.842 s on stock.

Slice 0 (CP/M 2.2) reached the first prompt 0.354 s later. K to A
took 5.9% less time and A to K took 5.4% less. Together the copies
roughly covered the prompt delay. They took 5.823–5.857 s with the
map and 6.181–6.195 s on stock. Including setup commands, the session
saved 0.174 s (1.2%). The menu interval includes ROM loading and
guest startup, so its change only estimates the extra discovery cost.
BDOSTEST averaged 0.605 s and Altair PIP 3.313 s against 0.619 and
3.308 s. Their ranges overlapped.

**Seek timing.** Three additional board runs of diagnostic image
`b4cdb55b65f7` passed with the same seek counts as stock. On slice 3,
eight backward seeks into A averaged 0.486 ms combined, down from
2,168.4 ms. The three on the return took 0.182 ms, down from
813.3 ms. On slice 0, the corresponding totals dropped from 104.2
to 0.759 ms and from 56.4 to 0.274 ms. The diagnostic image used
96,376 flash and 4,286 static SRAM bytes (+822 and +236 against
stock diagnostics). See the [fast seek samples](disk-io-optimization/fast-seek.csv).

**Decision.** Keep the two-extent map and build it at mount. The
slice 3 gains justify the extra flash and SRAM. Preserve sync after
each block write. The board tests used one prepared image.
[Mapping on first access](#deferred-romwbw-startup-experiment) is deferred.
The original board firmware was restored and all 131,072 flash bytes verified.

### RomWBW block timing

A temporary diagnostic build at `7e0fc5d` used the stock flags and
the [extended record timer](../../hardware-validation.md#time-debugger-operations-and-sequential-records).
After the marker read, the next two carriage returns on ACIA0 start
the PIP copies. The third ends the measurement. Count block requests
through bus handoff. Time forward and backward seeks in `prepare_block_io`
and sync in `diskimg_write_block` within those requests. Print the
totals after leaving the guest.

Three host rehearsals matched the independent request and seek counts.
On slice 3, seeks averaged 2.16 and 0.81 ms per copy, about 62% and
58% of the host time inside block requests. On slice 0, the means
were 0.24 and 0.14 ms, about 9% and 7%. These percentages exclude
guest execution and CP/NET requests.

On the board, the temporary image `e4d6fb0e42d6` used 88,008 flash
bytes (+5,694) and 3,979 static SRAM bytes (+112) against regular
stock. All three runs passed with the same counts as the host, file
readback and cleanup. These are mean milliseconds per copy. Block
reads and writes include the seeks and syncs shown separately.

| Slice, copy | Whole copy | Block reads | Block writes | Backward seeks | Forward seeks | Sync |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0, K to A | 3,483.7 | 851.1 | 430.3 | 104.2 | 89.9 | 302.0 |
| 0, A to K | 2,764.6 | 796.3 | 0 | 56.4 | 86.0 | 0 |
| 3, K to A | 4,646.9 | 2,498.7 | 447.1 | 2,168.6 | 61.2 | 310.9 |
| 3, A to K | 2,212.1 | 1,068.4 | 0 | 813.4 | 29.5 | 0 |

**Before mapping, backward seeks on slice 3 took 271 ms each.** They accounted for
46.7% of the copy into A and 36.8% of the return copy. On slice 0,
they accounted for 3.0% and 2.0%.

Keep per-write sync, error recovery, media changes and shared access
correct. Check the same files after remount. Compare regular firmware
against the [current baseline](#current-baseline).

### Isolated file calls

Three host rehearsals and three board runs of `bench micro` passed
all 36 rows. The temporary image `fcae9d942ebe` used 92,992 flash
bytes (+10,678) and 3,956 static SRAM bytes (+89) against regular
stock. It used a 512-byte local buffer. The stock HEX stayed unchanged.
Each result below is the board mean per call. Timer1 ticks every
3.2 µs for these tests. Times include call and timer overhead.

| FatFs operation | Calls per run | Mean per call |
| --- | ---: | ---: |
| `f_lseek` back 16 blocks to 2,080 / 51,232 | 3 each | 10.894 / 222.424 ms |
| `f_lseek` forward 16 blocks from those positions | 3 each | 0.122 / 0.123 ms |
| `f_read` sequential 512 bytes at those positions | 16 each | 1.928 / 1.931 ms |
| `f_write` aligned 512 bytes | 16 | 1.408 ms |
| `f_sync` after each 512-byte write | 16 | 8.588 ms |
| `f_read` sequential 128 / 137 bytes | 64 / 32 | 0.584 / 0.682 ms |
| `f_write` sequential 128 bytes | 64 | 1.468 ms |
| `f_close` after writing / after read-only open | 1 / 8 | 10.675 / 0.015 ms |
| `f_stat` / read-only `f_open` | 8 each | 7.560 / 7.560 ms |

The seek and 512-byte read tests opened `/ROMWBW/HD0.IMG` read-only.
The other tests used a newly created 8 KiB file in `/TESTS/WORK`,
overwrote existing space, checked both patterns and removed the file.
The 128-byte writes deferred sync until close. Compare all calls
needed to complete a transfer. Directory contents, allocation and
cache state affect these timings. The read-only probe opens the file
without a map. Use [mapped PIP measurements](#evaluate-fatfs-fast-seek)
for the current RomWBW workload.
