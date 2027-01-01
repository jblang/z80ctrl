# Monitor enhancements

**Open · 2027-01-01.** No implementation started; created to track monitor
command enhancements that replace CP/M utilities excluded from the
[SD card software distribution].

**Next.** Record the Rev 6 flash and static SRAM baseline, then settle command
syntax, option flags, and feature-flag gating for long `dir`, FAT attribute
editing, and `copy` timestamp/verify options before implementing.

## Original plan

Starting from `a8ca0ac`, add monitor equivalents for three RomWBW `/TOOLS/`
utilities (`ZXD.COM`, `FILEATTR.COM`, and `COPY.COM` plus their `.CFG` files)
excluded during Phase 1 curation of the [SD card software distribution].
Keeping these capabilities in the monitor leaves `/TOOLS/` lean and avoids
redundant `.COM` wrappers.

**Observable result.** Users can inspect FAT file sizes, modification
timestamps, and attributes directly from the monitor, view and change FAT
attributes without a CP/M utility, and preserve timestamps or verify copies
with monitor `copy`/`cp`, all within Rev 6 flash and SRAM budgets.

**Scope.**

- **In scope:** Long-format `dir` (`cli_dir`), a FAT file attribute command
  using FatFs `f_chmod`, timestamp preservation and optional read-back verify
  in `copy`/`cp` (`cli_copy` / `f_copy`), host unit and integration tests,
  Rev 6 flash and SRAM measurements, and monitor documentation updates
  ([monitor-commands.md] and [monitor.md]).
- **Out of scope:** Heavier search, diff, and reporting utilities (`FIND`,
  `COMPARE`, `DF`, `TREE`, `HEXDUMP`), which remain candidates for native Z80
  `.PRG` utilities under Phase 3 of the [SD card software distribution] so
  the monitor stays tight in AVR flash; CP/M `PIP` text-filter pipelines
  (`[T8]`/`[U]`/`[Z]`, `RDR:`/`PUN:`/`LST:`).

## Planned enhancements

| Enhancement | Replaces | Current code |
| --- | --- | --- |
| Long-format `dir` | `ZXD.COM` + `ZXD.CFG` | `cli_dir()` in [file.c] prints wide `%-13s` names for both `dir` and `ls`. |
| FAT attribute command | `FILEATTR.COM` + `FA16.CFG` | `FF_USE_CHMOD` is `1` in [ffconf.h]; `fat_guard_mutation()` in [ffwrap.c] protects active mounts and shares. |
| `copy`/`cp` timestamps & verify | `COPY.COM` + `COPY.CFG` | `f_copy()` in [ffwrap.c] copies in `FF_MAX_SS` chunks without copying `fdate`/`ftime` or verifying written bytes. |

### Long-format `dir`

- **Current state:** [cli_commands.h] already describes `dir` as
  `"shows directory listing in long format"` and `ls` as
  `"shows directory listing in wide format"`, but both dispatch to `cli_dir()`
  in [file.c], which currently prints only wide `%-13s` names.
- **Target:** Keep `ls` wide and implement long format in `dir` showing file
  size, FAT modification date and time (`FILINFO.fdate` / `FILINFO.ftime`), and
  attributes (`R`/`H`/`S`/`A` or `<DIR>`).
- **Decisions to settle:** Exact column layout for 80-column terminals, byte
  and item summary line, handling of zero or unset timestamps when no RTC is
  present, and whether `dir` keeps wildcard and path handling identical to
  `ls`.

### FAT file attribute command

- **Current state:** `FF_USE_CHMOD` is already `1` in [ffconf.h] (so `f_chmod`
  and `f_utime` are already enabled in FatFs), and `fat_guard_mutation()` in
  [ffwrap.c] guards active mounts and shares.
- **Target:** Add a compact monitor command (candidate names: `attrib` or
  `chmod`) to display and modify FAT attributes (`R/O`, `SYS`, `HID`, `ARC` —
  `AM_RDO`, `AM_SYS`, `AM_HID`, `AM_ARC`).
- **Decisions to settle:** Command name and flag syntax (for example
  `+r -r +s +h +a`), wildcard support via `ffw_iterate()`, interaction with
  `fat_guard_mutation()`, and whether the command stays always-on or sits
  behind a feature flag.

### `copy` / `cp` timestamp preservation and verify

- **Current state:** `cli_copy()` in [file.c] calls
  `ffw_iterate(ffw_copy, ...)` which invokes `f_copy()` in [ffwrap.c]. It
  copies in `FF_MAX_SS` chunks using `FA_CREATE_NEW` without copying
  `fdate`/`ftime` or verifying written data.
- **Target:** Preserve source FAT modification timestamps on copy (`f_stat`
  plus `f_utime`, respecting `FF_FS_NORTC` and missing timestamps) and
  evaluate an optional read-back verify flag.
- **Decisions to settle:** Whether timestamp preservation is unconditional or
  opt-in, option syntax (`-v` / `/v` or similar consistent with monitor CLI
  conventions), error reporting and partial-file cleanup on verify failure,
  and stack/SRAM impact (avoiding extra 512-byte stack buffers on AVR).

## Milestones and acceptance checks

1. **Baseline and CLI design:** Record the Rev 6 flash and static SRAM
   baseline following [measuring-performance.md], and agree on command names,
   flags, and output formats.
2. **Implement long-format `dir`:** `dir` prints size, timestamp, and
   attributes while `ls` stays wide. Host integration tests verify output,
   wildcards, `Ctrl+C` cancellation, and empty or missing paths.
3. **Implement FAT attribute command:** Display and toggle `R/O`, `SYS`,
   `HID`, and `ARC` attributes. Host tests verify read-only protection and
   `fat_guard_mutation()` behavior.
4. **Enhance `copy`/`cp`:** Preserve FAT timestamps and (if adopted) support
   verify mode without regressing sequential disk I/O speed or adding unsafe
   AVR stack usage. Verify with host tests.
5. **Size, build, and board verification:** Record Rev 6 flash and SRAM
   deltas, run `python3 -B docs/review.py check` and
   `python3 -B docs/check_links.py`, and spot-check on Rev 6 with a
   disposable SD card.

## Finished when

- All agreed enhancements are implemented, documented in [monitor-commands.md]
  and [monitor.md], and covered by host integration tests.
- Rev 6 flash and static SRAM deltas are recorded and sequential record I/O
  speed is preserved.
- Automated checks (`docs/review.py check`, `docs/check_links.py`) and Rev 6
  disposable-card spot-checks pass.

## Related work

- [SD card software distribution] — tracks the curated `/TOOLS/` set and
  excluded utilities replaced here.
- [CP/M FAT directory enhancements] — covers FAT modification timestamps and
  standalone `zsdos.bin` behavior.

[cli_commands.h]: ../../../../firmware/src/cli_commands.h
[file.c]: ../../../../firmware/src/file.c
[ffwrap.c]: ../../../../firmware/lib/util/ffwrap.c
[ffconf.h]: ../../../../firmware/lib/fatfs/ffconf.h
[measuring-performance.md]: ../../measuring-performance.md
[monitor-commands.md]: ../../../reference/monitor-commands.md
[monitor.md]: ../../../guides/monitor.md
[SD card software distribution]: ../guest-software-and-storage/sd-card-distribution.md
[CP/M FAT directory enhancements]: ../complete/guest-software-and-storage/zsdos-cpnet-fat.md
