# FatFs upgrade

z80ctrl still uses FatFs R0.15 patch 1 from the [November 28, 2023
upgrade](https://github.com/jblang/z80ctrl/commit/d693761b1e7465e04c8ac29b955cbd2c149323e3).
The proposed update is R0.16 with both upstream patches. The second
patch fixes how FatFs checks the size of a FAT volume, which matters
when you can swap SD cards. Make the library upgrade a change of its
own. [Release notes](https://elm-chan.org/fsw/ff/updates.html) · [Patch instructions](https://elm-chan.org/fsw/ff/patches.html)

## Existing coverage

Suppose a file fails to close and a second try succeeds. The [image
test](../../../firmware/test/cpnet_fat_image_test.c) checks that the
second close reaches `CTRL_SYNC`. There's a separate case that writes
a 129-byte file, remounts the image and checks the file and its
modification time. Before upgrading, remount the image in the retry
case too and check the length and contents of the file that failed to
close. Also check the raw directory entries after ordinary writes and
after replacing an existing file.

## Import and integration

1. Record the starting revision, clean Rev 6 build size and host test results. The isolated FatFs fixes in `b178968` measure 87,806 bytes of flash and 3,761 bytes of static SRAM on Rev 6. Rebuild the actual starting revision before the upgrade. Compare the current library against its upstream R0.15 patch 1 source to identify local edits, including configuration and platform glue.
2. Import the corresponding library files from the official archive, retain copyright notices, then apply the two official patches to `ff.c` in order. Keep the upstream import and the project-specific changes separately reviewable. Record archive and patch URLs and SHA-256 digests with the vendored version so the resulting source can be reproduced. [Release archive](https://elm-chan.org/fsw/ff/arc/ff16.zip) · [Official patches](https://elm-chan.org/fsw/ff/patches.html)
3. Start from the R0.16 configuration template and transfer the project's settings. Verify the matching revision IDs in `ff.h` and `ffconf.h`. Keep 512-byte sectors, one volume, CP437 short names, current-directory support, RTC modification times and the shared tiny-mode sector buffer. Leave exFAT, LFN and the new creation-time API disabled in the stock build. Check the changed `f_utime` contract against current callers. [Project configuration](../../../firmware/lib/fatfs/ffconf.h) · [Migration notes](https://elm-chan.org/fsw/ff/updates.html)
4. Reconcile upstream disk I/O declarations with the existing SD backend and its ioctl commands. Check `get_fattime`, the AVR wrapper, host mocks, and every caller using FatFs internals. In particular, confirm that the fields used to identify an open file and detect remounts still have the same meaning. Test relative and absolute aliases of one file, including empty files whose first cluster is zero. [Disk adapter](../../../firmware/lib/fatfs/diskio.c) · [Wrappers](../../../firmware/lib/util/ffwrap.c) · [Native open-file conflicts](../../../firmware/lib/emulation/fat.c) · [CP/M cache](../../../firmware/lib/emulation/cpmfs.c)

## Local changes to carry forward

| Change | Decision and regression check |
| --- | --- |
| Mounted image filenames | Carry forward the local `f_getshortname` extension. It uses the open file’s directory entry and the shared FatFs window so listings need no per-slot filename buffers. Verify it on read-only and writable handles after unrelated I/O. |
| Retry after a failed flush | In both FAT and exFAT branches of `f_sync`, clear `FA_MODIFIED` only after `sync_fs` succeeds. Inject a single write or `CTRL_SYNC` failure in the host disk adapter. The first sync or close must return an error, a retry on the same handle must actually reach the adapter, and remounting must recover the expected bytes and length. |
| Timestamps on FAT replacement | When `FA_CREATE_ALWAYS` replaces an existing file, clear its old fractional creation time and access date and set normal creation and modification times. Seed the old fields with nonzero values and inspect the directory entry after remount. |
| Access date during ordinary writes | Preserve the access date recorded by a PC when updating a file's size and modification time. This is a z80ctrl policy. Upstream deliberately invalidates the access date. Retain the analogous policy for exFAT source fields, including the access timezone, and exercise the stock FAT path on disk. |

The released R0.16 source still contains the overwrite and sync behavior these changes address. Keep the patches small enough to revisit individually on the next upgrade. [R0.16 overwrite handling](https://github.com/abbrev/fatfs/blob/R0.16/source/ff.c#L3801-L3810) · [R0.16 sync handling](https://github.com/abbrev/fatfs/blob/R0.16/source/ff.c#L4178-L4209)

## Acceptance

- Build with `pio run -e rev6` and run `pio run -e host -t check`. Extend the existing image-backed test with the retry and timestamp cases. Exercise normal short-name directory traversal, rename, write protection, shared native/CP/M opens, and exact CP/NET file length after remount. [FAT image test](../../../firmware/test/cpnet_fat_image_test.c)
- Compare AVR flash and static SRAM with the starting build using the same toolchain and options. Repeat the 130-record alternating read/write test and check for extra opens, directory reads, metadata lookups or syncs during transfer. Report any size or throughput change separately from the build-option work.
- On a Rev 6 with disposable FAT32 media, verify monitor file access, standalone PIP copy, a network copy through a bundled requester, and a writable disk image across unmount and reboot. Compare source and destination data and check the FAT timestamps on a PC. Record hardware results separately from host results. [Hardware Validation](../hardware-validation.md)
