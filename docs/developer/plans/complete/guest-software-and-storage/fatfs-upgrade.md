# FatFs upgrade

**Complete · 2026-12-17.** Commit `f115218` moved from FatFs R0.15 patch 1 to
R0.16 patch 2. Regular firmware grew by 134 flash bytes and static SRAM didn't
change. On hardware both RomWBW copy pairs stayed within 0.4% of the earlier
averages.

The [full plan] has the complete import steps and the host timing table.

## Outcome

The reason for the upgrade is the upstream filesystem fixes, not speed. The
second R0.16 patch corrects how FatFs checks the size of a FAT volume, which
matters when SD cards can be swapped.

The [import instructions] give the archive and patch hashes and isolate the
local differences, so the vendored source can be reproduced. The RTC, disk
drivers, wrappers and mocks needed no changes.

### Local changes to carry forward

R0.16 still has the overwrite and sync behavior behind the first two fixes.
Keep each change small enough to review separately at the next upgrade.

| Change | Why, and how to check it |
| --- | --- |
| Clear `FA_MODIFIED` in `f_sync` only after `sync_fs` succeeds (`b178968`) | Otherwise a failed close can't be retried. Fail one write or `CTRL_SYNC` on the host. The first close must return an error, the retry must reach the disk adapter and the data must survive a remount. |
| Reset old timestamps when `FA_CREATE_ALWAYS` replaces a file (`b178968`) | The new file would otherwise keep the old fractional creation time and access date. Seed them with nonzero values and read the directory entry after a remount. |
| Preserve the access date on ordinary writes | This is a z80ctrl policy. Upstream invalidates the date deliberately. |
| `f_getshortname` for open files (`77a77b3`) | Lists mounted image names from the directory entry and the shared window, so no slot needs a filename buffer. |
| Bounded fast seek maps (`a22d0cd`) | See the [fast seek evaluation]. |

The [import instructions] have the current list, including the later `f_getcwd`
buffer fix (`faaa004`).

### Checks for the next upgrade

- **File identity.** Open files are matched by volume and mount ID plus the
  directory entry or a shared nonzero starting cluster. The entry tells empty
  files apart. Confirm that these fields still mean the same thing.
- **`f_utime`.** R0.16 skips the modification time when `fdate` is zero. The
  ZSDOS function 103 hook validates the date first.
- **Configuration.** Revision `80386` keeps the existing settings. exFAT, long
  names and creation times are off. The new path depth limit applies only to
  exFAT.

### Limitations

- Stock firmware disables exFAT, so its access time and retry changes were
  only reviewed in the source.
- The raw directory entries were checked on host images. The card stayed in
  the board.
- Peak stack use wasn't measured. The entry frames of `f_open`, `f_read` and
  `f_lseek` didn't change.

## Original plan

Upgrade the library as a change of its own, separate from further tuning. Start
from `a22d0cd`, which already had the accepted fast seek maps, and compare
builds with identical features, compiler and linker flags. The baseline library
dated from the [November 2023 upgrade].

| Criterion | Result |
| --- | --- |
| Fast seek on for RomWBW and off otherwise, with one and two extents mapped and a fallback on three | Passed on the host |
| Failed close, timestamps, renames, write protection, shared opens and exact CP/NET length after remount | Passed on FAT16 and FAT32 host images with both releases |
| No extra opens, directory reads, metadata lookups or syncs in a 130-record alternating copy | Passed in the CP/M mock |
| Three regular and three diagnostic board runs with verified contents and cleanup | Passed |
| Standalone PIP copy with its FAT timestamp decoded on a PC | Passed on the board in one extra run |
| Flash and static SRAM compared with the same toolchain | Below |

## Linked sizes

These are Rev 6 byte counts against `a22d0cd`.

| Image | Flash before | Flash after | Change | Static SRAM |
| --- | ---: | ---: | ---: | ---: |
| Regular | 83,126 | 83,260 | +134 | 4,103 |
| Diagnostic | 96,376 | 96,510 | +134 | 4,286 |
| Without RomWBW | 80,908 | 81,040 | +132 | 3,803 |

`FATFS`, `FIL`, `DIR`, `FILINFO` and `FFOBJID` stayed at 564, 36, 42, 22 and
14 bytes.

