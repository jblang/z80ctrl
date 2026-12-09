# RomWBW and CP/NET implementation record

The z80ctrl port supports RomWBW with CP/M 2.2, ZSDOS, and CP/M 3. Its HBIOS
drivers use programmable byte-I/O channels and a shared port `0x07` for DMA.
Standalone `.COM` and `.PRG` programs use the same firmware services. The
implementation and its Rev 6 acceptance run are complete.
[RomWBW boot guide](../guides/romwbw.md) · [CP/NET guide](../guides/cpnet.md)

## RomWBW checkout and boot

- The RomWBW fork's `z80ctrl` branch lives in the separate, gitignored
  `guest/RomWBW/` checkout. The [build guide](../guides/romwbw.md#build-the-rom-and-disk-image)
  names the source revision and tools. The port follows RomWBW's module, device data block (`DDB`), and
  cascading configuration conventions. [RomWBW fork](https://github.com/jblang/RomWBW/tree/z80ctrl)
- `RCZ80_z80ctrl` uses `MM_Z2` with 512 KiB ROM and 512 KiB RAM.
  `RCZ80_z80ctrl_ram` uses `MM_Z80CTRL` for ROMless 512 KiB RAM. Both use
  `INTMODE = 0`. The firmware monitor command `romwbw [filename]` loads
  `/ROMWBW/ROMWBW.ROM` by default. [Monitor implementation](../../firmware/src/cpm.c)
- `z8cdsk.asm` exposes native block disks. Disk init reloads config-managed
  images from `/ROMWBW/DISKS.CFG`, preserves manually mounted units, and
  falls back to `/ROMWBW/HD0.IMG` through `HD3.IMG` when it cannot open the
  config. Config lines can name a unit and use `ro` for read-only access.
  Relative image paths resolve under `/ROMWBW/`. The `hd1k_cpm22`,
  `hd1k_cpm3`, `hd1k_z3plus`, and `hd1k_combo` images were rebuilt for the
  port. [Disk-image implementation](../../firmware/lib/emulation/diskimg.c)
- `z8cser.asm` exposes `Z8CSER0` and `Z8CSER1` as polled serial units backed
  by channels 0 and 1. HBIOS `MODE` baud changes use opcode `0x12` and the
  RomWBW baud codes. `z8crtc.asm` exposes HBIOS clock calls, ZSDOS
  timestamps, and `NVSW` boot switches through the AVR RTC driver. The
  DS1302 supplies 31 bytes of NVRAM and the DS1306 supplies 96. Under CP/M
  2.2, `WDATE` reads through HBIOS. `RTC.COM` accesses a directly attached
  DS1302 on the RCBus RTC port.
- HBIOS calibrates `CB_CPUKHZ` from firmware system info and implements
  `CPUSPD` through the clock divider. The AVR's 100 Hz timer hook supplies
  50 Hz system ticks to the RomWBW timer and seconds calls. The clock
  protocol on port `0x07` also exposes IRQ control flags. [DMA declarations](../../firmware/lib/emulation/dma.h)

## Z80 port assignments

| Port(s) | Use |
| --- | --- |
| `0x00–0x01` | Channel 0 control/data, UART0 console |
| `0x02–0x03` | Channel 1 control/data, UART1 auxiliary |
| `0x04–0x05` | Channel 2 control/data, MCP23S17 at address 1 |
| `0x07` | Unified DMA |
| `0x08–0x0A` | Altair 88-DISK status, control, and data |
| `0x0B–0x0F` | Available by default. Former file DMA (`0x0B`), BDOS and CP/NET DMA (`0x0C`), serial CP/NET (`0x0D–0x0E`), and the SC737-compatible timer (`0x0F`) moved to `0x07`. |
| `0x10–0x13` | Altair 88-2SIO aliases for channels 0 and 1. Control ports `0x10` and `0x12` are read-only by default. |
| `0x40–0x41`, `0x80–0x81` | Legacy ACIA addresses. Software that uses them can bind channels in ACIA mode and assign the addresses explicitly. |
| `0x78–0x7C` | External RomWBW bank-switching hardware (`wbwbank`), with `MM_Z80CTRL` using `0x78`. |
| `0xA9–0xAA` | MSX keyboard column and row when enabled |
| `0xBE–0xBF`, `0xFF` | Optional TMS9918A video and SN76489 sound. The RomWBW configs can use the stock `TMSMODE_COLECO` and `SNMODE_RC` modes. |

Channel 3 starts unassigned. Each channel provides a control/data pair and
supports `NONE`, `UART`, `ACIA`, `IOX`, and `FAT` bindings. DMA can relocate
channel ports while protecting port `0x07` and external devices. The firmware
restores defaults when the guest exits. [Default port mappings](../../firmware/lib/bus/io.c) · [Channel implementation](../../firmware/lib/emulation/channel.c) · [Guest channel reference](../reference/guest-assembly.md#console-and-byte-io)

## DMA and storage design

Use the [DMA and byte-I/O reference](../reference/dma-and-byte-io.md)
for opcode layouts and result values.

- Reading port `0x07` resets framing and returns `0x5A`. A caller then writes
  a little-endian mailbox address and a command byte. Each caller supplies
  the framing sequence and keeps the mailbox and relevant buffers in the
  mapped Z80 address space. The firmware checks for 64 KiB wraparound.
  RomWBW HBIOS handles banking and multi-sector I/O around the single-sector
  `z8cdsk` callback. A floppy CHS seek converts to LBA using the unit's
  geometry and sets bit 31 for HBIOS multi-sector address advancement.
  The firmware masks that bit when checking the block range. [DMA implementation](../../firmware/lib/emulation/dma.c) · [Disk-image implementation](../../firmware/lib/emulation/diskimg.c)
- Block DMA (`0x00–0x04`) and the Altair 88-DISK controller share eight
  disk-image slots. RomWBW uses native 512-byte images. The 88-DISK controller
  retains raw 137-byte `.dsk` access. A dirty sector is flushed before a
  conflicting access, and filesystem writes protect mounted image clusters.
  [Disk images](../../firmware/lib/emulation/diskimg.c) · [88-DISK](../../firmware/lib/emulation/floppy.c)
- Native `.PRG` arguments use `0x13`. The FAT commands at `0x30–0x41` use
  firmware-owned handles, with up to four open files and two directories.
  The mailbox is 12 bytes and the wire-format directory/stat record is 22
  bytes. Guest exit closes open handles. The bundled FatFs configuration
  uses `FF_FS_TINY = 1` and `FF_USE_FASTSEEK = 0`. [FatFs DMA declarations](../../firmware/lib/emulation/fat.h) · [FatFs configuration](../../firmware/lib/fatfs/ffconf.h)
- Standalone `.COM` launches use the `guest/bdos.bin` stub at `0xFA00` and a
  10-byte mailbox on command `0x50`. The firmware uses the current FAT
  directory for `A:` and `netmount`ed directories for `B:`–`H:`, with user
  area 0. Standalone BDOS and CP/NET share `cpmfs.c` and `fcb.c` with an 8 KiB
  block size, 1,024 blocks, four reserved directory blocks, and a 128-byte
  allocation vector. [BDOS stub](../../guest/bdos.asm) · [BDOS declarations](../../firmware/lib/emulation/bdos.h) · [CP/M filesystem declarations](../../firmware/lib/emulation/cpmfs.h)
- CP/NET 1.2 and 3.0 use a half-duplex 261-byte message on DMA send `0xC0`
  and receive `0xC1`. The server is node `00` and can export FAT directories
  as `A:`–`H:`, user area 0. Monitor commands are `netmount`, `netunmount`,
  and `netdbg`. Native guests can use mount and info opcodes `0x14–0x15`.
  The RomWBW fork builds the 8080-compatible DMA SNIOS for `CPN12Z8C.LBR`
  and uses `mkndos3.py` to install it in `NDOS3.COM` for `CPN3Z8C.LBR`.
  [CP/NET engine](../../firmware/lib/emulation/cpnet.c) · [CP/NET declarations](../../firmware/lib/emulation/cpnet.h)
- The [CP/NET setup guide](../guides/cpnet.md) gives the archive
  extraction, client startup, drive mapping, and clock check for each
  CP/M version.

## Rev 6 compatibility details

- Keeping emulated console and disk devices in Quadrant 0 lets `J4` leave
  Quadrants 1 and 2 out of AVR `/WAIT` interception where the external bank
  switch and TMS9918A need to run directly. Keep the Altair aliases and
  standalone `.COM` loader compatible when changing the default map.
- RomWBW's 6850 detection writes Master Reset `0x03` and expects a status of
  `0x00`. It then writes `0x02` and expects `(status & 0x0E) == 0x02`.
  Firmware `TDRE` indicates TX FIFO space. Under RomWBW's ACIA `INTMODE = 1`,
  the driver deasserts RTS when its 32-byte receive ring is half full, and
  firmware gates RX-ready on RTS. The native z80ctrl `z8cser` driver uses
  polled UART mode. [Firmware ACIA implementation](../../firmware/lib/emulation/acia.c)
- Rev 6 `/WAIT` is independent of `/M1`. Interrupt acknowledge cycles can
  therefore enter the AVR I/O handler when the address selects a quadrant
  enabled on `J4`. The open-drain `/INT` line is on an MCP23S17 behind SPI.
  A three-byte transaction takes roughly 6–8 µs at 5 MHz. The default
  `INTMODE = 0` and clear `IRQ_EN` avoid the SPI cost of interrupt edges.
  [Bus definitions](../../firmware/lib/bus/bus.h) · [Z80 run loop](../../firmware/lib/bus/z80.c)

## Verification record

On December 8, 2026, the published RomWBW `z80ctrl` branch pointed to
`be6c515459f5074bfda0ee293c3d31397cb5db44`. Both documented CP/NET archive
targets built from that source in a temporary tree using the existing native
tools. NULU reported adding the DMA `SNIOS.SPR` to the 79,616-byte CP/NET
1.2 library and the patched `NDOS3.COM` to the 108,416-byte CP/NET 3 library.
A clean ROM and disk-image rebuild and a fresh Rev 6 walkthrough are still
open.

### Earlier Rev 6 and emulator runs

- All six AVR peripheral mocks and 21 firmware mocks passed with Clang
  22.1.8 under ASan and UBSan using
  `ASAN_OPTIONS=detect_leaks=0 python3 firmware/test/run_host_tests.py`.
  GPIO and peripheral syntax checks passed for ATmega1284P and AVR128DB64.
  Clean `rev6` builds from the root and `firmware/` matched. Their footprint
  was 87,894 of 131,072 bytes of flash and 3,761 of 16,384 bytes of static RAM,
  compared with the pre-port baseline of 72,432 and 3,084 bytes respectively.
  The build uses `-Wall` with return-type, uninitialized, and incompatible
  pointer diagnostics treated as errors. [Host test runner](../../firmware/test/run_host_tests.py) · [Original baseline](firmware-test-report.md)
- Both RomWBW HBIOS application variants assembled. z80asm and SjASMPlus
  produced ten identical guest binaries matching the checked-in files. All
  58 guest checks passed in the Z80 emulator through the monitor loader with
  a block image, disposable floppy, and simulated serial loopback. The
  disposable FAT image also verified monitor path handling and the `netmount`
  diagnostic for an existing file. Rev 6 confirmed the absolute-path `dir`
  fix. [Guest validation guide](guest-tests.md)
- Earlier Rev 6 runs booted CP/M 2.2, ZSDOS, and CP/M 3. Both CP/NET versions,
  standalone BDOS, the Quadrant 0 assignments, and an Altair/SIMH `cpm2.dsk`
  boot were exercised. The December 7, 2026 acceptance run passed 56 guest
  checks with zero failures, including all eight floppy tests with sector
  restoration. The follow-up `z8ctest block 4` passed all 16 of its checks,
  bringing board coverage to 57 of 58 guest checks across both runs.
  `hello`, `cat`, `ticks`, and `cpmhello` also ran on the board.
- The first RomWBW launch after the block test stopped printing after the
  device table. Reconnecting Minicom reset z80ctrl, and the next launch
  booted CP/M 2.2 from hard disk unit 1, slice 0. The initial stall's cause
  is unconfirmed. Under `INTMODE = 0`, `TIMER` advanced from 2,014 to 2,548
  ticks over about ten seconds. `CPUSPD H` and `CPUSPD F` switched from
  10 MHz to 5 MHz and back. The monitor `date` was confirmed, and consecutive
  CP/NET `RDATE` and HBIOS `WDATE` reads reported 23:31:43 and 23:31:44
  respectively on December 7, 2026.
- Wired UART1 loopback and clock/`NVSW` retention across power loss were
  skipped by choice. The board had no sound or video cards attached, so
  `TUNE` timer mode, `VGMPLAY` with `hbios_tmr`, and expansion jumper checks
  were skipped for this setup.

## Optional follow-up designs

- **50 Hz IM 1 interrupts.** For an opt-in `INTMODE = 1` configuration, the
  previous proposal was to preload `/INT` low with `CTRLX_CLEAR(INTERRUPT)`
  once at `z80_run()` start, then use one direction-write SPI transaction
  per edge. `IRQ_ACK` and guest exit would release the line with `INT_INPUT`.
  A small standalone IM 1 program would set `IRQ_EN` via `0x17`, acknowledge
  from `$0038`, and isolate Rev 6 INTA `/WAIT` behavior before integrating
  the timer with `HB_TIMINT` and the polled `z8cser` driver. The RomWBW tests
  would cover `INTTEST.COM` / `HB_ADDIM1` and CMOS and NMOS `LD A,I` behavior.
- **SIMH/Altair image translation.** A deferred design maps four 128-byte
  records to each 512-byte block in `diskimg.c`, with proposed RomWBW disk
  parameter blocks `MID_SIMH1M` and `MID_ALT315` for the two formats.
  Existing standalone `.dsk` boot remains available through 88-DISK.
- **Repeatable host integration tests.** The prototype FAT-image and
  Z80 emulator runs can become permanent test runners. The design covers
  a disposable FAT image backend, loader tests through `iorq_dispatch`,
  deterministic peripherals, and an execution budget for each guest
  program. [Host integration test plan](../plans/test-harness.md)
