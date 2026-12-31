# The standalone ZSDOS runtime

When the monitor launches a CP/M `.COM` program directly, it loads
`zsdos.bin` alongside it. The application calls ZSDOS on the Z80, and
ZSDOS asks the AVR to perform file operations on the SD card. Drive A:
is the monitor's working directory at launch. This path works without
booting RomWBW or mounting a CP/M disk image. The [RomWBW port] covers
the separate case of booting an operating system from the combo disk.

The standalone source is [guest/zsdos.asm]. It identifies the RomWBW
revision from which its ZSDOS 1.1 console and random-record routines
came. Keep the upstream attribution and the paired `BEGIN z80ctrl` and
`END z80ctrl` comments around the local adaptations.

## From the monitor to 0100h

With `FEAT_BDOS_FAT` enabled, [cli_runcom] looks for `zsdos.bin` in
the monitor's current directory, then in the card root. This also applies
when the monitor finds the application on its utility search path.
The seven-byte runtime file header contains `Z8ZS`, layout revision
`08h`, and the little-endian load address. The loader snapshots the monitor's current directory as drive `A:` via
`bdos_capture_launch_root()`, checks the [header signature], verifies the load
range, and rejects an application that would overlap the runtime. Only the
payload is copied to guest memory.

```mermaid
---
title: Standalone ZSDOS 64 KiB memory layout
---
block-beta
    columns 1
    bios["FF00h–FFFFh — BIOS jump table (warm boot, console, raw disk)"]
    zsdos["F0FDh–FEFFh — Bootstrap (F0FDh) & ZSDOS kernel (F100h, CALL 5 target F106h)"]
    tpa["0100h–F0FCh — TPA (.COM program)"]
    dma["0080h–00FFh — Command tail & initial 128-byte DMA buffer"]
    fcb["005Ch–007Fh — Default FCBs (005Ch, 006Ch)"]
    vec["0000h–005Bh — Vectors (0000h warm boot, 0003h IOBYTE, 0005h BDOS)"]
```

| Z80 region | Who initializes it |
| --- | --- |
| `0000h`, `0003h`, `0005h` | Runtime `cboot` sets `iobyte` (`0003h`) to `54h`, installs jumps to BIOS warm boot and `F106h`, and probes `SYSINFO` (`01h`) for `Z8`, revision `2`, and `CTRL_FEAT_BDOS_FAT` (halting via `wboot` on mismatch) before resetting disks and calling `0100h`. |
| `005Ch`, `006Ch`, `0080h` | AVR `bdos_init` fills default FCB names and command tail. |
| `0100h` | Monitor loads the `.COM` payload; `cboot` calls it after disk reset. |
| `F0FDh`, `F100h`, `FF00h` | Monitor copies `zsdos.bin` payload and resets Z80 to `F0FDh`. |

A return from the COM falls through to warm boot. The BIOS executes
`HALT`. With the normal halt break enabled, [z80_run] closes the guest's
open files and returns to the launcher. `bdos_finish` then clears the
standalone launch flag.

When adding code or workspace, check the padding at the end of the
assembly. The final padding directive places `bios` at `FF00h`. The jump
table order and the vectors following the six-byte `ZSDOS ` identifier
are visible to guest programs.

## How CALL 5 dispatches and returns

A COM program calls `0005h` with the BDOS function number in C and its
operand in DE. In [guest/zsdos.asm], start at `entry`. It saves DE in
`arword`, keeps a separate copy to restore to the caller, and sets IX to
the operand so a file handler can address fields in the FCB. It saves the
original function number in `funct` before reusing C for dispatch.

The `commands` table contains handler addresses. Functions 0–48 index it
directly. Functions 98–103 occupy entries 49–54. A change to the supported
range needs to match both the bounds checks in `entry` and the table order.
An out-of-range call returns the initial value of `pexit`, zero.

`entry` saves the application's SP and switches to a 96-byte kernel stack.
It pushes the return addresses itself, then jumps to the handler with
`JP (HL)`. The stack at that jump determines where each handler returns.

```mermaid
---
title: ZSDOS kernel stack at JP (HL) for Function 11 vs Function 20
---
block-beta
    columns 3
    h0["Offset"] h1["Function 11 (console status)"] h2["Function 20 (sequential read)"]
    o1["stack_top − 2"] f11a["caller's IX"] f20a["caller's IX"]
    o2["stack_top − 4"] f11b["dos_exit"] f20b["dos_exit ← SP"]
    o3["stack_top − 6"] f11c["save_a ← SP"] f20c["(unused)"]
```

For functions 0–11, a handler that returns with `RET` goes through `save_a`,
which zero-extends A and falls through to `save_hl` to set `pexit`.
For function 20, `submit` sets `pexit` from the AVR reply. On success
`file_call` returns straight to `dos_exit`. In both examples `dos_exit`
restores IX, SP and DE, then returns the result in HL, with L also in A
and H in B. The saved SP and `pexit` are shared workspace, so calling
BDOS again from inside a handler would overwrite the outer call's state.

## Follow a CALL 5 read

