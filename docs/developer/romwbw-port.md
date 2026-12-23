# The RomWBW port

The z80ctrl monitor loads the ROM into Z80 memory. RomWBW’s hardware BIOS
(HBIOS) then uses AVR services for the console, disk images, timer and RTC.
Under CP/M, the CP/NET requester gives applications a drive letter for an
exported FAT directory.

The monitor and AVR service handlers live in `firmware/`. Edit HBIOS and
the requester in the pinned `guest/RomWBW/` submodule. You can
[test changes in the fork] before committing them. When the port is ready,
commit there first and update the submodule revision in z80ctrl. For a
first boot from the prepared SD card, see the [RomWBW boot guide].

## Boot and bank switching

The ROM and AVR firmware must agree on how the board switches memory banks.

| RomWBW configuration | Memory layout |
| --- | --- |
| [RCZ80_z80ctrl_ram] (packaged Rev 6 ROM) | `MM_Z80CTRL`, ROMless 512 KiB RAM. HBIOS writes port `78h` to switch the lower 32 KiB and keeps bank 15 in the upper 32 KiB as common memory. The AVR autodetects this card when `FEAT_BANKING=1`. |
| [RCZ80_z80ctrl] (alternate ROM) | `MM_Z2`, 512 KiB ROM and 512 KiB RAM. The module has four 16 KiB windows and a bank-enable register decoded at `78h–7Ch`. The AVR autodetects this card when `FEAT_BANKING=1`. |

The [monitor loader] reports incompatible images mounted in slots B–H.
RomWBW discovers compatible 512-byte hard disks through SYSINFO. HBIOS expects
a full 512-byte buffer after every successful read. A 128-byte AltairZ80
transfer would leave most of that buffer unchanged.

With `FEAT_SIMH_HDSK` enabled, the `romwbw` command checks the revision
marker and image size, streams `/ROMWBW/ROMWBW.ROM` into banked memory
starting at offset zero, calls `z80_reset_loaded(0)`, then enters
`z80_run()`. A large ROM load leaves the last
window selected. On the Rev 6 companion board, the Z80 can fetch its first
opcode while the AVR is clocking it toward bus acknowledgement after reset.
The [reset code] selects the starting bank **before** it releases the bus.

## HBIOS drivers and AVR services

Both configurations require the SIMH pseudo-device on FEh and the HDSK
controller on FDh. The CP/NET requester uses shared BDOS commands on
CTRL and DATA at 05h and 06h. It selects the live FCB and record buffer
addresses directly. See the [wire reference] for these protocols.

| Service | RomWBW code | AVR code |
| --- | --- | --- |
| Console | [Simple serial driver] polls ACIA0 status and data at 10h/11h. Configure routing and baud at the monitor. | [ACIA emulation] |
| Hard disks | [HDSK driver] sends 512-byte sector requests on FDh. The monitor discovers numbered images before starting the ROM. HD0.IMG maps to monitor slot B and HDSK unit 0. | [Disk-image table], [HDSK handler] |
| System timer | The [z80ctrl timer driver] polls the native millisecond uptime through ports 05h/06h and maintains independently settable tick and seconds counts. | [Timer commands] |
| Time of day | [SIMRTC driver] uses FEh clock records without the simulator delay. Setting the time writes the board RTC and affects subsequent FAT timestamps. | [SIMH handler], [RTC transfers] |

The [HBIOS] configuration assumes a 10 MHz CPU for its software timing.
Adjust the actual clock at the monitor with `clkdiv`.

### Read a block into another bank

The caller supplies a bank and address to HB_DSKREAD. The HDSK request
contains a 16-bit address in the current mapping. HBIOS handles copying
between banks as required. The AVR bounds each request by the mounted
file size and returns status 0 for success or 1 for failure.

## CP/NET on the combo disk

NDOS checks the drive on each file request. Local drives use the system
BDOS and BIOS. For a mapped drive, NDOS calls SNIOS, the transport in
the CP/NET requester.

At startup the [z80ctrl SNIOS requester] expects a 53-byte [SYSINFO]
reply with the `Z8` signature, control revision 1 and the CP/NET feature
bit set. It then asks the shared BDOS service for its revision (function
`FFh`, expected result 1). If either check fails, the requester stops
before resetting the drives.

