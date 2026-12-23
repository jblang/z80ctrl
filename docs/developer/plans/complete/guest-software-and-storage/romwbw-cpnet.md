# RomWBW drivers, unified DMA and CP/NET

**Complete · 2026-12-07.** z80ctrl ran RomWBW with CP/M 2.2, ZSDOS and CP/M 3
from disk images on the SD card and shared FAT directories through CP/NET. The
work closed in `3228010`. The optional interrupt timer was left out and
AltairZ80 disk images under RomWBW were deferred.

Most of the interfaces described here have since been
[replaced](#changes-since-completion). For the current design, see [The RomWBW
port]. The [full plan] has the block diagram, every phase and the original
mailbox layouts.

## Outcome

- The `romwbw` command loads a ROM image from the SD card. RomWBW gained
  drivers for z80ctrl disks, serial ports, clock and timer, and two
  configurations: one for a 512K ROM/RAM module and one for 512K of RAM alone.
- One DMA port, 07h, replaced four separate ones. RomWBW, `.COM` and `.PRG`
  programs used the same requests.
- Standalone `.COM` programs and CP/NET clients shared one CP/M file layer on
  FatFs. Both CP/NET 1.2 and 3 worked.

The firmware grew from 72,432 to 87,894 bytes of flash and from 3,084 to 3,761
bytes of static SRAM.

### Decisions

