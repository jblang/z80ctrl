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
`06h`, and the little-endian load address. The loader checks the
[header signature], verifies that the payload covers the mailbox, and
rejects an application that would overlap the runtime. Only the payload
is copied to guest memory.

| Z80 address | Who sets it up and what uses it |
| --- | --- |
| `0000h`, `0005h` | The runtime's `cboot` installs jumps to BIOS warm boot and the BDOS entry at `F106h`. |
| `005Ch`, `006Ch` | The AVR's `bdos_init` fills the default file control block (FCB) name fields from the first two arguments. |
| `0080h` | The AVR writes the command tail here. This is also the application's initial 128-byte record buffer. |
| `0100h` | The monitor loads the COM here. After resetting the disk system, `cboot` calls this address. |
| `F0FDh`, `F100h` | The monitor resets the Z80 to the bootstrap at `F0FDh`. The ZSDOS kernel header follows at `F100h`. |
| `FEF0h–FEFBh` | ZSDOS and the AVR exchange BDOS requests and results in this 12-byte mailbox. |
| `FF00h` | BIOS jump table for warm boot, character devices, and the raw disk entry points. |

A return from the COM falls through to warm boot. The BIOS executes
`HALT`. With the normal halt break enabled, [z80_run] closes the guest's
open files and returns to the launcher. `bdos_finish` then clears the
standalone launch flag.

When adding code or workspace, check the padding at the end of the
assembly. `ds bdos_func-$` places the mailbox at `FEF0h`, and the next
padding directive after its 12 bytes places `bios` at `FF00h`. The jump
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

```text
Kernel stack        Function 11 (console status)    Function 20 (sequential read)
stack_top - 2       caller's IX                     caller's IX
stack_top - 4       dos_exit                        dos_exit  <- SP
stack_top - 6       save_a  <- SP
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
   `submit` copies the operand from `arword` and the buffer address from
   `dma` into the mailbox, then writes opcode `50h` to port `07h`.
3. **Complete the read.** The [AVR handler] uses [drive selection] to map A: to the
   launch directory and configured drives B: through H: to monitor
   exports. After [record_transfer] succeeds, the handler writes
   128 bytes to the selected Z80 buffer and updates the FCB. When the Z80 resumes,
   `submit` reads `bdos_reply` into HL and saves it in `pexit`.

`file_call` inspects both reply bytes. A low byte of 1 means EOF on a
record read. A result of `00FFh` can mean a filename miss. A low byte of
`FFh` with a nonzero error class in H selects an installed handler from
`errors`. The default `disk_error` uses `ermode` to decide whether to
print a diagnostic and whether to return to the caller.

### BDOS mailbox layout

`bdos_func` is the base of the 12-byte mailbox at `FEF0h`. Offsets below
are decimal, words are little-endian, and addresses refer to the current
Z80 mapping. The assembly reserves the mailbox below the BIOS jump table.
Its AVR counterpart is the packed [bdos_mailbox_t][header signature].

| Offset | Field | Use in the standalone runtime |
| --- | --- | --- |
| +0 | `func` | Request. `submit` stores the function number passed in A. |
| +1 | `usernum` | Request. Current `user`. At launch the AVR seeds this byte and `cboot` copies it to `user`. |
| +2 | `curdrv` | Request. Default `drive`, zero for A. |
| +3–4 | `de` | Request. Saved operand from `arword`. An FCB address for file calls, a buffer address for clock calls, or a scalar such as a drive number or mask. |
| +5–6 | `dma` | Request. Guest buffer address for record or directory data. For function 103, `submit` uses `packed_stamp`, the four-byte FAT modification stamp. |
| +7–8 | `ret` | Reply. `bdos_reply` names this word. L holds the status or directory slot for file calls. H carries the reason for an extended error. |
| +9 | `count` | Reply. Directory bytes written to the guest buffer (0, 32 or 128). |
| +10 | `rodsk` | Request. Temporary read-only drive mask, with bit 0 for A. |
| +11 | `error_mode` | Request. `ermode` holds the disk-error and FCB interpretation flags set by BDOS function 45. |

`submit` rebuilds the request from private Z80 state on every call. The
AVR writes back the three reply bytes at +7 through +9. FCB updates and
record data go to the addresses in the request. For the service shared
with CP/NET, see the [wire reference] and the [mapped-drive copy walkthrough](romwbw-port.md#copy-between-local-and-mapped-drives).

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
  `gstime` vector. The default `clock_service` translates them to mailbox
  functions `80h` and `81h`. For directory searches, `search_dates` calls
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
From the repository root on Linux or macOS, build the card files, compare
the binaries with SjASMPlus on the path, and run the staged guests.

```sh
pio run -e host -t sd-card -t guest-compare
Z80CTRL_CARD=guest/build/sd-card Z80CTRL_SUITE=guests pio run -e host -t integration
```

The [guest integration cases] launch `cpmtest.com` through the monitor,
check its CALL 5 greeting and exercise character routing on four ACIAs.
They also run `bdostest.com` against a writable export to check record I/O,
searches, write protection, and file dates. For a loader change, the
[dispatch mock] also exercises stale headers and overlapping images.
For a board run, use the [guest test setup] with disposable media.

[RomWBW port]: romwbw-port.md
[guest/zsdos.asm]: ../../guest/zsdos.asm
[cli_runcom]: ../../firmware/src/cpm.c
[header signature]: ../../firmware/lib/emulation/bdos/bdos.h
[z80_run]: ../../firmware/lib/bus/z80.c
[drive selection]: ../../firmware/lib/emulation/bdos/drive.c
[AVR handler]: ../../firmware/lib/emulation/bdos/bdos.c
[record_transfer]: ../../firmware/lib/emulation/bdos/record.c
[wire reference]: ../reference/dma-and-byte-io.md#shared-bdos-service-0x50
[runtime reference]: ../reference/dma-and-byte-io.md#standalone-zsdos
[guest build]: ../../firmware/scripts/guest_build.py
[guest integration cases]: ../../firmware/test/integration/guests.py
[dispatch mock]: ../../firmware/test/cli_mock_test.c
[guest test setup]: guest-tests.md#set-up-the-board
