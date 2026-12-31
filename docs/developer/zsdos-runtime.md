# The standalone ZSDOS runtime

This guide is for developers modifying z80ctrl's standalone CP/M `.COM`
launcher (`zsdos.bin`, assembled from [guest/zsdos.asm]). The monitor loads
`zsdos.bin` alongside a `.COM` program so it can run directly against FatFs
on the SD card without booting RomWBW or mounting a disk image. For the full
OS boot path, see the [RomWBW port].

This page covers only what z80ctrl changes or adds around ZSDOS 1.1. For
standard CP/M 2.2 and ZSDOS behavior—calling conventions, FCB/DPB/ALV layouts,
public header offsets, and unmodified function specifications—read the
original manuals:

- [ZSDOS 1.1 Programmer's Manual] (API, data structures, configuration area,
  and function reference)
- [ZSDOS Manual] (features, access modes, and differences from CP/M 2.2)
- [upstream ZSDOS 1.1 source] (`Source/ZSDOS/zsdos.z80` in RomWBW)

For wire-level opcode, argument, and reply layouts between Z80 and AVR, see
the [BDOS and CP/NET service reference].

[guest/zsdos.asm] derives from RomWBW revision
`be6c515459f5074bfda0ee293c3d31397cb5db44`. Paired `BEGIN z80ctrl` and
`END z80ctrl` comments enclose the local adaptations. Keep the upstream
attribution and those fence comments when editing the file.

| Area | Status in [guest/zsdos.asm] |
| --- | --- |
| `CALL 5` entry/exit (`entry`, `save_a`, `dos_exit`), `IX`/`DE` preservation (non-`PICKEY` build), and `commands` table | Kept from ZSDOS 1.1 |
| Function 36 (`random_record` / `calrrc`) | Kept from ZSDOS 1.1 |
| Console editing, echo, and typeahead (`cmnd01`, `cmnd06`–`cmnd11`, Ctrl-R retype enabled, `BGPTCH0` omitted) | Kept from ZSDOS 1.1 with one local helper (`console_slot`) |
| 7-byte `Z8ZS` file header, `cboot` handshake, and `wboot` `HALT` exit | Added for z80ctrl |
| Header vector defaults, `flags` masking, and relocated workspace | Modified for z80ctrl |
| Disk, file, and directory handlers (`file_call`, `submit`, `disk_error`) | Replaced by AVR CTRL/DATA (`50h–57h`) bridge |
| System clock (98/99) and FAT timestamp conversion (`search_dates`, `put_mtime`) | Added for z80ctrl |
| Static `dpb`/`alvec`, four-ACIA BIOS at `FF00h`, and raw-disk stubs | Added for z80ctrl |

## From the monitor to 0100h

With `FEAT_BDOS_FAT` enabled, [cli_runcom] searches for `zsdos.bin` in the
monitor's current directory, then `/zsdos.bin`. This also applies when the
`.COM` program is found on the monitor's utility search path. Before loading
guest RAM, the monitor:

1. Ends any active Z80 session and snapshots the current directory as drive
   `A:` via `bdos_capture_launch_root()`.
2. Validates the seven-byte runtime file header against [header signature]:
   magic `Z8ZS`, layout revision `08h`, little-endian load address `F0FDh`,
   and payload reaching at least `FF33h`.
3. Rejects any `.COM` program whose end address (`0100h + size`) would overlap
   the runtime at `F0FDh`.
4. Copies only the `zsdos.bin` payload (stripping the file header) and the
   `.COM` payload into guest memory, resets the Z80 to `F0FDh`, and calls
   `bdos_init()` to populate default FCBs and the command tail.

At `F0FDh`, `cboot` sets `SP` to `FFFFh`, sets `user` to `0` and `iobyte`
(`0003h`) to `54h`, and installs jumps to `wbootf` at `0000h` and `start`
(`F106h`) at `0005h`. Before launching the application, it probes `SYSINFO`
(`01h`) for a 16-byte reply containing `Z8`, revision `2`, and
`CTRL_FEAT_BDOS_FAT` (halting via `wboot` on mismatch). It then issues
Function 13 (disk reset) and calls `0100h`.

Returning from the `.COM` program or jumping to `0000h` enters `wboot`, which
executes `HALT`. With the normal halt break enabled, [z80_run] closes open FAT
handles and returns to the monitor; `bdos_finish()` clears the standalone
launch flag.