| Decision | Why |
| --- | --- |
| Poll devices with `INTMODE=0` | /INT is on an I/O expander behind SPI. Each change costs a three-byte transfer of about 6–8 µs. |
| Put emulated devices at 00h–3Fh | J4 can then leave the bank switch at 78h and the TMS9918A at BEh out of AVR /WAIT handling. |
| Put every request on port 07h | One interface replaced the separate file, BDOS, serial and timer ports. See the [port history](#port-history). |
| Send CP/NET messages by DMA | It superseded a temporary virtual ACIA. The record doesn't compare their speed. |
| Use native 512-byte images for RomWBW | AltairZ80 `.dsk` images already booted through the emulated 88-DISK controller. Supporting them in RomWBW needed sector translation and new disk definitions. |
| Use one geometry for all CP/M file access: 8 KiB blocks, 1,024 blocks and four directory blocks | It replaced separate 2, 4 and 8 KiB layouts. |
| Keep file handles in the firmware, four files and two directories | Guests pass a handle instead of a raw FatFs object. Handles close when the guest exits. |
| Check writes against mounted images | A FAT write could otherwise change a disk image in use. |
| Leave the bundled FatFs alone, with fast seek off | The rule was to change it only if required. [Disk I/O tests][fast seek] later turned fast seek on. |

### Lessons

- **/WAIT isn't gated by /M1 on Rev 6.** An interrupt acknowledge cycle can
  enter the AVR's I/O handler if the address falls in a range enabled on J4.
- **RomWBW checks for a real 6850.** It writes 03h and expects status 00h, then
  writes 02h and expects `(status & 0Eh) == 02h`. With interrupts on, it drops
  RTS when its 32-byte buffer is half full, so the firmware must hold back
  received bytes.
- **Floppy seeks set bit 31 of the block number.** HBIOS needs the bit to
  advance through multi-sector reads. The firmware must mask it before checking
  the range.
- **`RTC.COM` doesn't use the z80ctrl clock.** It reads a DS1302 attached
  directly to the RCBus RTC port. `WDATE` reads the clock through HBIOS.
- **HBIOS handles banks for a disk driver.** A driver that transfers one sector
  always sees its buffer in the current 64 KiB, so ordinary memory transfers
  work with both bank modules.

### Limits and skipped checks

- The wired UART1 loopback and clock and NVRAM retention without power were
  skipped by choice.
- The board had no sound or video card, so `TUNE`, `VGMPLAY` and the expansion
  jumpers weren't tested.
- The first RomWBW launch after the block test stopped after printing the
  device table. The next one worked after a reset. The cause wasn't confirmed
  here. The later [boot investigation] found a first opcode fault that caused
  silent launches, but nothing links it to this one.

### Changes since completion

| In this plan | Now |
| --- | --- |
| Disk list in `DISKS.CFG`, `HD0`–`HD3.IMG` as a fallback | [Numbered images] `HD0`–`HD7.IMG` |
| CP/NET packets on opcodes C0h and C1h, `netmount` | [Shared BDOS service], `share` and `NETWORK` |
| `bdos.bin` stub | [ZSDOS 1.1 runtime][ZSDOS] |
| Programmable byte channels | Four ACIAs (`bcfd173`) |
| Block disk, timer and RTC requests, and NVRAM | [SIMH devices] and a polled millisecond timer. `db01cd5` removed NVRAM access. |
| Port 07h mailbox | Revision 1 [control interface] on ports 05h and 06h (`27db328`) |

## Original plan

Port RomWBW to z80ctrl, replace the separate DMA devices with one port and add
a CP/NET server for FAT directories. The rules were:

- Keep the monitor commands, standalone `.COM` loading and the Altair disk and
  serial addresses.
- Keep the RomWBW changes in its own tree and follow its conventions, so they
  can be exported as a patch.
- Test every firmware subsystem on the host with sanitizers, using the
  production code.

### Phases

The numbers are those of the final plan. Sizes are Rev 6 flash and static SRAM.

| Phase | Work | Size after |
| --- | --- | --- |
| 0 | Build tools and baseline | 72,432 / 3,084 |
| 1 | Shared disk images, block disk requests, `romwbw` command and first RomWBW boot | — |
| 2 | RTC, NVRAM, clock speed and baud requests with RomWBW drivers | — |
| 3 | CP/M file layer and CP/NET 1.2 and 3 | — |
| 4 | Native file requests and program arguments. Tables moved to flash. | 85,134 / 3,773 |
| 5 | 50 Hz timer moved from port 0Fh to 07h | 85,250 / 3,780 |
| 6 | BDOS and CP/NET moved to port 07h. `bdos.bin` shrank from 1,735 to 1,217 bytes. | 85,194 / 3,697 |
| 7 | Four programmable byte channels and polled serial ports in RomWBW | 87,114 / 3,749 |
| 8 | Guest library, examples and test suites | 87,712 / 3,761 |
| 9 | Interface reference and user guides | — |
| 10, optional | 50 Hz IM 1 interrupts for RomWBW | Not done. [SIMH devices] later tried this and returned to a polled timer. |
| 11, deferred | AltairZ80 images as RomWBW disks | Not done |

The last build before closing was 87,894 / 3,761.

### Port history

| Ports | Use in this plan | Outcome |
| --- | --- | --- |
| 00h–05h | Byte channels 0–2: UART0, UART1 and the I/O expander | Added in phase 7 |
| 07h | All DMA requests | Added in phase 1 |
| 08h–0Ah | Altair 88-DISK | Kept |
| 0Bh | File DMA with raw FatFs objects | Removed in phase 4 |
| 0Ch | BDOS | Moved to 07h in phase 6 |
| 0Dh–0Eh | Virtual ACIA for CP/NET | Removed in phase 3 |
| 0Fh | SC737-style 50 Hz timer | Moved to 07h in phase 5 |
| 10h–13h | Altair 88-2SIO addresses for channels 0 and 1 | Kept |
| 40h–41h, 80h–81h | RC2014 ACIA addresses | Removed in phase 7 to free those ranges on J4 |

## Verification record

### Host

- All six AVR peripheral mocks and 21 firmware suites passed under ASan and
  UBSan with Clang 22.1.8, with leak detection off. Syntax checks passed for
  ATmega1284P and AVR128DB64.
- z80asm and SjASMPlus produced ten identical guest programs. Both RomWBW
  configurations assembled.
- All 58 guest checks passed in the Z80 emulator with a block image, a floppy
  and simulated serial loopback.

### Rev 6

- CP/M 2.2, ZSDOS, CP/M 3 and an AltairZ80 `cpm2.dsk` booted. Both CP/NET
  versions and standalone BDOS worked.
- The December 7 run passed 56 guest checks with no failures, including eight
  floppy tests that restored their sectors. A follow-up `z8ctest block 4`
  passed all 16 checks. Together they covered 57 of the 58.
- With polling, `TIMER` advanced from 2,014 to 2,548 ticks in about ten
  seconds. `CPUSPD` switched from 10 MHz to 5 MHz and back. CP/NET `RDATE` and
  HBIOS `WDATE` agreed to one second.

### Release

On December 8 the published RomWBW branch was at `be6c5154`. Both CP/NET
archives built from it with existing tools. A clean ROM and disk build and a
new board run were still open. The [December 11 board run] later tested the
shared BDOS version. The emulator prototypes became the [host integration
tests].

[boot investigation]: ../firmware/romwbw-boot-hang.md
[control interface]: ../../../../reference/control-interface.md
[December 11 board run]: ../builds-tests-and-documentation/guest-service-board-tests.md#hardware-run-on-2026-12-11
[fast seek]: ../firmware/disk-io-optimization.md#evaluate-fatfs-fast-seek
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/guest-software-and-storage/romwbw-cpnet.md
[host integration tests]: ../builds-tests-and-documentation/test-harness.md
[Numbered images]: romwbw-fat-drives.md#numbered-romwbw-disk-images
[Shared BDOS service]: romwbw-fat-drives.md
[SIMH devices]: ../firmware/simh-pseudo-device.md
[The RomWBW port]: ../../../romwbw-port.md
[ZSDOS]: zsdos-cpnet-fat.md
