# The RomWBW port

The z80ctrl monitor loads the ROM into Z80 memory. RomWBW’s hardware BIOS
(HBIOS) then uses AVR services for the console, disk images, timer and RTC.
Under CP/M, the CP/NET requester gives applications a drive letter for an
exported FAT directory.

The monitor and AVR service handlers live in `firmware/`. Edit HBIOS and
the requester in the pinned `guest/RomWBW/` submodule. Commit port changes
there and update the submodule revision in z80ctrl. To test the result,
[build the ROM and disk image](#build-the-rom-and-disk-image) and
[run the boot tests](#verify-a-change). For a first boot from the prepared
SD card, see the [RomWBW boot guide].

## Boot and bank switching

The ROM and AVR firmware must agree on how the board switches memory banks.

| RomWBW configuration | Memory layout |
| --- | --- |
| [RCZ80_z80ctrl_ram] (packaged Rev 6 ROM) | `MM_Z80CTRL`, ROMless 512 KiB RAM. HBIOS writes port `78h` to switch the lower 32 KiB and keeps bank 15 in the upper 32 KiB as common memory. The AVR uses `BANK_PORT`. |
| [RCZ80_z80ctrl] (awaiting a hardware test) | `MM_Z2`, 512 KiB ROM and 512 KiB RAM. The module has four 16 KiB windows and a bank-enable register. Omit `BANK_PORT` and set the AVR's `BANK_BASE` to the module's first port (`0x78` for a module decoded at `78h–7Ch`). |

With `FEAT_ROMWBW` enabled, the [monitor loader] streams
`/ROMWBW/ROMWBW.ROM` into banked memory starting at offset zero, calls
`z80_reset(0)`, then enters `z80_run()`. A large ROM load leaves the last
window selected. On the Rev 6 companion board, the Z80 can fetch its first
opcode while the AVR is clocking it toward bus acknowledgement after reset.
The [reset code] selects the starting bank **before** it releases the bus.
If a relaunch goes silent before the banner, check the first fetch with
the [bank and reset test].

## HBIOS drivers and AVR services

Both configurations use `INTMODE=0`. The drivers probe port `07h` for
the `A5h` signature. For a DMA request they use a shared 12-byte mailbox at
`FEF0h` in common RAM. The [HBIOS] helper `Z8C_DMA_EXEC` submits the opcode
with `OUT`. The AVR completes the request before the Z80 resumes, so the
driver can read the reply immediately. The [wire reference] gives the
mailbox layout for each service.

| Change | RomWBW code | AVR code |
| --- | --- | --- |
| Console discovery and baud | [z8cser.asm] reads the four ACIA routes from `SYS_INFO` and numbers the attached units at their standard port pairs consecutively. Character I/O polls ACIA status and data ports. A baud change reaches the physical UART through DMA when both directions use that UART. | [ACIA emulation], [system DMA handler] |
| Disk discovery and block I/O | [z8cdsk.asm] gets a mounted-slot mask from `DISK_INIT` and queries each populated slot with `DISK_INFO`. HBIOS assigns a disk unit when the driver registers it. Subsequent requests carry the original AVR slot. | [Disk-image table], [block DMA handler] |
| CPU speed and elapsed time | [hbios.asm][HBIOS] gets the current clock frequency from `SYS_INFO`, sets the divider for speed changes, and uses the AVR's 50 Hz timer for tick and seconds calls. | [System DMA handler] |
| Time of day and NVRAM | [z8crtc.asm] installs the HBIOS RTC dispatcher after a successful clock read. That reply also supplies the NVRAM size. | [RTC DMA handler][system DMA handler] |

### Read a block into another bank

The caller supplies a bank and an address to `HB_DSKREAD`. The
`DISK_READ` mailbox has room for a 16-bit address in the current mapping.
HBIOS chooses the address it passes to `z8cdsk` for each 512-byte block.

| Caller's destination | Buffer address in the mailbox | On a successful read |
| --- | --- | --- |
| Upper 32 KiB (common RAM), or lower 32 KiB in the BIOS bank | Caller's address | The block is already in place. |
| Lower 32 KiB in another bank | `HB_WRKBUF` in the BIOS bank | `HBX_BNKCPY` copies the block to the caller's bank and address. |

On a failed image read the AVR leaves the Z80 buffer alone. The driver
maps the DMA status to an HBIOS error and advances the LBA only after a
successful transfer.

## CP/NET on the combo disk

NDOS checks the drive on each file request. Local drives use the system
BDOS and BIOS. For a mapped drive, NDOS calls SNIOS, the transport in
the CP/NET requester.

At startup the [z80ctrl SNIOS requester] checks the DMA signature, then
asks the shared BDOS service for its revision (function `FFh`, expected
result 1). This second probe detects firmware that provides DMA but has
`FEAT_CPNET_FAT` disabled. For a mapped file read SNIOS translates the
CP/NET request into a `50h` mailbox call and saves the reply for `RCVMSG`.
[Standalone ZSDOS] uses the same [AVR BDOS handler]. See [SNIOS replies]
for the CP/NET packet formats.

### Copy between local and mapped drives

Suppose A: is on the RomWBW disk image and K: is mapped to an exported
FAT directory. When tracing a PIP copy between them, the opcode written
to DMA port `07h` identifies which driver is moving file data.

| Drive and Z80 driver | Opcode on port `07h` | What the AVR reads from the mailbox |
| --- | --- | --- |
| Local A: via the [HBIOS disk driver][z8cdsk.asm] | `02h` (`DISK_READ`) or `03h` (`DISK_WRITE`) | Image slot, block number, and the address of a 512-byte buffer. |
| Mapped K: via the [CP/NET requester][z80ctrl SNIOS requester] | `50h` in either direction | BDOS function 20 (sequential read) or 21 (sequential write), plus the addresses of the file control block and the 128-byte record buffer. |

For a copy from A: to K:, one [disk-image read][Disk-image table] can
supply four consecutive records to PIP. Each record written to K: produces
its own `50h` request. For K: to A:, the `50h` requests read records and
HBIOS issues `DISK_WRITE` when CP/M flushes a block to the image.

When both drives are mapped, SNIOS sends a `50h` request for each
record read or written. The [CP/M file layer] has two FAT file slots, so
it can keep the source and destination open throughout the copy. The
clients share one directory cursor. The AVR BDOS handler holds one record
on the stack and usually writes back only the file control block fields
that changed. Metadata requests do not need the record buffer.

See [Verify a change](#verify-a-change) for the record I/O regression
and the board timing procedure.

## Build the ROM and disk image

The [PlatformIO target][PlatformIO build] builds the packaged Rev 6 ROM
and combo disk together. Run it from the z80ctrl repository root.

On Linux or macOS, use a case-sensitive filesystem with GNU Make, a C
and C++ toolchain, ncurses headers, Python 3, unzip, hexdump and SRecord
(`srec_cat` on your path). RomWBW builds its assembler, ZXCC and CP/M
disk utilities.

```sh
git submodule update --init guest/RomWBW
pio run -e host -t romwbw
```

On Windows, the target uses RomWBW's batch and PowerShell scripts and
bundled tools. PlatformIO supplies Python for the CP/NET build.

```powershell
git submodule update --init guest/RomWBW
pio run -e host-win -t romwbw
```

### Staged ROM and disk contents

Each build replaces the staged ROM and disk in `guest/build/sd-card/romwbw/`.
Set `Z80CTRL_SD_CARD_DIR` to change the card staging directory.

| Build output | Staged name | Contents |
| --- | --- | --- |
| `RCZ80_z80ctrl_ram.rom` | `romwbw.rom` | HBIOS and its z80ctrl drivers for the Rev 6 companion board. |
| `hd1k_combo.img` | `hd0.img` | A loader prefix followed by 8 MiB slices, including the CP/M 2.2 and CP/M 3 slices with their CP/NET clients. |

The adjacent `source.txt` records the fork revision. Single-system images
such as `hd1k_cpm22.img` and `hd1k_cpm3.img` are in `guest/RomWBW/Binary/`.

### CP/NET client archives

The [requester build] assembles `snios.asm` into `SNIOS.SPR` for CP/M 2.2
and installs the same transport in `NDOS3.COM` for CP/M 3. The [image
build] puts each runnable client in user area 0 of its slice and its
archive (`CPN12Z8C.LBR` or `CPN3Z8C.LBR`) in user area 4. After editing
SNIOS, rerun the `romwbw` target so the staged disk contains both updated clients.

To build just the two libraries after building the RomWBW host tools, run
the following from the z80ctrl repository root.

```sh
make -C guest/RomWBW/Source/CPNET cpn12z8c.lbr cpn3z8c.lbr
```

The libraries are written to `guest/RomWBW/Source/CPNET/`. To update an
older disk, copy the matching library to its CP/M slice and extract the
client files into user area 0 of the boot drive.

### Alternate ROM for the four-window module

After the standard Linux build, use the same tools to build the ROM for
the four-window memory module.

```sh
make -C guest/RomWBW/Source/HBIOS ROM=RCZ80_z80ctrl
```

Copy `guest/RomWBW/Binary/RCZ80_z80ctrl.rom` to the test card as
`/ROMWBW/ROMWBW.ROM` and use the [matching AVR bank settings](#boot-and-bank-switching).

## Verify a change

On Linux or macOS, run the boot tests against the staged files. The
runner copies them to disposable FAT images.

```sh
Z80CTRL_CARD=guest/build/sd-card Z80CTRL_SUITE=romwbw pio run -e host -t integration
```

For a release check, point `Z80CTRL_CARD` at the extracted package’s
`sd_card` directory.

| What changed | What to check |
| --- | --- |
| ROM startup or HBIOS disk driver | The [boot replay] checks discovery of `Z8CDSK0:`, boots CP/M 2.2 and banked CP/M 3, and relaunches the ROM. For reset timing on the board, use the [bank and reset test]. |
| CP/NET requester | Run the suite after an incremental build. The `share22` and `share3` cases start the clients from their respective disk slices and read `K:HELLO.TXT` through a mapped drive. |
| AVR file handling | The [record I/O regression] checks for extra filesystem operations in the copy loop. To measure throughput on Rev 6, [time a CP/M file copy]. |
| RTC or system timer | On a Rev 6 with the DS1302 fitted, compare the monitor’s `date` with `WDATE` on CP/M 2.2. For the separate 50 Hz system clock, run `TIMER` twice and compare the readings. |

[RomWBW boot guide]: ../guides/romwbw.md
[monitor loader]: ../../firmware/src/cpm.c
[reset code]: ../../firmware/lib/bus/z80.c
[bank and reset test]: hardware-validation.md#bank-boundary-and-guest-launch
[RCZ80_z80ctrl_ram]: https://github.com/jblang/RomWBW/blob/c58179c357aa2ac28471c0d1de763cabd63b2d17/Source/HBIOS/Config/RCZ80_z80ctrl_ram.asm
[RCZ80_z80ctrl]: https://github.com/jblang/RomWBW/blob/c58179c357aa2ac28471c0d1de763cabd63b2d17/Source/HBIOS/Config/RCZ80_z80ctrl.asm
[HBIOS]: https://github.com/jblang/RomWBW/blob/c58179c357aa2ac28471c0d1de763cabd63b2d17/Source/HBIOS/hbios.asm
[z8cser.asm]: https://github.com/jblang/RomWBW/blob/c58179c357aa2ac28471c0d1de763cabd63b2d17/Source/HBIOS/z8cser.asm
[z8cdsk.asm]: https://github.com/jblang/RomWBW/blob/c58179c357aa2ac28471c0d1de763cabd63b2d17/Source/HBIOS/z8cdsk.asm
[z8crtc.asm]: https://github.com/jblang/RomWBW/blob/c58179c357aa2ac28471c0d1de763cabd63b2d17/Source/HBIOS/z8crtc.asm
[wire reference]: ../reference/dma-and-byte-io.md
[ACIA emulation]: ../../firmware/lib/emulation/acia.c
[system DMA handler]: ../../firmware/lib/emulation/dma.c
[block DMA handler]: ../../firmware/lib/emulation/dma.c
[Disk-image table]: ../../firmware/lib/emulation/diskimg.c
[z80ctrl SNIOS requester]: https://github.com/jblang/RomWBW/blob/c58179c357aa2ac28471c0d1de763cabd63b2d17/Source/CPNET/z80ctrl/snios.asm
[AVR BDOS handler]: ../../firmware/lib/emulation/bdos.c
[SNIOS replies]: ../reference/dma-and-byte-io.md#romwbw-snios-replies
[Standalone ZSDOS]: zsdos-runtime.md#follow-a-call-5-read
[CP/M file layer]: ../../firmware/lib/emulation/cpmfs.c
[record I/O regression]: firmware-build.md#cpm-record-io-regression
[time a CP/M file copy]: hardware-validation.md#time-a-cpm-file-copy
[requester build]: https://github.com/jblang/RomWBW/blob/c58179c357aa2ac28471c0d1de763cabd63b2d17/Source/CPNET/Makefile
[image build]: https://github.com/jblang/RomWBW/blob/c58179c357aa2ac28471c0d1de763cabd63b2d17/Source/Images/Makefile
[PlatformIO build]: ../../firmware/scripts/romwbw.py
[boot replay]: host-integration.md#replay-a-boot
