# Four-window mapper

**Open · 2026-12-17.** With a four-window memory mapper fitted, verify that
`debug 0` stops on the first opcode after reset and test the `MM_Z2`
alternate RomWBW ROM. Record the build flags, mapper port and boot results.

The Rev 6 debugger stopped at the first opcode on the stock mapper.
The host models only that mapper. The `BANK_BASE` sources compiled with
AVR GCC, but the firmware has to take the bus after reset to set the
banks on a [four-window module]. Check whether that handoff clocks the
Z80 past the first instruction.

1. Build Rev 6 with `BANK_PORT` omitted and `BANK_BASE` set to the first
   mapper port (`0x78` for ports 78h–7Ch). Record the build and port.
2. Note the current base. Select a 64 KiB window of scratch RAM with
   `base`. Write two NOPs and a HALT with `poke 0 00 00 76` and verify
   the bytes with `dump 0 2`.
3. Clear address breakpoints and watches with `break off` and `watch off`.
   Set `break opfetch` and `watch opfetch 0 2`. Run `debug 0`, then `step`.
   Expect stops at 0000h and 0001h. A first stop at 0001h means the
   debugger missed the first NOP. Record both stops and the disassembly,
   including any mismatch with the bytes in RAM.
4. Clear the test breakpoint and watch and restore the original base.

The [alternate RomWBW ROM] also needs a run on this module. Use the
`MM_Z2` build with matching AVR settings and a disposable copy of the
disk image. Record the device list, disk number and boot results for
CP/M 2.2 and banked CP/M 3.

[four-window module]: ../../romwbw-port.md#boot-and-bank-switching
[alternate RomWBW ROM]: ../../romwbw-port.md#alternate-rom-for-the-four-window-module
