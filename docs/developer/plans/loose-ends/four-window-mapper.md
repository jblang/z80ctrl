# Four-window mapper

**Open · 2026-12-17.** With a [four-window module] fitted, check that `debug 0`
stops on the first opcode after reset and that the [alternate RomWBW ROM]
boots. Record the build, mapper port and results.

The Rev 6 debugger stops correctly with the stock two-window mapper, which is
the only one the host models. On this module, taking the bus after reset to set
the banks might clock the Z80 past its first instruction.

1. Build stock Rev 6, which detects the module at ports 78h–7Ch. `survey`
   should report `Memory: 512K ROM/RAM (banked)` and `78-7C 512k rom/ram`.
2. Note the current base and select 64 KiB of scratch RAM with `base`. Write
   two NOPs and a HALT with `poke 0 00 00 76` and check them with `dump 0 2`.
3. Clear breakpoints and watches with `break off` and `watch off`. Set
   `break opfetch` and `watch opfetch 0 2`. Run `debug 0`, then `step`. Expect
   stops at 0000h and 0001h. A first stop at 0001h means the debugger missed
   the first NOP. Record both stops and the disassembly.
4. Clear the breakpoint and watch and restore the base.
5. Boot CP/M 2.2 and banked CP/M 3 with the `MM_Z2` ROM and a disposable copy
   of the disk image. Record the device list and disk number.
6. If an SST39SF0x0 flash chip is fitted, optionally rebuild with
   `FEAT_SST_FLASH=1` and check `erase` and `flash`.

[four-window module]: ../../romwbw-port.md#boot-and-bank-switching
[alternate RomWBW ROM]: ../../romwbw-port.md#alternate-rom-for-the-four-window-module