For a mapped file read SNIOS translates the CP/NET request into a native
BDOS control request and saves the reply for `RCVMSG`.
[Standalone ZSDOS] uses the same [AVR BDOS handler]. See [SNIOS replies]
for the CP/NET packet formats.

### Copy between local and mapped drives

Suppose A: is on the RomWBW disk image and K: is mapped to an exported
FAT directory. When tracing a PIP copy between them, the port and opcode identify which driver is moving file data.

| Drive and Z80 driver | Port and command | Request |
| --- | --- | --- |
| Local A: via the [HDSK driver] | FDh, 02h read / 03h write | HDSK unit, sector, track and 512-byte buffer address. |
| Mapped K: via the [CP/NET requester][z80ctrl SNIOS requester] | 05h/06h, command 54h or 55h | Sequential record read or write using selected FCB and 128-byte buffer addresses. |

For a copy from A: to K:, one [disk-image read][Disk-image table] can
supply four consecutive records to PIP. Each record written to K: produces
its own `55h` request. For K: to A:, `54h` requests read records and
HBIOS issues an HDSK write when CP/M flushes a block to the image.

When both drives are mapped, SNIOS sends `54h` or `55h` for each
sequential record read or written. The [BDOS cache] has two FAT file slots, so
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

On macOS, install GNU Make and SRecord with `brew install make srecord`
after installing the Xcode command line tools. Homebrew installs GNU Make
as `gmake`, which the build script selects when available. Keep the
checkout in a case-sensitive volume with no spaces anywhere in its path.
Some upstream Makefiles expand paths without quoting them, so use the
same path convention on Linux. The [cross-platform CI build] uses these
settings for RomWBW.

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

### Update an existing disk

Keep a backup of the existing HD0.IMG and the matching firmware, ROM
and guest files. You can update an existing disk over CP/NET while
the old firmware, ROM and requesters are still working.

Build the two new clients and libraries. Copy `SNIOS.SPR`,
`NDOS3.COM`, `CPN12Z8C.LBR` and `CPN3Z8C.LBR` from
`guest/RomWBW/Source/CPNET/` (the two clients are in its
`z80ctrl/` subdirectory) to a shared directory on the SD card. On
each slice, start its old requester and map the directory as K:.

With CP/M 2.2 running on slice 0, back up and replace the installed
requester in user area 0. Check that the backup filename is free first.

```text
A>PIP A:SNIOSOLD.SPR=A:SNIOS.SPR[O]
A>PIP A:SNIOS.SPR=K:SNIOS.SPR[O]
```

Boot CP/M 3 on slice 3, start its old requester and map K: again.
Back up and replace its installed requester.

```text
A>PIP A:NDOS3OLD.COM=A:NDOS3.COM[O]
A>PIP A:NDOS3.COM=K:NDOS3.COM[O]
```

Check the drive assignments on the CP/M 3 boot screen. In this
example C: is HDSK0:0 (the CP/M 2.2 slice) and A: is HDSK0:3.
CP/M 3 PIP supports selecting the destination user with `[G4]`.
Back up the existing user 4 archives in user 0 and replace them.

```text
A>PIP C:CPN12OLD.LBR=C:CPN12Z8C.LBR[G4V]
A>PIP C:CPN12Z8C.LBR[G4]=K:CPN12Z8C.LBR[V]
A>PIP A:CPN3OLD.LBR=A:CPN3Z8C.LBR[G4V]
A>PIP A:CPN3Z8C.LBR[G4]=K:CPN3Z8C.LBR[V]
```

Return to the monitor and enter `reset`, then unmount the image.
Replace the ROM and the other guest files and upload the matching
firmware. Boot each slice, run its requester and verify a file copy
in both directions. You can also copy the updated archive back to
the shared directory with PIP's source `[G4V]` option for comparison
with the input.