| Address | Contents | Initialized by |
| --- | --- | --- |
| `0000h–005Bh` | Warm-boot jump (`0000h`), `IOBYTE` (`0003h`), BDOS jump (`0005h`) | `cboot` sets `iobyte` to `54h`, installs jumps to `wbootf` and `F106h`, and probes `SYSINFO` (`01h`). |
| `005Ch–007Fh` | Default FCBs (`005Ch`, `006Ch`) | AVR `bdos_init()` populates name fields from the first two arguments. |
| `0080h–00FFh` | Command tail and initial 128-byte DMA buffer | AVR `bdos_init()` writes the command tail. |
| `0100h–F0FCh` | Transient Program Area (`.COM` payload) | Monitor loads the `.COM` file; `cboot` calls `0100h` after disk reset. |
| `F0FDh–FEFFh` | Bootstrap (`F0FDh`), ZSDOS header (`F100h`), `CALL 5` target (`F106h`), kernel code and workspace | Monitor strips the 7-byte header, copies the payload, and resets Z80 to `F0FDh`. |
| `FF00h–FFFFh` | Built-in BIOS jump table (warm boot, four ACIAs, raw-disk stubs) | Monitor copies the payload; `ds kernel+0e00h-$` aligns `bios` to `FF00h`. |

When adding code or workspace in [guest/zsdos.asm], check the
`ds kernel+0e00h-$` padding before `bios` so the jump table stays at `FF00h`.
Guest programs rely on the public vector offsets after the six-byte
`'ZSDOS '` identifier at `F100h` and on the BIOS jump-table order.

## ZSDOS header and omitted Z-System features

The public header at `F100h` preserves standard ZSDOS 1.1 offsets (`'ZSDOS '`,
`start`, `errors`, `path`, `wheel`, `flags`, `gstime`, stamp hooks, and
`unload`). Function 12 returns `0022h` (CP/M 2.2) and Function 48 returns
`5311h` (ZSDOS 1.1). Several Z-System features are intentionally disabled or
narrowed:

- **`path` and `wheel` are zero.** Shared FAT directories are configured at
  the monitor with `share` rather than a ZCPR search path, and standalone
  execution has no wheel byte.
- **Function 39 is a no-op.** The fixed-disk login vector returns `0`.
- **`flags` (Functions 100/101) masks writes with `04h`.** Only bit 2
  (preserve temporary drive write protection across disk resets) is kept.
  Upstream relog, path, and public-file flag bits are ignored.
- **Stamp and unload hooks.** `gstime` points to `clock_service` and `putstv`
  to `put_mtime`. `getstv` (Function 102) and the last-access, create, update,
  and disable-stamping hooks all point to `unavailable` (returns `FFh`), and
  `unload` is `0`.
- **Relocated private workspace.** Upstream ZSDOS places variables and the
  kernel stack in a BGii/ZRDOS-compatible low-RAM block. Here `dpb`, `alvec`,
  the 96-byte kernel stack, and `selected_*` state sit after the console
  routines, with no BGii low-RAM layout guarantees.

<a id="follow-a-call-5-read"></a>

## FAT disk bridge

Upstream ZSDOS's sector blocking, directory scanner, and allocation engine are
replaced by `file_call`, `submit`, and `disk_error` communicating with the
[AVR handler] over CTRL (`05h`) and DATA (`06h`). Standalone ZSDOS shares
[drive selection], [record_transfer], and the `50h–57h` command set with the
RomWBW CP/NET requester.

Drive `A:` maps to the launch directory captured by `cli_runcom()`, and drives
`B:`–`H:` map to monitor `share` exports. Users `0–31` all share the selected
drive's FAT root. The 15-byte `dpb` and 128-byte `alvec` live statically in
Z80 RAM; `get_dpb` (Function 31) returns `dpb` locally, while `get_alv`
(Function 27) validates the drive on the AVR before returning `alvec`.

### BDOS control requests

`submit` avoids repeating address and flag setters when nothing changed:

- **Lazy state sync (`selected_valid`).** Bits 0–2 record whether the AVR
  already holds the current FCB address (`51h`), DMA address (`52h`), and
  `rodsk`/`ermode` pair (`53h`). `submit` checks the FCB address only for
  functions that use it (15–23 except 18, 30, 33–36, 40, and 103). Changing
  DMA (`set_dma`) clears bit 1; changing `ermode` (`error_mode`), setting
  temporary write protection (`set_ro`), or clearing protection on reset
  (`reset_protection`) clears bit 2; `reset_drives` (Function 13) clears all
  three bits and resets `dma` to `0080h`.
- **Fast record commands vs. generic `50h`.** Sequential and random read/write
  (Functions 20, 21, 33, and 34) send a single command byte (`54h–57h`) to
  CTRL and read one DATA byte; the second (high error-class) byte is read
  only when the low byte is `FFh`. All other forwarded functions send `50h`,
  the function byte, and a little-endian argument word (`user` in the low byte
  for 15, 17, and 22; `packed_stamp` address for 103; otherwise `arword`),
  then read a two-byte result word. See the [wire reference] for full command
  sequences.
