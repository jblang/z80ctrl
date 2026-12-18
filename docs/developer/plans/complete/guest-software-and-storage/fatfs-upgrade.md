# FatFs upgrade

**Complete · 2026-12-17.** Upgraded to R0.16 patch 2. Regular firmware
grew by 134 flash bytes with no change in static SRAM. Both RomWBW
copy pairs stayed within 0.4% of the earlier averages on hardware.
See the [outcome](#outcome) and [hardware timings](#hardware-timings).

## Original plan

Upgrade independently of further tuning. Use `a22d0cd` with the
[accepted fast seek maps](../../firmware-optimization/disk-io-optimization.md#evaluate-fatfs-fast-seek)
as the baseline. The regular image uses 83,126 flash bytes and 4,103
static SRAM bytes. Compare identical features, compiler and linker flags.

The baseline uses FatFs R0.15 patch 1 from the [November 28, 2023
upgrade](https://github.com/jblang/z80ctrl/commit/d693761b1e7465e04c8ac29b955cbd2c149323e3).
The proposed update is R0.16 with both upstream patches. The second
patch fixes how FatFs checks the size of a FAT volume, which matters
when you can swap SD cards. Make the library upgrade a change of its
own. [Release notes](https://elm-chan.org/fsw/ff/updates.html) · [Patch instructions](https://elm-chan.org/fsw/ff/patches.html)

## Existing coverage

Suppose a file fails to close and a second try succeeds. The [image
test](../../../../../firmware/test/cpnet_fat_image_test.c) checks that the
second close reaches `CTRL_SYNC`. There's a separate case that writes
a 129-byte file, remounts the image and checks the file and its
modification time. Before upgrading, remount the image in the retry
case too and check the length and contents of the file that failed to
close. Also check the raw directory entries after ordinary writes and
after replacing an existing file.

## Import and integration

1. Record the starting revision, clean Rev 6 build size and host test results. The isolated FatFs fixes in `b178968` measure 87,806 bytes of flash and 3,761 bytes of static SRAM on Rev 6. Rebuild the actual starting revision before the upgrade. Compare the current library against its upstream R0.15 patch 1 source to identify local edits, including configuration and platform glue.
2. Import the corresponding library files from the official archive, retain copyright notices, then apply the two official patches to `ff.c` in order. Keep the upstream import and the project-specific changes separately reviewable. Record archive and patch URLs and SHA-256 digests with the vendored version so the resulting source can be reproduced. [Release archive](https://elm-chan.org/fsw/ff/arc/ff16.zip) · [Official patches](https://elm-chan.org/fsw/ff/patches.html)
3. Start from the R0.16 configuration template and transfer the project's settings. Verify the matching revision IDs in `ff.h` and `ffconf.h`. Keep 512-byte sectors, one volume, CP437 short names, current-directory support, RTC modification times and the shared tiny-mode sector buffer. Leave exFAT, LFN and the new creation-time API disabled in the stock build. Check the changed `f_utime` contract against current callers. [Project configuration](../../../../../firmware/lib/fatfs/ffconf.h) · [Migration notes](https://elm-chan.org/fsw/ff/updates.html)
4. Reconcile upstream disk I/O declarations with the existing SD backend and its ioctl commands. Check `get_fattime`, the AVR wrapper, host mocks, and every caller using FatFs internals. In particular, confirm that the fields used to identify an open file and detect remounts still have the same meaning. Test relative and absolute aliases of one file, including empty files whose first cluster is zero. [Disk adapter](../../../../../firmware/lib/fatfs/diskio.c) · [Wrappers](../../../../../firmware/lib/util/ffwrap.c) · [Native open-file conflicts](../../../../../firmware/lib/emulation/fat.c) · [CP/M cache](../../../../../firmware/lib/emulation/cpmfs.c)

## Local changes to carry forward

| Change | Decision and regression check |
| --- | --- |
| Mounted image filenames | Carry forward the local `f_getshortname` extension. It uses the open file’s directory entry and the shared FatFs window so listings need no per-slot filename buffers. Verify it on read-only and writable handles after unrelated I/O. |
| Retry after a failed flush | In both FAT and exFAT branches of `f_sync`, clear `FA_MODIFIED` only after `sync_fs` succeeds. Inject a single write or `CTRL_SYNC` failure in the host disk adapter. The first sync or close must return an error, a retry on the same handle must actually reach the adapter, and remounting must recover the expected bytes and length. |
| Timestamps on FAT replacement | When `FA_CREATE_ALWAYS` replaces an existing file, clear its old fractional creation time and access date and set normal creation and modification times. Seed the old fields with nonzero values and inspect the directory entry after remount. |
| Access date during ordinary writes | Preserve the access date recorded by a PC when updating a file's size and modification time. This is a z80ctrl policy. Upstream deliberately invalidates the access date. Retain the analogous policy for exFAT source fields, including the access timezone, and exercise the stock FAT path on disk. |

The released R0.16 source still contains the overwrite and sync behavior these changes address. Keep the patches small enough to revisit individually on the next upgrade. [R0.16 overwrite handling](https://github.com/abbrev/fatfs/blob/R0.16/source/ff.c#L3801-L3810) · [R0.16 sync handling](https://github.com/abbrev/fatfs/blob/R0.16/source/ff.c#L4178-L4209)

## Acceptance

- Keep `FF_USE_FASTSEEK` on for RomWBW and off when omitted. Check one
  and two extents, fallback on three, writes across remounts and ordinary
  files without maps. Retain sync after each block write.
- Compare three regular and three diagnostic runs with the corresponding
  [file benchmarks](../../firmware-optimization/disk-io-optimization.md#integrated-benchmarks).
  Include discovery, the first CP/M prompt and both PIP directions
  on both slices. Report means separately for host and hardware.
  Keep startup cost visible and require verified file contents and cleanup.
- Build with `pio run -e rev6` and run `pio run -e host -t check`. Extend the existing image-backed test with the retry and timestamp cases. Exercise normal short-name directory traversal, rename, write protection, shared native/CP/M opens, and exact CP/NET file length after remount. [FAT image test](../../../../../firmware/test/cpnet_fat_image_test.c)
- Compare AVR flash and static SRAM with the starting build using the same toolchain and options. Repeat the 130-record alternating read/write test and check for extra opens, directory reads, metadata lookups or syncs during transfer. Report any size or throughput change separately from the build-option work.
- On a Rev 6 with disposable FAT32 media, verify monitor file access, standalone PIP copy, a network copy through a bundled requester, and a writable disk image across unmount and reboot. Compare source and destination data and check the FAT timestamps on a PC. Record hardware results separately from host results. [Hardware Validation](../../../hardware-validation.md)

## Outcome

Upgraded [R0.15 patch 1](https://elm-chan.org/fsw/ff/arc/ff15.zip)
to R0.16 patch 2. The [import instructions](../../../../../firmware/lib/fatfs/README.md)
give the source hashes and isolate the local differences. Both patches
applied in order. Kept the retry and timestamp fixes from `b178968`, the
open-file short names from `77a77b3` and the bounded maps from `a22d0cd`.

The new configuration uses revision `80386` and keeps the existing feature
settings. Creation time remains disabled and the new path depth limit
applies only to exFAT. R0.16 skips a modification time update when
`fdate` is zero. The ZSDOS function 103 hook validates the date before
[cpmfs_set_mtime](../../../../../firmware/lib/emulation/cpmfs.c) calls `f_utime`.
The disk commands used by FatFs still match the SD adapter. No changes
were needed to the RTC, disk drivers, wrappers or mocks. File identity
still uses the volume and mount ID plus the directory entry or a shared
nonzero starting cluster. The entry distinguishes empty files.

### Linked sizes

These are Rev 6 byte counts against the mapped build at `a22d0cd` with
the same toolchain and options for each pair.

| Image | Flash before | Flash after | Change | Static SRAM before | Static SRAM after | Change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Regular | 83,126 | 83,260 | +134 | 4,103 | 4,103 | +0 |
| Diagnostic | 96,376 | 96,510 | +134 | 4,286 | 4,286 | +0 |
| Without RomWBW | 80,908 | 81,040 | +132 | 3,803 | 3,803 | +0 |

The AVR sizes of `FATFS`, `FIL`, `DIR`, `FILINFO` and `FFOBJID` stayed at
564, 36, 42, 22 and 14 bytes respectively. Entry frames for `f_open`,
`f_read` and `f_lseek` were unchanged. Peak stack use was not measured.

### Host checks

The expanded image test passed on FAT16 and FAT32 with both releases.
Two failed flushes reached `CTRL_SYNC`. The next close retried the
flush and both distinct 128-byte records survived remount. The test
also checked raw directory dates on update and replacement, open image
names after other I/O displaced the window, alias conflicts and the
129-byte CP/NET file after remount. The 130-record alternating transfer
added no opens, directory reads, metadata lookups or syncs to the warm
pair in the CP/M mock.

The normal and benchmark integration suites, host checks, sanitizers,
Windows cross-build and Doxygen audit passed. A separate standalone PIP
rehearsal passed after correcting the check to use the host disk fixture's
fixed date. Its simulated RTC has a different date.

Host probes confirmed the one- and two-extent maps and three-extent
fallback on disposable FAT12 and FAT32 images. On FAT32, discovery read
197 sectors per image. Two reads with a backward seek needed two sectors
with a map and 204 without one. Writes survived rediscovery. Across three
traced runs the 12 RomWBW PIP commands issued 147 image seeks with no
sector reads inside those seeks.

### Measuring file operations

Each cell gives mean seconds for R0.15 patch 1 → R0.16 patch 2 across
three runs per build. Both versions used the same fast seek settings.
The board baseline comes from the accepted map trials. Rebuilding
`a22d0cd` reproduced the tested regular HEX byte for byte.

Time to the boot menu includes disk discovery. Time to the first CP/M
prompt and the complete session both start at the monitor's `romwbw`
command. The session ends when the second copy returns. Each PIP command
copies 130 records between CP/NET drive K and image drive A. Copy times
exclude starting the requester. Host times include emulation and host
scheduling. Use regular board runs for performance decisions.

### Host timings

| Firmware | Slice | Boot menu | CP/M prompt | K to A | A to K | Both copies | Session |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Regular | 0 | 0.104 → 0.102 | 0.887 → 0.883 | 1.195 → 1.178 | 0.971 → 0.955 | 2.166 → 2.133 | 3.981 → 3.933 |
| Regular | 3 | 0.103 → 0.103 | 0.981 → 0.981 | 0.882 → 0.874 | 0.464 → 0.468 | 1.346 → 1.342 | 2.879 → 2.867 |
| Diagnostic | 0 | 0.113 → 0.101 | 0.914 → 0.882 | 1.216 → 1.170 | 0.987 → 0.950 | 2.203 → 2.120 | 4.071 → 3.920 |
| Diagnostic | 3 | 0.104 → 0.101 | 0.997 → 0.974 | 0.906 → 0.876 | 0.476 → 0.459 | 1.382 → 1.335 | 2.938 → 2.854 |

### Hardware timings

| Firmware | Slice | Boot menu | CP/M prompt | K to A | A to K | Both copies | Session |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Regular | 0 | 2.737 → 2.736 | 4.465 → 4.464 | 3.256 → 3.240 | 2.578 → 2.573 | 5.834 → 5.813 | 14.011 → 14.003 |
| Regular | 3 | 2.737 → 2.736 | 4.603 → 4.602 | 2.363 → 2.358 | 1.351 → 1.349 | 3.714 → 3.708 | 10.904 → 10.903 |
| Diagnostic | 0 | 2.742 → 2.741 | 4.483 → 4.479 | 3.270 → 3.822 | 2.618 → 2.645 | 5.888 → 6.467 | 14.113 → 14.686 |
| Diagnostic | 3 | 2.741 → 2.740 | 4.628 → 4.627 | 2.390 → 2.389 | 1.412 → 1.370 | 3.802 → 3.759 | 11.053 → 11.011 |

On regular firmware, the pair of copies took 0.36% less time on slice 0
and 0.18% less on slice 3. Individual directions differed by at most
0.51%. The first CP/M prompt moved by less than a millisecond on average.
BDOSTEST went from 0.605 to 0.604 seconds and the SIMH disk copy from
3.313 to 3.311 seconds. With three runs and one card, treat these
differences as equivalent performance. The reason to take the upgrade
is the upstream filesystem fixes.

The diagnostic slice 0 pair took 9.83% longer on average. The three K to A
copies took 4.925, 3.288 and 3.253 seconds. Each made 37 block writes
and 37 sync calls. Sync alone took 1.914, 0.309 and 0.274 seconds
respectively, compared with a previous mean of 0.288 seconds. Sync time
is included in write time. All 71 diagnostic operation counts matched the
baseline. Kept the slow sample in the mean. The measurements locate the
delay in the flush path but cannot establish its cause. Earlier tests also
saw [long waits](../../firmware-optimization/avr-compiler-flags.md#follow-up-flag-comparison)
before this upgrade.

### Board verification

The regular and diagnostic runs used the same disposable FAT32 card.
They checked monitor files, Z8CTEST, BDOSTEST and both bundled CP/NET
requesters. The SIMH test wrote `CHECK.TXT` to `SECOND.DSK`, unmounted
both disks, mounted the second disk again, rebooted CP/M and compared
the text with the source. Both RomWBW slices returned the original
16,640 bytes to the PC.

One extra regular run copied `PIP.COM` from slice 0 via CP/NET and ran
`pip.com PIPCOPY.BIN=DATA.BIN[O]` under standalone BDOS. The copy took
0.648 seconds in this single check, excluded from the means. ZMODEM
readback matched the source byte for byte. The PC decoded the modification
date and time returned by `FAT_CMD_STAT` as `2026-12-17 00:24:28`. This
matched the board clock and was within two seconds of the PC clock.
The card stayed in the board. The raw directory checks used host images.
Stock firmware disables exFAT, so its preserved access time and retry
handling had source review only.

All seven board runs passed cleanup. Restored the original firmware
and verified all 131,072 bytes of flash against the backup.
The [optimization plan](../../firmware-optimization/firmware-optimization.md#supporting-evidence)
continues from this version. The [comparison samples](fatfs-upgrade/comparison.csv)
give seconds per workload for the mapped R0.15 patch 1 control
(`a22d0cd`) and R0.16 patch 2 candidate (`f115218`). The last two
groups are host rehearsals. The [standalone checks](fatfs-upgrade/standalone.csv)
include the PIP command and prompt times, readback hash and clocks.
The whole check includes verification. Use `copy_s` for PIP alone.
