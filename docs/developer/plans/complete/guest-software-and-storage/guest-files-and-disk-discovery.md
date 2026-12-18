# Guest files and disk discovery

**Complete · 2026-12-17.** Verified all three checks on Rev 6 at checkout
`6f6b567` (card profile `E94E-A264`, marker `REV6 E94E-A264 11f053528bf1`).

## Original plan

The [smoke test card](../../../hardware-validation.md#test-files) carries a
smaller set of programs. Record both firmware and guest revisions, the card
image and the UART log.

- **Editor save and rename.** Open an existing scratch file in a
  [standalone CP/M editor](../../../../guides/cpm-on-fat.md#program-compatibility).
  Change a line, save over the file, rename it and exit to the monitor.
  After a cold restart, check the new name and edited contents. Remount
  the card on the computer and verify them again. The monitor's rename
  test and BDOSTEST don't exercise an editor's temporary file sequence.
- **CP/M 2.2 status display (low priority).** Extract `CPNETSTS.COM`
  from the [user 4 library](../../../romwbw-port.md#cpnet-client-archives)
  `CPN12Z8C.LBR` into user 0 on slice 0.
  [Map K to export C](../../../../guides/romwbw.md#start-cpnet-and-map-the-drive)
  and check that CPNETSTS shows K as the sole remote drive. The
  [earlier status check](../builds-tests-and-documentation/guest-service-board-tests.md#hardware-run-on-2026-12-11)
  used CP/M 3.
- **Offline image rename (low priority).** With only `HD0.IMG` and a
  read-only `HD7.IMG` in the
  [numbered slots](../../../../reference/monitor-commands.md#romwbw-disk-images),
  confirm slot 7 is read-only. Unmount the images and power down. On the
  computer, rename `HD7.IMG` to `HD5.IMG`, preserving the FAT read-only
  attribute. On the next cold boot, start RomWBW and check that slot 5
  is read-only and slot 7 is empty. The
  [DMA mock](../../../../../firmware/test/dma_mock_test.c) already tests the
  slot change.

## Outcome

All three checks passed on the prepared Rev 6 disposable card over `/dev/ttyUSB0`
at 115200 baud:

- **Editor save and rename (deviation: DTR reset and ZMODEM readback):**
  Uploaded `ED.COM` (from `guest/RomWBW/Source/Images/d_cpm22/u0/ED.COM`)
  and `EDITME.TXT` (`Line one\r\nLine two\r\nLine three\r\n`) to
  `/TESTS/WORK`. Launched `ed EDITME.TXT` under standalone ZSDOS, replaced
  line 2 with `Line two edited`, and exited with `E` (leaving `EDITME.TXT`
  and `EDITME.BAK`). Renamed `EDITME.TXT` to `EDITED.TXT` with `ren`,
  removed `EDITME.BAK` and `ED.COM`, and triggered an AVR DTR reset
  (fresh SD initialization and FatFs mount). `type EDITED.TXT` and
  ZMODEM readback (`rz`) confirmed `Line one\r\nLine two edited\r\nLine three\r\n`
  before `0x1A` EOF (128 bytes total). Removed `EDITED.TXT` afterward.
- **CP/M 2.2 status display:** Booted `/ROMWBW/HD0.IMG` slice 0
  (`CP/M-80 v2.2`), extracted `CPNETSTS.COM` from `A4:CPN12Z8C.LBR` into
  `A0:` with `NULU`, ran `CPNETLDR` and `NETWORK K:=C:[0]` (with
  `/TESTS/WORK` shared as `C`), and ran `CPNETSTS`. It reported
  `Requester ID = FEH`, `Network Status Byte = 10H`, and
  `Drive K: = Drive C: on Network Server ID = 00H` as the sole remote
  drive (A–J, L–P, Console and List all `LOCAL`). Erased `A:CPNETSTS.COM`,
  unmounted `0` and unshared `C`.
- **Read-only slot rename (deviation: on-board `STAT` + `ren` and DTR reset):**
  Copied `/TESTS/BLKTEST.IMG` to `/ROMWBW/HD7.IMG`, uploaded `STAT.COM`
  and set `HD7.IMG` read-only with `stat HD7.IMG $R/O`. `romwbw` listed
  `Z8CDSK0:` (`49MB`) and `Z8CDSK7:` (`1KB RO`), and `mount` showed
  `A: HD0.IMG (R/W)` and `H: HD7.IMG (R/O)`. Unmounted both slots,
  renamed `HD7.IMG` to `HD5.IMG` with `ren` (preserving `AM_RDO`), and
  triggered an AVR DTR reset. `romwbw` listed `Z8CDSK0:` and `Z8CDSK5:`
  (`1KB RO`) with `Z8CDSK7:` absent, and `mount` showed `A: HD0.IMG (R/W)`
  and `F: HD5.IMG (R/O)`. Cleared `AM_RDO` with `stat HD5.IMG $R/W`,
  removed `HD5.IMG` and `STAT.COM`, and verified clean `/ROMWBW`,
  `/TESTS/WORK`, `mount` and `share`.

**Deviation note:** instead of pulling the card to power-cycle and inspect or
rename files with the Linux host FAT32 driver, both persistence checks used an
AVR DTR soft reset (which re-initializes the SD card and FatFs mount),
on-board `STAT`/`ren` and ZMODEM readback.