- **Error-class mapping.** When `file_call` receives `L = FFh` with a nonzero
  `H`, it clamps values outside `1–4` to `1` and remaps AVR error classes into
  ZSDOS's public `errors` table: class `1` → `errors[0]` (bad sector),
  class `4` → `errors[1]` (select error), class `2` → `errors[2]` (drive R/O),
  and class `3` → `errors[3]` (file R/O). It passes the matching string in
  `DE` and the class in `B` to the installed handler. The default `disk_error`
  honors Function 45 `ermode` (bit 0 suppresses the message, bit 1 returns the
  error directly); on a bad sector it drains typeahead and waits for a
  keypress (Ctrl-C warm boots). Other unhandled errors clear `ermode` and
  execute `RST 0`.

Note that `select_drive`, `reset_drives`, and `reset_mask` update the Z80's
local `drive`, `dma`, `selected_valid`, and `rodsk` state only after the AVR
returns with a zero high byte.

## Clock and FAT file timestamps

Three small hooks adapt ZSDOS's clock and stamping APIs to z80ctrl's RTC and
FAT directory entries:

- **System clock (Functions 98/99).** The default `gstime` handler
  (`clock_service`) rejects a six-byte buffer that wraps `FFFFh`, then calls
  the native synchronous RTC commands `13h` (`GET_RTC`) and `17h` (`SET_RTC`)
  directly on ports `05h`/`06h`, bypassing `50h`. Programs can still replace
  the `gstime` vector.
- **Directory search stamps (Functions 17/18).** `search_dates` calls
  `file_call`; when `pexit` returns matching slot `0–2`, `decode_fat` converts
  the AVR's three packed FAT write dates in slot 3 (starting at `dma + 3*32 +
  5`, stride 10) in place into little-endian CP/M day counts (day 1 =
  1978-01-01, treating 2100 as a common year) and packed BCD hour/minute.
  Missing or invalid dates are cleared to four zero bytes.
- **Modify stamp write (Function 103).** The default `putstv` handler
  (`put_mtime`) checks that the 15-byte buffer at `dma` does not wrap
  `FFFFh`, validates the third five-byte BCD stamp (modify time, years
  1980–2077; `78`/`79` are rejected), packs it into `packed_stamp` (four-byte
  FAT date/time with zero seconds), and submits Function 103 with that
  address. Function 102 (`getstv`) and creation/access stamps return `FFh`.

## Embedded four-ACIA BIOS and console adaptation

Inside the kept ZSDOS 1.1 console code, `console_slot` is the only local
modification. Upstream ZSDOS holds a single `LASTCH` byte; z80ctrl expands it
into a four-byte `lastch` array indexed by `iobyte` (`0003h`) bits `0–1`, so
changing the console device preserves each ACIA's buffered byte. `console_slot`
reads `0003h` on every call so programs that modify `IOBYTE` directly (without
Function 8) stay consistent. `gcons2` sets bit 7 so buffered NUL bytes are
distinguished from an empty slot.

Because standalone `.COM` execution has no separate CP/M BIOS, `bios` at
`FF00h` embeds minimal character and stubbed disk routines:

- **Four-ACIA `IOBYTE` routing.** `acia_port` maps each two-bit `IOBYTE` field
  (`CON`, `RDR`, `PUN`, `LST`; default `54h`) to ports `10h + 2*unit` (status)
  and `+1` (data). Only `conin` strips bit 7.
- **Raw-disk jump-table stubs.** `seldskf` jumps to `nodisk` (returns null DPH
  in `HL`). `readf` and `writef` jump to `nosector` (returns error `1` in `A`).
  `homef`, `settrkf`, `setsecf`, `setdmaf`, and `sectran` jump to `noop`.

See the [runtime reference] for virtual disk geometry, directory search
limits, and FAT timestamp behavior from a CP/M application's point of view.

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
[ZSDOS 1.1 Programmer's Manual]: https://github.com/jblang/RomWBW/blob/860bd9e2969a3dbe47c06a99e360d0d5e6f3855e/Doc/CPM/ZSDOS%20Programmers%20Manual.pdf
[ZSDOS Manual]: https://github.com/jblang/RomWBW/blob/860bd9e2969a3dbe47c06a99e360d0d5e6f3855e/Doc/CPM/ZSDOS%20Manual.pdf
[upstream ZSDOS 1.1 source]: https://github.com/jblang/RomWBW/blob/860bd9e2969a3dbe47c06a99e360d0d5e6f3855e/Source/ZSDOS/zsdos.z80
[BDOS and CP/NET service reference]: ../reference/bdos-service.md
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