1. **Select the buffer.** Function 26 dispatches to `set_dma`. It saves
   DE in the Z80 variable `dma` for subsequent calls. Its initial value
   is `0080h`.
2. **Request a record.** On function 20, DE points to the open FCB.
   `file_call` loads the original function number from `funct`.
   `submit` checks the `selected_valid` mask (bits 0–2 for FCB, DMA and flags)
   to skip `51h`/`52h`/`53h` setters when those values are unchanged, then
   writes command 54h to CTRL for a sequential read.
3. **Complete the read.** The [AVR handler] uses [drive selection] to map A: to the
   launch directory and configured drives B: through H: to monitor
   exports. After [record_transfer] succeeds, the handler writes
   128 bytes to the selected Z80 buffer and updates the FCB. When the Z80 resumes,
   `submit` reads the DATA reply and saves the result in `pexit`.

`file_call` inspects both reply bytes. A low byte of 1 means EOF on a
record read. A result of `00FFh` can mean a filename miss. A low byte of
`FFh` with a nonzero error class in H selects an installed handler from
`errors`. The default `disk_error` uses `ermode` to decide whether to
print a diagnostic and whether to return to the caller.

<a id="bdos-mailbox-layout"></a>

### BDOS control requests

The AVR keeps the selected FCB and DMA addresses, default drive,
temporary protection mask and error mode for the standalone session.
ZSDOS starts at user 0. It sends user numbers for open, create and
Search First. It keeps its application DMA pointer and sends the
packed FAT timestamp address separately for function 103.

Commands 51h and 52h select addresses. Command 53h sets the temporary
write-protection mask and error mode synchronously. Commands 54h–57h handle
the four common record operations. Other operations use 50h with a fixed
three-byte payload (function byte plus two-byte argument word). The reply is a
result word and a directory byte count. The [wire reference] lists the full
sequences.

## Where to change a handler

- **Console and character devices.** The console routines handle line
  editing, echo and typeahead on the Z80. `console_slot` picks one of
  four `lastch` slots so changing the console preserves each device's
  buffered byte. The BIOS entries use the I/O byte at `0003h` to route
  the console, reader, punch and list devices to their ACIAs.
- **Record positioning.** `random_record` (function 36) calculates the
  random record number in the caller's FCB on the Z80. Changes to how a
  record is located or transferred in a FAT file belong in
  [record_transfer].
- **Clock and file dates.** Functions 98 and 99 call the installed
  `gstime` vector. The default `clock_service` calls the native synchronous
  RTC commands `13h` (`GET_RTC`) and `17h` (`SET_RTC`) directly. For directory
  searches, `search_dates` calls
  `file_call`, then converts the returned FAT timestamps in the guest
  buffer. In the other direction, the default `putstv` hook, `put_mtime`,
  validates and packs a modification stamp before submitting function 103.

The raw disk BIOS entries at `FF00h` have fixed jump-table positions.
`seldskf` jumps to `nodisk` and returns a null disk parameter header.
`readf` and `writef` jump to `nosector` and return error 1. See the
[runtime reference] for directory searches, drive exports and disk geometry.

## Build and verify

The [guest build] assembles `zsdos.bin` and stages it in the card root
with the corresponding source and license under `ZSDOS/SOURCE/`.
From the repository root on Linux or macOS (use `host-win` on Windows), run
the BDOS unit tests, build the card files, compare the binaries with SjASMPlus
on the path, and run the staged guests.

```sh
pio run -e host -t check
pio run -e host -t sd-card -t guest-compare
Z80CTRL_CARD=guest/build/sd-card Z80CTRL_SUITE=guests pio run -e host -t integration
```

The [BDOS mocks] and [BDOS file mocks] test dispatch, drive selection, caching,
and record I/O without guest execution. The [guest integration cases] launch
`cpmtest.com` through the monitor, check its CALL 5 greeting and exercise
character routing on four ACIAs. They also run `bdostest.com` against a
writable export to check record I/O, searches, write protection, and file
dates. For a loader change, the [dispatch mock] also exercises stale headers
and overlapping images. For a board run, use the [guest test setup] with
disposable media.

[RomWBW port]: romwbw-port.md
[guest/zsdos.asm]: ../../guest/zsdos.asm
[cli_runcom]: ../../firmware/src/cpm.c
[header signature]: ../../firmware/lib/emulation/bdos/bdos.h
[z80_run]: ../../firmware/lib/bus/z80.c
[drive selection]: ../../firmware/lib/emulation/bdos/drive.c
[AVR handler]: ../../firmware/lib/emulation/bdos/bdos.c
[record_transfer]: ../../firmware/lib/emulation/bdos/record.c
[wire reference]: ../reference/bdos-service.md#shared-bdos-service-50h57h
[runtime reference]: ../reference/bdos-service.md#standalone-zsdos
[guest build]: ../../firmware/scripts/guest_build.py
[guest integration cases]: ../../firmware/test/integration/guests.py
[BDOS mocks]: ../../firmware/test/bdos_mock_test.c
[BDOS file mocks]: ../../firmware/test/bdos_files_mock_test.c
[dispatch mock]: ../../firmware/test/cli_mock_test.c
[guest test setup]: guest-tests.md#set-up-the-board
