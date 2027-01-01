# Interactive host console and debugger

**Complete · 2026-12-16.** The [interactive target] booted CP/M 2.2 and
banked CP/M 3 in one Linux terminal session. The host and a stock Rev 6
board stopped on the first opcode, stepped through GREET and reported the
same ACIA reads and writes.

The work also fixed three debugger defects in the firmware, at a cost of 66
flash bytes. The [full plan] has more detail on the host implementation.

## Outcome

The console met the two-boot goal. Replacing the CPU model made it possible
to run the firmware debugger and [rehearse the board checks] on a host. The
new model has a smaller executable, uses more static storage and runs the
RomWBW tests more slowly.

The [macOS checks] passed on December 17. The [Windows checks] and
[four-window mapper] are still open. The firmware fixes need no further
traces unless a check becomes [intermittent](#if-a-check-becomes-intermittent).

## Original plan

The [integration harness] could already boot RomWBW twice, but a script
supplied every keystroke. The goal was to do the same by hand. Monitor and
guest had to share the terminal, RAM, bank selection and writable FAT image.
A halt key had to return to the monitor without disturbing the next command.
The existing tests had to keep running unattended with their time limits.

The work started at `21f1fc1`. Trying `debug` at the prompt showed that the
host model stopped before the first clock pulse. Supporting the debugger led
to a new CPU model, which exposed defects in bus sampling and reset. A
comparison with Rev 6 uncovered a third defect in I/O tracing.

## Host design decisions

- **Keys.** The [keyboard adapter] feeds bytes through the UART0 receive
  interrupt. Ctrl+C and Ctrl+backslash reach a running guest. The host-only
  `quit` command avoids reserving another control key.
- **Halt key.** A halt during a port cycle could release /WAIT before the
  firmware serviced the request. The host now polls for input on the first
  opcode fetch after at least 4,096 cycles. Polling has to continue across
  the short bus requests that disassemble watched instructions.
- **Long sessions.** Live sessions have no cycle limit. The history of 32
  opcode fetches handles counter rollover, which could otherwise look like
  the first fetch after reset. A forced rollover test preserved all 240
  output bytes.
- **Disk image.** Two mounts could cache different copies of a directory and
  lose a write. The launcher locks the image while filling it, and the [host
  executable] holds its own lock from mount to final close. Debugger stops
  leave guest files open, so `quit` and EOF close them before unmounting.
- **Intel HEX.** The host C library can't use the AVR's FatFs streams. A
  [host stream adapter] lets `loadhex` and `savehex` use the firmware's own
  reader and writer.
- **CPU model.** The `chips` adapter acknowledged bus requests immediately.
  The debugger needs to see each clock edge and the handoff to the AVR. We
  chose the MIT-licensed [RZ80 model] at `bfdb6a9c68` for its half-cycle
  stepping and handling of /WAIT, /BUSRQ and /BUSACK. The [host adapter]
  also checks that the CPU releases its drivers and keeps port signals
  stable.

## Firmware fixes

### Bus samples

The debugger swapped the upper address byte and the control signals. The [bus
driver] now starts the expander's [paired read] at the port carrying A8 through
A15. That is GPIOB on Revs 5 and 6 and GPIOA on Revs 3 and 4. A separate check
covered the paired read on all four board mappings.

### First fetch after reset

Requesting the bus right after reset clocked the Z80 past its first opcode
before the debugger was watching. On the stock mapper, [debug with an
address] now prepares the reset vector, bank and video while the AVR owns
the bus. It releases the bus, holds /RESET low for three complete clocks and
enters the debug loop in time for the first fetch at 0000h.

Ordinary `reset` and `run address` still reclaim the bus after reset. The
four-window mapper needs that handoff even for `debug` so the AVR can set the
banks. Whether it skips the first instruction there is [still
open][four-window mapper].

### I/O traces

On Rev 6, `watch iord` showed FFh for an ACIA status read even though the
Z80 stored 02h. Reading the AVR pins just after enabling the outputs could
return the pull-up value. The [I/O dispatcher] now uses the emulated device's
reply for both the bus and the trace. It samples external reads and Z80
writes once and shares that byte.

## Linux verification

All 60 host cases passed. The default integration suite passed with GCC and
Clang, and the extracted Rev 6 package passed `integration-all`. All 13 guest
binaries matched SjASMPlus and the disassembler matched 694 instructions.
AddressSanitizer and UndefinedBehaviorSanitizer passed. Leak detection was
off because the sandbox blocks thread tracing.

- **Sessions.** One session booted CP/M 2.2 and CP/M 3, returned to the
  monitor and resumed CP/M 3. It also passed with the first boot menu idle
  for 103 seconds, beyond the scripted 90-second limit.
- **Files.** A second process could not mount an open image. Saved files
  survived reopening and the source card stayed unchanged. A 255-byte HEX
  record ending at 2FFFFh survived save, clear and reload.
- **Terminal.** Settings recovered after `quit`, SIGINT, SIGTERM and a
  failed mount.
- **Debugger.** Tests cover counted steps, prefix and displacement stops,
  memory and port watches, DMA completion, interrupt modes 0–2, NMI and
  external reset.
- **Reset.** The [reset mock] verified three complete clocks from both
  initial clock levels. The [boot tests] matched the bank and vector with the
  first fetch in eleven scenarios. The [I/O mock] reproduced the stale FFh.
- **Keyboard regression.** Before the halt-key fix, interrupting an ACIA
  loop lost one of 240 writes or returned FFh for one of 150 reads. The tests
  now require all of them under both clocks. A sweep of 132 combinations of
  instruction alignment and commands also passed.

## Rev 6 serial tests

AVRDUDE verified the 82,314-byte image built from `21f1fc1` with the debugger
fixes. The board used the mapper at port 78h and ran at 10 MHz, with UART0
at 115200 baud.

After `poke abcd 41`, `bus` showed `abcd 41 A` and only `busrq busack`. An
ACIA read at 4110h stored its result at ABCEh. The port watch, memory watch
and RAM dump all showed 02h.

The [GREET walkthrough] stopped at 1000h, stepped to 1003h and printed one
greeting on resume. Host and board both showed 24 reads of 02h from port 10h
and 24 writes to port 11h spelling `Hello from my program!` with CR and LF.

### Bank selection at reset

A fill from FFFEh through 10002h left the expected seven bytes
`55 AA AA AA AA AA 66`, including the two guard bytes. To tell the starting
bank from the last one the monitor used, the test put a program that prints
`K` at physical address 20000h and a HALT at 30000h.

```text
z80ctrl:/>base 20000
z80ctrl:/>poke 0 3e 4b d3 11 76
z80ctrl:/>poke 10000 76
z80ctrl:/>run 0
Kz80ctrl:/>
```

The second `poke` left 30000h selected. The `K` confirmed that the first
opcode came from 20000h.

### Indexed CB stepping

The Z80 fetches DD and CB on separate M1 cycles and reads the displacement
and final opcode as operands. An opcode breakpoint must count the sequence
as one instruction. At bases zero and 20000h on both host and board,
`debug 0` stopped at 0000h and one `step` reached the following NOP.

| Bytes at 0000h | Instruction | Stop after one step |
| --- | --- | --- |
| `DD CB 05 46 00` | `bit 0, (ix+5)` | 0004h |
| `FD CB FF 46 00` | `bit 0, (iy-1)` | 0004h |
| `CB 46 00` | `bit 0, (hl)` | 0002h |

After a memory breakpoint on the DD CB displacement at 0002h, `c` stopped at
0004h. The debugger had kept the prefix state across the stop.

## Measurements

The Rev 6 builds used AVR GCC 7.3.0 and the same stock features. The
baseline is `21f1fc1` with local host changes. Static SRAM excludes stack
and heap.

| Resource | Baseline | With debugger fixes | Change |
| --- | ---: | ---: | ---: |
| Flash | 82,248 | 82,314 | +66 bytes |
| Static SRAM | 3,867 | 3,867 | +0 bytes |

The trace fix accounts for 16 of the flash bytes. The final host changes left
the Rev 6 image identical to the one verified on the board.

The emulator comparison used the same monitor code, Linux GCC 16.2.1 and
`-O1`. Each time covers one run of all eleven RomWBW scenarios with the same
card and seed 0. It includes image copies and excludes compilation.

| Host executable | Text (bytes) | Data (bytes) | BSS (bytes) | RomWBW |
| --- | ---: | ---: | ---: | ---: |
| chips | 185,837 | 1,009 | 529,240 | 1.25 s |
| RZ80 with bus driver and test hooks | 163,661 | 1,008 | 603,480 | 6.12 s |

## If a check becomes intermittent

Record the firmware revision, mapper and clock divider, then capture these
signals on Rev 6.

- **Wrong address or control signals.** Capture the expander setup and SPI
  read for `bus` after `poke abcd 41` in scratch RAM at base zero. Check
  that the AVR sets `BANK=0` and `SEQOP=1`. The paired read should return ABh
  from GPIOB, then the control bits from GPIOA.
- **Missed first instruction.** During [indexed CB
  stepping](#indexed-cb-stepping), trace CLK, /RESET, /BUSRQ, /BUSACK, /M1,
  /MREQ, /RD and the address lines from both initial CLK levels. Look for
  three complete clocks while /RESET is low and a fetch at 0000h before
  /BUSRQ. Repeat at base 20000h with the bank-select outputs and compare with
  [bank selection at reset](#bank-selection-at-reset).

[interactive target]: ../../../host-monitor.md#start-the-monitor
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/builds-tests-and-documentation/interactive-host-console-and-debugger.md
[rehearse the board checks]: automated-rev6-validation.md#host-verification
[macOS checks]: macos-host-checks.md
[Windows checks]: ../../builds-tests-and-documentation/windows-host-checks.md
[four-window mapper]: ../../builds-tests-and-documentation/alternate-hardware-checks.md#four-window-mapper
[integration harness]: test-harness.md#outcome
[keyboard adapter]: ../../../../../firmware/test/integration/console.c
[host executable]: ../../../../../firmware/test/integration/main.c
[host stream adapter]: ../../../../../firmware/test/integration/ihex.c
[RZ80 model]: ../../../host-integration.md#how-the-host-runs-a-guest
[host adapter]: ../../../../../firmware/test/integration/board.c
[bus driver]: ../../../../../firmware/lib/bus/bus.c
[paired read]: ../../../../../firmware/lib/iox/mcp23s17.c
[debug with an address]: ../../../../../firmware/lib/bus/z80.c
[I/O dispatcher]: ../../../../../firmware/lib/bus/io.c
[reset mock]: ../../../../../firmware/test/bus_reset_mock_test.c
[I/O mock]: ../../../../../firmware/test/io_mock_test.c
[boot tests]: ../../../../../firmware/test/integration/romwbw.py
[GREET walkthrough]: ../../../../guides/monitor.md#debugging