## Hardware timings

Each cell gives mean seconds for R0.15 patch 1 → R0.16 patch 2 over three runs
per build on the same disposable FAT32 card. Boot menu time includes disk
discovery. The prompt and session times start at the monitor's `romwbw`
command. Each `PIP` command copies 130 records between CP/NET drive K and image
drive A.

| Firmware | Slice | Boot menu | CP/M prompt | K to A | A to K | Both copies | Session |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Regular | 0 | 2.737 → 2.736 | 4.465 → 4.464 | 3.256 → 3.240 | 2.578 → 2.573 | 5.834 → 5.813 | 14.011 → 14.003 |
| Regular | 3 | 2.737 → 2.736 | 4.603 → 4.602 | 2.363 → 2.358 | 1.351 → 1.349 | 3.714 → 3.708 | 10.904 → 10.903 |
| Diagnostic | 0 | 2.742 → 2.741 | 4.483 → 4.479 | 3.270 → 3.822 | 2.618 → 2.645 | 5.888 → 6.467 | 14.113 → 14.686 |
| Diagnostic | 3 | 2.741 → 2.740 | 4.628 → 4.627 | 2.390 → 2.389 | 1.412 → 1.370 | 3.802 → 3.759 | 11.053 → 11.011 |

With three runs and one card, treat the regular results as equivalent. The
pair of copies took 0.36% less time on slice 0 and 0.18% less on slice 3.
BDOSTEST went from 0.605 to 0.604 s and the SIMH disk copy from 3.313 to
3.311 s.

**One slow sync skewed the diagnostic result.** The slice 0 pair averaged 9.83%
longer. Its three K to A copies took 4.925, 3.288 and 3.253 s, each with 37
block writes and 37 syncs. Sync alone took 1.914, 0.309 and 0.274 s, against a
previous mean of 0.288. All 71 operation counts matched the baseline. The delay
is in the flush path, but these measurements don't show its cause. The
[compiler flag trials] saw long waits before this upgrade, and the [slice 0
copies] question is still open.

## Host checks

On FAT32, discovery read 197 sectors per image. Two reads with a backward seek
took two sectors with a map and 204 without. Across three traced runs, the 12
RomWBW `PIP` commands issued 147 image seeks and read no sectors inside them.
Host copy pairs were 0.3–3.8% faster with R0.16. Those times include emulation
and host scheduling, so use board runs for performance decisions.

The normal and benchmark integration suites, sanitizers, Windows cross-build
and Doxygen audit passed. The standalone `PIP` rehearsal first failed because
its check expected the simulated RTC's date. The host disk fixture uses a
different fixed date.

## Evidence

- [comparison.csv] has every sample in seconds for `a22d0cd` (stock) and
  `f115218` (candidate). The `host-` groups are rehearsals.
- [standalone.csv] has the extra `PIP` run, with its times, readback hash and
  clocks. The copy took 0.648 s and its FAT time, `2026-12-17 00:24:28`,
  matched the board clock. Use `copy_s` for `PIP` alone.
- Rebuilding `a22d0cd` reproduced the tested HEX byte for byte.

### Board verification

All seven runs passed cleanup. They covered monitor files, Z8CTEST, BDOSTEST,
both CP/NET requesters and a SIMH disk written, unmounted, remounted and read
after a reboot. Both RomWBW slices returned the original 16,640 bytes. The
original firmware was restored and all 131,072 bytes of flash verified.

[comparison.csv]: fatfs-upgrade/comparison.csv
[compiler flag trials]: ../firmware/avr-compiler-flags.md#follow-up-flag-comparison
[fast seek evaluation]: ../firmware/disk-io-optimization.md#evaluate-fatfs-fast-seek
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/guest-software-and-storage/fatfs-upgrade.md
[import instructions]: ../../../../../firmware/lib/fatfs/README.md
[November 2023 upgrade]: https://github.com/jblang/z80ctrl/commit/d693761b1e7465e04c8ac29b955cbd2c149323e3
[slice 0 copies]: ../../loose-ends/romwbw-slice-0-copies.md
[standalone.csv]: fatfs-upgrade/standalone.csv
