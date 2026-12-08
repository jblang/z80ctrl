# z80ctrl documentation revamp plan

**Draft.** The tasks below cover the RomWBW and CP/NET portion of the revamp.
Before implementation begins, add the remaining documentation tasks and flesh
out the scope of the broader revamp.

The guest tutorial, library reference, and test guide already cover the native
program interface. The implementation record has the port map, design decisions,
and verification results needed for the protocol reference and setup guide.
[Guest tutorial](guest/README.md) · [Guest library reference](guest/REFERENCE.md) · [Guest test guide](guest/TESTS.md) · [Implementation record](firmware/ROMWBW_CPNET.md)

## Port `0x07` DMA and byte-I/O reference

- Describe the transport and framing. Reading `0x07` resets the frame and
  returns `0x5A`. The guest writes the 16-bit little-endian mailbox address and
  then the command byte. Explain how callers sharing the port serialize access,
  the 64 KiB boundary checks, and which bank must be mapped during a call.
- Document channels 0–3 and their control/data pairs, the `NONE`, `UART`,
  `ACIA`, `IOX`, and `FAT` bindings, Quadrant 0 defaults, and the Altair
  aliases at `0x10–0x13`. Explain monitor `assign` and `DMA_CMD_CHAN_CFG`,
  including dynamic port protection, relocation, reset behavior, and channel 3
  starting unassigned. [Channel definitions](firmware/lib/emulation/channel.h)
- Give every command its opcode, mailbox byte layout, input and output fields,
  flags, and status or error codes. Use the current firmware definitions and
  cross-check the guest constants. Include short Z80 examples for framing and
  byte-channel I/O. Assemble and run the examples as part of the documentation
  review. [Firmware DMA definitions](firmware/lib/emulation/dma.h) · [Guest assembly library](guest/z80ctrl.asm)

| Opcodes | Coverage |
| --- | --- |
| `0x00–0x04` | Disk init, info, read, and write, plus floppy info. Cover `dma_disk_mailbox_t`, `/ROMWBW/DISKS.CFG`, the `HD0.IMG` through `HD3.IMG` fallback, floppy byte count, and write protection. |
| `0x10–0x13` | System info, clock divider, baud, and `.PRG` arguments. Include the 5-bit RomWBW `SER_BAUD*` codes. |
| `0x14–0x15` | CP/NET mount, unmount, and info. Cover `cpnet_mount_mailbox_t`, `CPNET_*` flags, and how relative paths, `.` and `..` resolve. |
| `0x16–0x17` | Get and set the 50 Hz system timer. Cover `dma_timer_mailbox_t`, `DMA_TMR_F_*` flags, tick frequency, seconds, and subticks. |
| `0x18–0x19` | Channel configuration and info with `channel_mailbox_t`. |
| `0x20–0x25` | RTC time read and write, NVRAM byte read and write, and direct IOX register access. |
| `0x30–0x41` | `FAT_CMD_OPEN` through `FAT_CMD_GETFREE`, `fat_mailbox_t`, `fat_stat_t`, the `FA_*`, `AM_*`, and `FR_*` values, four file handles, two directory handles, and mounted-image cluster protection. |
| `0x50` | `BDOS_CMD`, `bdos_mailbox_t`, supported calls, the 8 KiB disk parameter block and allocation vector, and the `A:` and `netmount`ed `B:`–`H:` mapping. |
| `0xC0–0xC1` | CP/NET DMA send and receive, `cpnet_msg_t`, and supported CP/NET 1.2 and 3.0 functions. |

See the [FatFs](firmware/lib/emulation/fat.h), [BDOS](firmware/lib/emulation/bdos.h), and [CP/NET](firmware/lib/emulation/cpnet.h) headers for the remaining mailbox definitions.

## RomWBW and CP/NET setup guide

- Cover checking out the fork's `z80ctrl` branch in `guest/RomWBW/`, building
  `RCZ80_z80ctrl` (`MM_Z2`) or `RCZ80_z80ctrl_ram` (`MM_Z80CTRL`), and booting
  with `romwbw [filename]` and `/ROMWBW/DISKS.CFG`. Explain the roles of the
  `z8cdsk`, `z8crtc`, and `z8cser` HBIOS drivers. [RomWBW fork](https://github.com/jblang/RomWBW/tree/z80ctrl)
- Cover `netmount`, `netunmount`, and `netdbg`, the `CPN12Z8C.LBR` and
  `CPN3Z8C.LBR` packages, and the CP/M 2.2 and CP/M 3 client launch commands.
  Use the verified `WDATE` and `RDATE` examples for clock readback.
- Explain standalone `guest/bdos.bin` use and assembly, FAT drive mapping,
  the Quadrant 0 port map, and Rev 6 `J4` `/WAIT` jumper guidance.

## Existing documentation to update

- Summarize RomWBW and CP/NET support and link to the new reference and setup
  guide. [Root README](README.md)
- Add the 8 KiB block geometry, drive mapping, and verification notes to the
  `guest/bdos.bin` section. [Firmware README](firmware/README.md)
- Record the Rev 6 footprint and current `dma`, `fat`, `channel`, `floppy`,
  `cpmfs`, `cpnet`, and `acia` test coverage. [Firmware test report](firmware/test/README)
- Check links, port tables, and mailbox layouts against the firmware and keep
  the tutorial, library reference, and validation guide aligned. [Guest tutorial](guest/README.md) · [Guest library reference](guest/REFERENCE.md) · [Guest test guide](guest/TESTS.md)
