# Guest files and disk discovery

**Complete · 2026-12-17.** An editor's save and rename, the CP/M 2.2 CP/NET
status display and a renamed read-only disk image all worked on Rev 6 at
`6f6b567`.

These checks were left over from the [guest service board tests]. The [full
plan] has the exact files and commands.

## Outcome

| Check | Result |
| --- | --- |
| Edit a file in `ED`, save it over the original and rename it | `EDITED.TXT` kept its new second line after a reset. The ZMODEM readback matched, padded with 1Ah to 128 bytes. |
| Run `CPNETSTS` under CP/M 2.2 with K: mapped to export C | Requester FEh reported network status 10h and K: as the only remote drive. |
| Make `HD7.IMG` read-only and rename it to `HD5.IMG` | Slot 7 was read-only before the rename. Afterward slot 5 was read-only and slot 7 empty. |

### Deviations

The plan called for a cold restart and for checking and renaming the files on a
computer. The checks used an AVR reset over DTR instead, which initializes the
card and mounts FatFs again but doesn't remove power. `STAT` set the read-only
attribute, the monitor's `ren` renamed the image and ZMODEM returned the
edited file. No computer read the card's FAT directory.

## Original plan

- **Editor.** The monitor's rename test and BDOSTEST don't exercise the
  temporary files an editor uses to save.
- **`CPNETSTS`.** The earlier check used CP/M 3. This one extracted the program
  from `CPN12Z8C.LBR` in user 4 on slice 0.
- **Renamed image.** Slots follow the digit in the filename. The [DMA mock
  test] already covered a slot change on the host.

## How it was run

The board used the prepared card (marker `REV6 E94E-A264 11f053528bf1`) over
UART0 at 115200 baud.

1. `ED.COM` came from RomWBW's `d_cpm22` files. It ran under standalone ZSDOS
   and left `EDITME.TXT` and `EDITME.BAK` on exit.
2. `NULU` extracted `CPNETSTS.COM`. `CPNETLDR` and `NETWORK K:=C:[0]` ran with
   `/TESTS/WORK` shared as C.
3. `HD7.IMG` was a copy of the 1 KB `/TESTS/BLKTEST.IMG`, so this tested
   discovery and protection but not booting from slot 5.

All test files, mounts and exports were removed afterward.

[DMA mock test]: ../../../../../firmware/test/dma_mock_test.c
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/guest-software-and-storage/guest-files-and-disk-discovery.md
[guest service board tests]: ../builds-tests-and-documentation/guest-service-board-tests.md#hardware-run-on-2026-12-11
