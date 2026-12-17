# Guest service board tests

## Where to resume

On [December 11](#hardware-run-on-2026-12-11), both RomWBW slices
copied 130 records with PIP and passed the warm boot checks using
the shared BDOS service at `f37047b`. Banked CP/M 3 needed the
replacement disk before it could map the drive. The occasional silent
hang on relaunch turned out to be a separate problem with the
[first opcode fetch](complete/romwbw-boot-hang.md#first-opcode-fetch).

The December 12 Rev 6 logs record 11 native, 13 BDOS and eight floppy
passes, CPNTEST success, two ACIA passes and a loopback skip. Both slices
read a network file and the clock. These local logs
(`guest/build/rev6-hardware-nhNiGY/session.log` and `final-run.log`)
predate the selector changes in `828a0df`. They do not establish the
behavior of the current IOX hardware interface.

At `828a0df`, the staged card passed `integration-all` on the host.
The [published RomWBW commit](https://github.com/jblang/RomWBW/commit/c58179c357aa2ac28471c0d1de763cabd63b2d17)
matched the pin and the card manifest. The ROM, disk, runtime, ZSDOS
source and license matched the local build inputs or outputs. Both
installed requesters matched their builds and user 4 archives. A fresh
recursive checkout and extracted release ZIP still need verification.

On December 16 the [GREET debugger check](complete/interactive-host-console-and-debugger.md#rev-6-serial-tests)
passed on Rev 6 with HALT enabled. The silent breakpoint at 1000h,
watched step to 1003h and single greeting on resume all matched the
[walkthrough](../../guides/monitor.md#debugging).

Use the checklist below for a fresh stock run. Its boxes describe that
run only. Prioritize these gaps in the earlier evidence.

- Save and rename an edited file, then verify it after remount. Time
  standalone sequential reads and the alternating copy through close.
  Repeat both PIP directions with the same card and clock for a comparison
  with the packet build (`65cdd93`, RomWBW `db674da`). Use separate
  matching card contents for each build.
- Check CPNETSTS on CP/M 2.2 and the offline HD7 to HD5 rename. Check
  wired UART1 loopback and the TMS9918A font when equipped.
- Use the stock timings for the [reduced-build comparison](#compare-stock-and-reduced-builds-on-rev-6).
  Keep a record of the [guest release checks](../ci-and-releases.md#verify-a-guest-release)
  with the tested revisions.

Defer the [IOX hardware checks](iox-interface.md) until the expander is available.

Record the date, both commit IDs, board and mapper, RTC, video and UART1
setup, card, clock divider and serial log for each run.

## Hardware run on 2026-12-11

The stock Rev 6 build at `f37047b` used 88,834 bytes of flash and 3,934
bytes of static SRAM. AVRDUDE verified the flash by readback. The board ran
at 10 MHz (`clkdiv=2`) with RomWBW `4ac3cc1`. The populated SD card used
`/GSVTEST` for the suites and a manual slot 0 mount of
`/ROMWBW/GSVTEST.IMG` with `/ROMWBW/GSVTEST.ROM`. Slot 7 contained the
read-only test image. The original ROM and disk were preserved.

| Check | Observed result |
| --- | --- |
| RAM and native guest | The boundary readback was `55 AA AA AA AA AA 66`. All 15 native DMA checks passed. |
| Guest suites | CPMTEST launched. BDOSTEST passed 13 checks, CPNTEST printed `CPNTEST PASS` and DSKTEST passed eight checks. ACIATEST passed nine checks and skipped the wired receive-flush check in its default mode. |
| Standalone applications | MBASIC wrote the requested line as user 3. Native CAT displayed it as user 0 and also displayed record padding after the CP/M end-of-text byte. COPY verified the 130-record file. ZXD showed the preserved June 12, 2024 date and the extracted archive member's October 8, 1989 date. |
| Runtime and paths | A file path was rejected as an export and the previous export survived. An invalid directory-local runtime was rejected. Moving it aside let CPMTEST launch with the root runtime. GREET then ran. |
| RomWBW 2.2 | FATDRV mapped K:, accepted the repeated mapping and rejected both an occupied letter and an absent export. The 130-record PIP copy took about 5.1 seconds from K: to A: and 2.7 seconds back to K:. Warm boot retained access. RDATE and WDATE agreed to one second. |
| Banked CP/M 3 | Slice 3 booted and RDATE worked. On two boots, including after an AVR reset, the packaged FATDRV reported `Drive letter already assigned` for K:. DIR and TYPE reported `Invalid Drive`. The original packaged mapper failed this check. |
| AltairZ80 image | The disposable system disk booted. A copy of STAT ran after unmount and reboot. The truncated disk returned to the monitor. Missing and 255-byte bootstraps produced diagnostics. The restored bootstrap booted CP/M. |
| Monitor and peripherals | Intel HEX loaded at 0100h and read back as `11 22 33 44`. GREET disassembled and ran. The first debugger attempt produced no breakpoint/watch messages. This board has no TMS9918A fitted. |

**CP/M 3 diagnosis.** After FATDRV loaded NDOS3, the stock
`NETWORK K:=C:[0]` utility mapped the same letter to the same export.
CPNETSTS showed one remote assignment. TYPE read the file and the mapping
survived Ctrl+C. The CP/M 3 BIOS table has a DPH pointer for every drive
letter. An unassigned RomWBW unit has value FFh in the two bytes immediately
before its DPH (unit, slice). The removed FATDRV treated a nonzero DPH pointer
as an occupied drive. This explains the false rejection. The stock NETWORK
path took about 6.2 seconds to copy the extent to A: and 2.1 seconds to
copy it back to K:. [Original mapper](https://github.com/jblang/RomWBW/blob/4ac3cc131f08d57a5c80c020a02b6eab0b804abf/Source/CPNET/z80ctrl/fatdrv.asm) ·
[BIOS drive table](https://github.com/jblang/RomWBW/blob/4ac3cc131f08d57a5c80c020a02b6eab0b804abf/Source/CPM3/drvtbl.z80) ·
[RomWBW unit fields](https://github.com/jblang/RomWBW/blob/4ac3cc131f08d57a5c80c020a02b6eab0b804abf/Source/CPM3/diskio.z80)

**Media and restart checks.** A manual writable mount in slot 7 survived
RomWBW startup. After unmounting it and starting RomWBW again, the
read-only HD7 image returned. PIP on CP/M 2.2 could read the read-only
export. Its attempted write reported an NDOS error and left no destination.
Restoring write access let PIP create a fresh file. One direct RomWBW
relaunch after leaving banked CP/M 3 produced no boot prompt within
45 seconds. Ctrl+Y returned to the monitor and an AVR reset allowed a
fresh boot. The first HBIOS banner also had missing characters and a zero
calendar date. Later boots printed a complete banner and the correct date.

**Serial verification.** After an AVR reset, host readback gave identical
SHA-256 hashes for the 16,640-byte original, BACK22.BIN, BACK3.BIN and
DATED.BIN (`411fba6808165b1e25d241118ae9cc55a4fe940a6057c0f120203e8023911fbf`).
The restored 337,568-byte floppy and 256-byte AltairZ80 bootstrap matched their
host originals. TAIL.BIN was 256 bytes and its first 129 bytes matched
SHORT.BIN. A separate 33,792-byte XMODEM upload using 128-byte packets
and subsequent download matched byte for byte. TD advanced the RTC by two
minutes, the monitor read the new time, and the original board time was
restored and verified.

**Hardware scope.** The powered RTC advanced and passed the guest set,
monitor readback and restore checks. Battery retention is outside this
run. Video and wired UART1 loopback are skipped because this board has no
TMS9918A and no loopback cable is available. After the card was removed,
remounted on the computer and returned to the board, BACK22.BIN and BACK3.BIN
still matched the original. With HALT detection disabled, the debugger
retry produced no prompt within 45 seconds and required an AVR reset.
The offline HD7-to-HD5 rename and CP/M 2.2 CPNETSTS table display have
also yet to be exercised.

**Replacement disk.** The rebuilt combo image contains CPNETLDR and NETWORK
in user 0 on slice 0, and the z80ctrl NDOS3 and NETWORK in user 0 on slice 3.
The packaged COM and SPR files were extracted from both slices and compared
byte for byte with their build inputs and corresponding user-4 archive
members. FATDRV is absent from both slices and archives. The card copy at
`/ROMWBW/HD1.IMG` passed SHA-256 readback. RomWBW discovered it as unit 2
(`Z8CDSK1:`). Fresh boots of `2.0` and `2.3` loaded CPNETLDR and NDOS3,
respectively. On both slices, `NETWORK K:=C:[0]` mapped the export,
`TYPE K:HELLO.TXT` read it before and after a Ctrl+C warm boot, and PIP
copied the 130-record fixture from K: to A: and back. Serial readback of
NET0.BIN and NET3.BIN matched the host original byte for byte. One launch
returned to the monitor with `breaking due to halt key` before the boot
prompt. A reset and retry succeeded. Later relaunches for a separate CP/M 2.2
CPNETSTS inspection timed out before the boot menu. The replacement-disk transcript is in
`guest/build/network-check/hardware.log`.

During the replacement-disk test, `romwbw /ROMWBW/GSVTEST.ROM` launched
`v3.7.0-dev.24, 2026-12-11`. At that point bare `romwbw` still loaded
the previous `v3.7.0-dev.23, 2026-12-06` ROM. It reported both Z8CRTC
and Z8CDSK as `NOT PRESENT` with the new firmware.

**Card layout after testing.** The dev.24 ROM and pristine combo disk are
installed as `/ROMWBW/ROMWBW.ROM` and `/ROMWBW/HD0.IMG`. The old default
pair and test disks HD1 and HD7 are in `/BACKUP/WBW001/`. All four backups
matched their pre-installation SHA-256 hashes, and both installed files
matched the build. After reinsertion, bare `romwbw` loaded dev.24 and listed
`Z8CDSK0:` as disk unit 1, the only SD-backed disk. CP/M 2.2 booted from
`1.0` and banked CP/M 3 from `1.3`. Both loaded their packaged requester,
mapped K: with `NETWORK K:=C:[0]` and read `HELLO.TXT` from the read-only
export. The first launch returned to the monitor with a halt-key message
during the banner. A reset and retry reached the boot menu. See the local
transcript in `guest/build/network-check/default-boot.log`.

The local run directory is `guest/build/board-prep-f37047b/`. It contains
the raw UART transcript in `board.log`, the programmer output in
`upload.log`, the serial comparison and RTC results in `transfers.log`, and the pre-test
card manifest in `verified.sha256`.

## Prepare the board and disposable card

This checklist uses the full set of packaged tests and examples. Skip
the smoke test's `setup` command, which moves `/TESTS`, `/EXAMPLES` and
`/_BDOSTST` into a backup. If the card is already set up for the smoke
test, [retire that installation] or use a separate disposable card.

- [ ] Record `git rev-parse --short HEAD` and `git submodule status guest/RomWBW`. Build the checked-out firmware, guest programs, ROM and combo disk. From the repo root, run the following commands. Use the ROM and bank settings for your memory module. [RomWBW bank settings](../romwbw-port.md#boot-and-bank-switching) · [Rev 6 J4 jumper](../../reference/classic-jumpers.md#j4-io-wait-address)

  ```sh
  pio run -e rev6
  git submodule update --init guest/RomWBW
  pio run -e host -t sd-card -t romwbw
  pio run -e rev6 -t upload --upload-port PORT
  ```

- [ ] Copy the **contents** of `guest/build/sd-card/` to a disposable FAT32 card. Keep a pristine copy of each disk image on the computer. Check the root for `ZSDOS.BIN`, and `/ROMWBW` for `ROMWBW.ROM` and `HD0.IMG`. The stock build also needs root files `FONT.BIN` (2,048 bytes) and `SIMHBOOT.BIN` (256 bytes).
- [ ] Prepare these fixtures on the computer. Run the snippet in a **new empty directory** and copy its directories to the card root, merging `TESTS` with the packaged tests. Keep the computer copy for the final comparison. The binary spans 130 CP/M records, crosses the 16 KiB extent boundary and contains embedded `1Ah` bytes.

  ```python
  from pathlib import Path

  for name in ("WORK", "TOOLS", "SHARE", "_BDOSTST", "_CPNTST", "TESTS"):
      Path(name).mkdir()
  data = bytes((i * 37 + i // 128) % 256 for i in range(130 * 128))
  Path("SHARE/EXTENT.BIN").write_bytes(data)
  Path("SHARE/SHORT.BIN").write_bytes(data[:129])
  Path("SHARE/HELLO.TXT").write_bytes(b"Hello from the SD card.\r\n")
  Path("TESTS/BLKTEST.IMG").write_bytes(bytes(512) + bytes(range(256)) + bytes(reversed(range(256))))
  Path("TESTS/DSKTST.DSK").write_bytes(bytes(77 * 32 * 137))
  ```

- [ ] For the application checks, copy `MBASIC.COM`, `ZXD.COM`, `COPY.COM`, `LBREXT.COM` and `TD.COM` from `guest/RomWBW/Source/RomDsk/ROM_896KB/` to `/TOOLS`. Copy `guest/RomWBW/Source/Images/d_nzcom/u0/RCP.LBR` to `/WORK`.
- [ ] Extract `cpm2.dsk` from the [AltairZ80 archive]. Make two writable
  copies on the card, `/TESTS/CPMTEST.DSK` and `/TESTS/SECOND.DSK`.
  Keep the zero-filled `DSKTST.DSK` for the sector tests.
- [ ] Open a 115200-baud UART0 log. Start at `base 0`, set `break halt on`, `break reset off` and `watch halt on`, and record `clkdiv`. Check `dir` and `help`. Keep the default guest port assignments, UART1 on its default attachment, and ACIA2 and ACIA3 detached. Use **Ctrl+]** to leave a running OS **after** its write command has returned to the prompt. Unmount images and power down before moving the card.

## Run the bundled suites on the board

At the monitor, run the following in order. The tests create and verify their own marker files in the two empty export directories. Keep `/_Z8CTST` absent at the start. For UART1 loopback, disconnect other UART1 equipment and connect TX to RX. [Suite setup and failure codes](../guest-tests.md)

```text
z80ctrl:/>share B /_BDOSTST
z80ctrl:/>share A /_CPNTST
z80ctrl:/>cd /TESTS
z80ctrl:/TESTS>mount E: BLKTEST.IMG
z80ctrl:/TESTS>mount
z80ctrl:/TESTS>z8ctest block 4
z80ctrl:/TESTS>unmount 4
z80ctrl:/TESTS>cpmtest
z80ctrl:/TESTS>bdostest
z80ctrl:/TESTS>cpntest
z80ctrl:/TESTS>aciatest loopback
z80ctrl:/TESTS>mount 0 DSKTST.DSK
z80ctrl:/TESTS>dsktest 0
z80ctrl:/TESTS>unmount A:
z80ctrl:/TESTS>unshare all
```

| Check | Pass on the board |
| --- | --- |
| ☐ Mount and native DMA | `mount` lists E, the image name and access mode. `z8ctest block 4` reports 11 passes with the documented hardware. This includes the known 512-byte block, timer, clock divider, arguments, FAT and byte I/O. Record any hardware-dependent skip. |
| ☐ Standalone ZSDOS | `cpmtest` prints `CP/M BDOS is ready.`; `bdostest` reports 13 passes and zero failures, including random I/O, write protection and leap-day file stamps. Both return to the monitor. |
| ☐ Exported drive | `cpntest` prints `CPNTEST PASS` after checking discovery, one record, EOF and deletion on export A. |
| ☐ Serial and floppy | UART1 loopback yields three ACIA passes at the standard baud settings. Without the jumper, run plain `aciatest`, expect two passes and one skip. `dsktest 0` reports eight passes and zero skips. Compare `DSKTST.DSK` to the host original after unmounting to confirm that the written sectors were restored. |

## Exercise standalone applications, dates and guest handoff

- [ ] With the companion board fitted, [run GREET in banked RAM].
  Combine the RomWBW boots with the requester checks below.
- [ ] From `/WORK`, run `share C ../SHARE/./`, then `share`. Expect C to list `/SHARE` as R/W. Try replacing C with `/SHARE/HELLO.TXT`. Expect a directory error and the original C export to remain usable. The monitor has separate lists for image mounts and FAT directory exports.
- [ ] Set `path /TOOLS` and `cpmuser 3`. From `/WORK`, start `mbasic`. Enter `OPEN "O",1,"NOTE.TXT"`, `PRINT #1,"written on the board"`, `CLOSE 1` and `SYSTEM`. Run `cpmuser 0`, then `/EXAMPLES/CAT.PRG NOTE.TXT`. Expect the line in `/WORK/NOTE.TXT`, and the same file visible to both users. This alternates standalone CALL 5 and native FAT DMA. If you use a CP/M editor, open the file, save an edit, and rename it. You can also edit it with MBASIC by saving a two-line program in ASCII mode, reloading it, changing a line and saving a second copy. Verify the edit after a cold restart. [Standalone application behavior](../../guides/cpm-on-fat.md#find-shared-utilities)
- [ ] With an RTC fitted, read `date` at the monitor, then `td.com` from `/WORK`. Use `td.com set` to set a known valid time and confirm it with monitor `date`. Restore local time. Create a fresh file and use `zxd.com` to check its FAT modification time to the minute. A battery-backed clock should continue across power-off.
- [ ] Give `/SHARE/EXTENT.BIN` a recognizable modification time on the computer, preserving that time when copying it to the card. From `/WORK`, run `copy.com A:DATED.BIN=C:EXTENT.BIN`; the explicit extension selects the CP/M utility. Check the data and modification time against the original after remount. Run `lbrext.com RCP RCP-26.ZRL`; verify the extracted member is dated **1989-10-08**. Record the elapsed time of the extent copy through final close. [File dates](../../guides/cpm-on-fat.md#file-dates)
- [ ] Put a scratch copy of `CPMTEST.COM` and a deliberately invalid `ZSDOS.BIN` in a separate card directory (a copy of `HELLO.TXT` suffices). Run the COM there. Expect a runtime error and a responsive monitor. Remove only the scratch runtime and repeat. The matching root runtime should launch the same COM. Run a native PRG immediately afterwards.

## Boot RomWBW and copy through both requesters

Keep C exported as `/SHARE`. Use `base 0`, then `romwbw`. Find the combo disk's **HBIOS unit** in the boot menu. Boot slice **0** for CP/M 2.2 and **3** for banked CP/M 3. For example, unit 1 takes `1.0` and `1.3`. Run the following on **each** slice, starting on the boot drive in user 0. [Boot menu](../../guides/romwbw.md#start-the-rom-and-choose-a-disk-slice)

Use the [packaged requester](../../guides/romwbw.md#start-cpnet-and-map-the-drive)
on each slice. Run `CPNETLDR` (2.2) or `NDOS3` (3), then `NETWORK K:=C:[0]`.
Extract `CPNETSTS.COM` from the matching user-4 library to inspect the mapping.

- [ ] Run `DIR A:`, `DIR K:` and `TYPE K:HELLO.TXT`. See the local disk on A and the prepared files and text on K. On the RTC-equipped board compare `RDATE` with the monitor time; on 2.2 also try `WDATE` through HBIOS. Record whether seconds advance.
- [ ] Run this round trip, timing each direction through the return of the prompt. On **CP/M 3** use `BACK3.BIN` for the final destination so the 2.2 result survives. `[O]` selects binary copying in PIP.

  ```text
  A>PIP A:LOCAL.BIN=K:EXTENT.BIN[O]
  A>PIP A:SECOND.BIN=A:LOCAL.BIN[O]
  A>PIP K:BACK22.BIN=A:SECOND.BIN[O]
  ```

- [ ] At the idle CCP prompt, warm boot with Ctrl+C. Repeat `DIR K:` and `TYPE K:HELLO.TXT`. On CP/M 3 also run its directory utility on K and repeat a copy after the warm boot. Record hangs, changed mappings, missing entries or corruption.
- [ ] On CP/M 3, copy `K:SHORT.BIN` to A and back to a fresh `K:TAIL.BIN` with stock PIP. The original is 129 bytes. The recorded PIP behavior is a 256-byte result whose first 129 bytes match. Keep this outcome distinct from the byte-exact 130-record test.
- [ ] Return to the monitor and re-export C with `share C /SHARE ro`. Boot again, map K, read `HELLO.TXT`, and try `PIP K:DENIED.BIN=A:LOCAL.BIN[O]`. Expect a write error, the original still readable, and no destination file. Return to the monitor, restore `share C /SHARE` and verify a fresh destination can be written.
- [ ] After a cold start, re-establish the monitor export, boot the same card and map K again. Verify the copies persisted. On the computer, compare **both** `BACK22.BIN` and `BACK3.BIN` byte for byte against the saved host `EXTENT.BIN`. Record sizes and hashes. Use the same board, clock, card and payload for any comparison with the packet firmware.

## Boot media, monitor and video

- [ ] **AltairZ80 boot and persistence.** [Check disk writes across a reboot](../hardware-validation.md#simh-floppy-disks).
  If you use original Altair disks, also boot a known-good Altair image.
- [ ] **Numbered RomWBW discovery.** Put a copy of a valid second block image at `/ROMWBW/HD7.IMG`, leaving 1–6 absent. Mark that file read-only using its FAT attribute. Boot and check for both Z8CDSK slots. At the monitor check their names and R/O or R/W modes. Manually mount a differently named writable image in slot 7 and start RomWBW again; the manual name should persist. Unmount 7 and rescan by starting RomWBW again; `HD7.IMG` should return read-only. Rename that file to `HD5.IMG` while the card is offline and check that the next cold boot discovers 5. An old `DISKS.CFG` pointing at another filename should have no effect. [Image naming and migration](../../reference/monitor-commands.md#romwbw-disk-images)
- [ ] **AltairZ80 bootstrap errors.** Temporarily rename root `SIMHBOOT.BIN` and boot the known-good AltairZ80 image. Expect a serial load error and the monitor prompt. Repeat with a 255-byte copy, then restore the 256-byte original and verify boot. With the valid bootstrap present, boot a separate truncated copy containing only the first 137 bytes of the AltairZ80 image. It must return to the monitor before running CP/M. A genuine Altair image can boot without `SIMHBOOT.BIN`.
- [ ] **Monitor and debugger.** Check that `help` lists the enabled transfer
  and debugger commands with descriptions. Check [breakpoints and watches](../hardware-validation.md#breakpoints-and-watches).
- [ ] **Intel HEX and serial transfer.** Reload GREET with
  `loadbin 1000 /EXAMPLES/GREET.PRG 2`. Save the first 16 bytes with
  `savehex 1000 100f GREET.HEX`. Record `dump 1000 100f`, clear the
  range with `fill 1000 100f 0` and run `loadhex GREET.HEX`. Compare the
  second dump with the first. [Send a file](../../guides/monitor.md#send-from-minicom-with-zmodem)
  and [receive it back](../../guides/monitor.md#send-to-minicom-with-zmodem)
  over ZMODEM. Compare the returned file byte for byte.
- [ ] **TMS9918A, when fitted.** Cold boot with the supplied font. At `base 0`, use `tmsdump 208 20f`; the first eight bytes for glyph A should read `38 44 44 44 7C 44 44 00` from offset `0x208` in the stock font. Change those eight bytes in a disposable 2,048-byte copy, cold boot again, and verify the new bytes. Try a missing or short font and confirm a serial diagnostic and usable monitor, then restore the original. Stock startup enters text mode. If verifying tile initialization on the physical VDP, temporarily change the single startup call to `tms_init(TMS_TILE)` in a scratch build, repeat the VRAM check and restore stock firmware. The automated mode tests cover bitmap, blank and multicolor font skipping. [TMS initialization](../../../firmware/lib/peripherals/tms9918.c)

## Compare stock and reduced builds on Rev 6

Use the stock run above as the baseline. Try each
[override](../../guides/firmware-installation.md#select-firmware-features)
on its own, then try combinations where two features share code. Keep the
toolchain and board settings the same. Record the flags, linked flash and
static SRAM totals and signed differences from stock in bytes. Check the
link map for handlers, strings or buffers left over from disabled features.

1. Use the [board fixtures](#prepare-the-board-and-disposable-card)
   with the same board, card, Z80 clock and packaged guests. Repeat the
   run with `FEAT_CPNET_FAT_CPM3=0`. Compare the label query, file
   operations and RDATE with the [earlier emulator results](complete/firmware-feature-flags.md#verification-at-handoff).
   Verify that rejected updates leave the file intact.
2. Check the two configurations covered by the [host tests](../../../firmware/test/host_cases.py)
   since `989233f`. With `FEAT_CPNET_FAT=0`, verify that standalone
   programs can still use shared directories. With `FEAT_BDOS_FAT=0`
   and `FEAT_CPNET_FAT=1`, verify that both RomWBW requesters can still
   map and copy files without the standalone COM loader.
3. Run BDOSTEST, CPNTEST, ZXD and stock PIP where supported. Compare the
   130-record copies byte for byte and time both directions through final
   close. Check the [warm copy test](../firmware-build.md#cpm-record-io-regression)
   for extra filesystem operations and measure peak stack use during transfers.
4. Repeat the [bootstrap and video checks](#boot-media-monitor-and-video)
   for builds that change either feature. Record equipment-dependent skips.

## Sign off

Record each section as **pass**, **fail** or **skipped** with the reason. For a failure, retain the exact command and serial output, both revision IDs, slice, bank configuration, card image and offending file before retrying. For the host comparison, run these commands from the directory containing the original fixtures. Set `card` to the mounted card path and adjust the case of filenames to match the host listing. All four comparisons should exit successfully without output.

```sh
cmp SHARE/EXTENT.BIN "$card/SHARE/BACK22.BIN"
cmp SHARE/EXTENT.BIN "$card/SHARE/BACK3.BIN"
cmp SHARE/EXTENT.BIN "$card/WORK/DATED.BIN"
cmp TESTS/DSKTST.DSK "$card/TESTS/DSKTST.DSK"
```

Record copy times separately from correctness. Finish with the stock firmware, restored assets and clock, and archive the host comparisons with the transcript.

[retire that installation]: ../hardware-validation.md#backups-and-recovery
[AltairZ80 archive]: ../../guides/altairz80-disk-images.md#boot-an-altairz80-image
[run GREET in banked RAM]: ../hardware-validation.md#bank-isolation-and-guest-launch