To roll back, restore the old firmware, ROM and runtime, then boot
each slice and copy the saved requester and archive back to its
original filename and user area. The local backup names let you do
this even if CP/NET cannot start.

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
| ROM startup or HBIOS disk driver | The [boot replay] checks discovery of `HDSK0:`, boots CP/M 2.2 and banked CP/M 3, and relaunches the ROM. On the companion board, [boot both slices] in one session. |
| CP/NET requester | Run the suite after an incremental build. The `share22` and `share3` cases start the clients from their respective disk slices and read `K:HELLO.TXT` through a mapped drive. |
| AVR file handling | The [record I/O regression] checks for extra filesystem operations in the copy loop. To measure throughput on Rev 6, [time a CP/M file copy]. |
| System timer | The `clock` replay verifies polling with interrupts disabled, advancing tick and seconds counters, and that `TIMER /Z` clears seconds while ticks keep increasing. `CPUSPD H` leaves the speed at 10 MHz. |
| RTC | The `zsdos-clock` replay boots ZSDOS and installs the DateStamper clock driver using `LDDS`. On Rev 6 with the DS1302 fitted, compare the monitor’s `date` with `WDATE` on CP/M 2.2. |

[RomWBW boot guide]: ../guides/romwbw.md
[test changes in the fork]: ../agent-workflow.md#test-uncommitted-romwbw-changes
[SYSINFO]: ../reference/dma-and-byte-io.md#sysinfo-01h
[cross-platform CI build]: ci-and-releases.md
[monitor loader]: ../../firmware/src/cpm.c
[reset code]: ../../firmware/lib/bus/z80.c
[boot both slices]: hardware-validation.md#romwbw-disk-slices-and-cpnet
[RCZ80_z80ctrl_ram]: https://github.com/jblang/RomWBW/blob/1e61ca4f216d44c2ec36cd2872efb72a7da55b48/Source/HBIOS/Config/RCZ80_z80ctrl_ram.asm
[RCZ80_z80ctrl]: https://github.com/jblang/RomWBW/blob/1e61ca4f216d44c2ec36cd2872efb72a7da55b48/Source/HBIOS/Config/RCZ80_z80ctrl.asm
[HBIOS]: https://github.com/jblang/RomWBW/blob/1e61ca4f216d44c2ec36cd2872efb72a7da55b48/Source/HBIOS/hbios.asm
[wire reference]: ../reference/dma-and-byte-io.md
[Simple serial driver]: https://github.com/jblang/RomWBW/blob/1e61ca4f216d44c2ec36cd2872efb72a7da55b48/Source/HBIOS/sser.asm
[HDSK driver]: https://github.com/jblang/RomWBW/blob/1e61ca4f216d44c2ec36cd2872efb72a7da55b48/Source/HBIOS/hdsk.asm
[SIMRTC driver]: https://github.com/jblang/RomWBW/blob/1e61ca4f216d44c2ec36cd2872efb72a7da55b48/Source/HBIOS/simrtc.asm
[SIMH handler]: ../../firmware/lib/emulation/simh/simh.c
[RTC transfers]: ../../firmware/lib/emulation/simh/clock.c
[z80ctrl timer driver]: https://github.com/jblang/RomWBW/blob/1e61ca4f216d44c2ec36cd2872efb72a7da55b48/Source/HBIOS/z8ctmr.asm
[Timer commands]: ../reference/dma-and-byte-io.md#timer-port-access
[HDSK handler]: ../../firmware/lib/emulation/simh/hdsk.c
[ACIA emulation]: ../../firmware/lib/emulation/simh/acia.c
[Disk-image table]: ../../firmware/lib/emulation/simh/image.c
[z80ctrl SNIOS requester]: https://github.com/jblang/RomWBW/blob/a4157687f590dfcb549e1ddb18bc4afc83f82bb8/Source/CPNET/z80ctrl/snios.asm
[AVR BDOS handler]: ../../firmware/lib/emulation/bdos/bdos.c
[SNIOS replies]: ../reference/dma-and-byte-io.md#romwbw-snios-replies
[Standalone ZSDOS]: zsdos-runtime.md#follow-a-call-5-read
[BDOS cache]: ../../firmware/lib/emulation/bdos/cache.c
[record I/O regression]: firmware-build.md#cpm-record-io-regression
[time a CP/M file copy]: hardware-validation.md#time-a-cpm-file-copy
[requester build]: https://github.com/jblang/RomWBW/blob/1e61ca4f216d44c2ec36cd2872efb72a7da55b48/Source/CPNET/Makefile
[image build]: https://github.com/jblang/RomWBW/blob/1e61ca4f216d44c2ec36cd2872efb72a7da55b48/Source/Images/Makefile
[PlatformIO build]: ../../firmware/scripts/romwbw.py
[boot replay]: host-integration.md#replay-a-boot
