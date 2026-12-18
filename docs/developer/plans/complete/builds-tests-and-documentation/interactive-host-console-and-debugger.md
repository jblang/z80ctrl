# Interactive host console and debugger

**Complete · 2026-12-16.** The [interactive target] booted CP/M 2.2
and banked CP/M 3 in one Linux terminal session. The host and a stock
Rev 6 board stopped on the first opcode, stepped through GREET and
reported the same ACIA reads and writes.

## Goal and scope

The [integration harness] could already boot RomWBW twice, but a script
supplied every keystroke. The goal was to try that sequence by hand.
The monitor and guest had to share the terminal, RAM, bank selection
and writable FAT image. A halt key had to return control to the monitor
without disturbing the next command. The existing tests still needed to
run unattended with their time limits.

The work started at `21f1fc1`. Trying `debug` at the prompt exposed
a gap in the host model. It could run a guest but stopped before the
first clock pulse when the debugger tried to step. Extending the
console to support the debugger led to a change of CPU model. The
new model exposed firmware defects in bus sampling and reset. A
comparison with Rev 6 uncovered a third defect in I/O tracing.

## Sharing a terminal and disk

### Monitor and guest input

The [launcher] gives the host executable direct access to the terminal.
The host prints the firmware banner and calls [`cli_start`][monitor].
The help hint and any `/AUTOEXEC.Z8C` commands precede the first prompt.
The firmware line editor handles input and the usual dispatcher runs
the commands. Scripted tests can still dispatch commands directly.

The [keyboard adapter] feeds bytes through the UART0 receive interrupt.
At the prompt, Ctrl+C cancels a line. During a monitor listing it stays
queued until the next prompt. While the Z80 runs, Ctrl+C and
Ctrl+backslash go to the guest. The configured halt key, normally Ctrl+],
returns to the monitor. The host-only `quit` command ends the session
without reserving another control key.

Live sessions have no [scripted time or cycle limits]. The adapter
keeps the last 32 opcode fetches for diagnostics. The history length
stops at 32 and the write position wraps independently. This keeps a
long session from mistaking counter rollover for the first fetch after
reset and asserting that the program counter must be zero.

### Files and session lifetime

The launcher seeds a writable 64 MiB FAT image from the staged card or
`Z80CTRL_CARD`. The default image lasts one session. `Z80CTRL_IMAGE`
selects a persistent image that reopens with fresh RAM. Two simultaneous
mounts could cache different copies of the same FAT directory and lose a
write. The launcher locks the image while populating it. The
[host executable] acquires its own lock before mounting the image
and holds it until the final close.

Debugger stops leave guest files open for the next step. On `quit` or
EOF the host closes them before unmounting the image. EOF also discards
a partial command. The launcher restores the terminal settings.

The host C library cannot use the AVR's FatFs stream callbacks directly.
The monitor reads script lines from FatFs. A [host stream adapter] lets
`loadhex` and `savehex` use the firmware's Intel HEX reader and writer,
including from a startup script. Extended segment records can select a
16-byte paragraph within a bank. The reset check compares the mapping at
0000h with the start of the containing 64 KiB bank.

## Clocking the Z80

The previous adapter advanced the `chips` core while polling for guest
I/O and acknowledged a bus request immediately. The debugger needs to
observe each edge of the software clock and the handoff between the
Z80 and AVR. We chose Renaldas Zioma's [MIT-licensed RZ80 model] at
`bfdb6a9c68` for its half-cycle stepping and handling of /WAIT, /BUSRQ
and /BUSACK. The [emulator build] uses five upstream C files and a
header without a code generator.

The [host adapter] drives the same pins from the PWM clock for `run`
and the software clock for `debug` and `step`. It checks that the CPU
releases its drivers on /BUSACK and keeps /RD and /WR inactive during
refresh. During port I/O it holds /WAIT until the firmware requests the
bus and checks that the address, strobes and write data stay stable.

A halt key during a port cycle could release /WAIT before the firmware
serviced the request. The host now polls for input on the first opcode
fetch after at least 4,096 cycles. Polling stays active across the
temporary bus requests used to disassemble watched instructions.

## Firmware fixes

### Bus samples

The debugger interpreted the upper address byte as control signals
and vice versa. The [bus driver] now starts the expander's [paired read]
at the port carrying A8 through A15. Revs 5 and 6 read GPIOB then GPIOA.
Revs 3 and 4 read GPIOA then GPIOB. In both cases the low byte supplies
the upper address bits and the high byte supplies the control signals.

### First fetch after reset

Requesting the bus immediately after reset clocked the Z80 past the
first opcode before the debugger was watching. On the stock mapper,
[debug with an address] prepares the reset vector, selects the bank
and configures video while the AVR owns the bus. It then releases the
bus, holds /RESET low for three complete clocks and enters the debug
loop in time for the first M1 read at 0000h.

Ordinary `reset` and `run address` still reclaim the bus after reset.
Without an address, `debug` and `run` resume the current program. The
four-window `BANK_BASE` mapper needs the handoff after reset even for
`debug` so the AVR can set the banks.

### I/O traces

On Rev 6, `watch iord` showed FFh for an ACIA status read even though
the Z80 stored 02h in RAM. Reading the AVR pins immediately after
enabling the outputs could still return the pull-up value. The
[I/O dispatcher] now uses the emulated device's reply for both the
bus and the trace. For external reads and Z80 writes it samples the
bus once and shares that byte with the handler and debugger.

## Linux verification

### Interactive sessions

The [pseudoterminal tests] exercised the launcher and the
[redirected input tests] supplied exact byte sequences to the monitor.

- GREET in the startup script printed its greeting before the prompt.
  Backspace and Ctrl+C worked in the line editor. The guest echoed
  Ctrl+C and Ctrl+backslash. A halt key stopped a watched loop and left
  the next command intact.
- In one session RomWBW booted CP/M 2.2 from `1.0` and CP/M 3 from
  `1.3`. Each accepted `DIR` and Ctrl+C. Ctrl+] returned to the
  monitor. After `break key ^E`, `run` resumed CP/M 3 and Ctrl+E
  stopped it. The packaged suite also passed with the first boot menu
  idle for 103 seconds, beyond the scripted runner's 90-second timeout.
- A second process could not mount an open image. A saved file survived
  reopening it and the source card hashes stayed unchanged. The terminal
  recovered after `quit`, SIGINT, SIGTERM and a failed mount. ACIA output
  survived `quit` and EOF after debugger stops and EOF during execution.
- The tests covered nested scripts, line limits, credits, edited and
  blank `poke` replies and piped input. A 255-byte HEX record ending
  at 2FFFFh survived save, clear and reload. mtools confirmed the record
  bytes. Bad checksums and missing files left the prompt usable. Reset
  with a segment base of 20010h preserved the loaded byte.
- Two runs of `z8ctest spi-mock` in the same session passed the slow
  ADC read and fast 256-byte SPI transfer.

### Debugger and bus coverage

With an opcode breakpoint on every instruction, `debug 1000` stopped
at the reset vector. Successive `c` commands followed GREET through
1000h, 1003h and 1006h to the call target at 1081h.

The [guest tests] check counted steps, prefix and displacement stops,
memory and port watches, DMA completion in the issuing bank, interrupt
modes 0–2, NMI wakeup from HALT and external RESET and NMI. The
[reset mock] verified three complete clocks from both initial clock levels.
A separate check covered the paired read on all four classic board
mappings. The [I/O mock] reproduced the stale FFh pin sample.

Before the keyboard fix, interrupting an ACIA loop lost one of 240
writes or returned FFh for one of 150 status reads. Regression tests
now require all 240 writes and 150 reads of 02h under both clocks.
A separate sweep passed 132 combinations of instruction alignment and
start and resume commands. A forced cycle-counter rollover also preserved
all 240 output bytes.

### Suite results

All 60 host cases passed. The default integration suite passed with GCC
and Clang. The extracted Rev 6 package passed `integration-all`. The
[boot tests] compared the bank and vector at reset with the first fetch
across eleven scenarios, including relaunches and CP/NET reads. All 13
guest binaries matched SjASMPlus and the disassembler matched 694
instructions. A scripted infinite loop stopped at 100 million cycles.

AddressSanitizer and UndefinedBehaviorSanitizer passed for the host
cases and full integration suite. Leak detection was disabled because
the sandbox blocks thread tracing.

## Rev 6 serial tests

AVRDUDE verified the 82,314-byte Rev 6 image built from `21f1fc1` with
the debugger fixes. The board used the mapper at port 78h and ran at
10 MHz (`clkdiv 2`). UART0 ran at 115200 baud.

After `poke abcd 41`, `bus` showed `abcd 41 A` and only `busrq busack`.
An ACIA read at 4110h stored its result at ABCEh. The port watch,
memory watch and RAM dump all showed 02h.

The [GREET walkthrough] stopped silently at 1000h with watches off.
One watched step reached 1003h. Clearing the breakpoints and watches
and resuming produced one greeting. With opcode watches enabled, the
debugger showed the jump at 0000h and the stop at 1000h. The host and
board both showed 24 reads of 02h from port 10h and 24 writes to port
11h spelling `Hello from my program!` followed by CR and LF.

### Bank selection at reset

A fill from FFFEh through 10002h left the expected seven bytes
`55 AA AA AA AA AA 66`, including the two guard bytes. To distinguish
the starting bank from the last bank the monitor accessed, the test
put a program that prints `K` at physical address 20000h and a HALT at
30000h.

```text
z80ctrl:/>base 20000
z80ctrl:/>poke 0 3e 4b d3 11 76
z80ctrl:/>poke 10000 76
z80ctrl:/>run 0
Kz80ctrl:/>
```

The second `poke` left 30000h selected. The `K` confirmed that the
first opcode came from 20000h and the program wrote to ACIA0 at 11h.

### Indexed CB stepping

The Z80 fetches DD and CB on separate M1 cycles and reads the
displacement and final opcode as operands. An opcode breakpoint must
count the whole sequence as one instruction. At bases zero and 20000h
on both the host and board, `debug 0` stopped at 0000h and one `step`
reached the following NOP.

| Bytes at 0000h | Instruction | Stop after one step |
| --- | --- | --- |
| `DD CB 05 46 00` | `bit 0, (ix+5)` | 0004h |
| `FD CB FF 46 00` | `bit 0, (iy-1)` | 0004h |
| `CB 46 00` | `bit 0, (hl)` | 0002h |

After a memory breakpoint on the DD CB displacement at 0002h, `c`
stopped at 0004h. The debugger retained the prefix state across the
stop. The test restored scratch RAM, base zero and the debugger settings.

## Measurements

The Rev 6 comparison used AVR GCC 7.3.0 with the same stock features.
The baseline was `21f1fc1` with local host changes. Static SRAM excludes
stack and heap.

| Resource | Baseline | With debugger fixes | Change |
| --- | ---: | ---: | ---: |
| Flash | 82,248 | 82,314 | +66 bytes |
| Static SRAM | 3,867 | 3,867 | +0 bytes |

The trace fix accounted for 16 bytes of flash over the 82,298-byte
build with the bus and reset fixes. The final host changes left the
Rev 6 image byte-for-byte identical to the one verified on the board.

The emulator comparison used the same monitor code, Linux GCC 16.2.1
and `-O1`. Each timing covers one run of all eleven RomWBW scenarios
with the same extracted card and seed 0, including image copies and
excluding compilation.

| Host executable | Text (bytes) | Data (bytes) | BSS (bytes) | RomWBW |
| --- | ---: | ---: | ---: | ---: |
| chips | 185,837 | 1,009 | 529,240 | 1.25 s |
| RZ80 with bus driver and test hooks | 163,661 | 1,008 | 603,480 | 6.12 s |

## Outcome and remaining verification

The console met the two-boot goal on Linux. RZ80 reduced executable
text and increased static storage and run time. Its bus model made it
possible to run the firmware debugger and [rehearse the board checks]
on a host.

The MinGW cross-build linked on Linux. [Loose ends] tracks the
[macOS host checks], the [Windows host checks] and the
[four-window mapper check]. No
firmware change depends on further hardware traces; see
[on-demand Rev 6 logic-analyzer notes](#on-demand-rev-6-logic-analyzer-notes)
if `bus` reads or reset-to-first-fetch breakpoints ever become
intermittent.

### On-demand Rev 6 logic-analyzer notes

If either Rev 6 check ever becomes intermittent (recording firmware
revision, mapper and clock divider):

- **Incorrect address or control signals:** capture the expander setup
  and SPI read for `bus` after `poke abcd 41` in scratch RAM at base
  zero. Check that the AVR sets `BANK=0` and `SEQOP=1`, and that the
  paired read returns `ABh` from `GPIOB` first, then the control bits
  from `GPIOA`.
- **Missed first instruction:** during [indexed CB stepping](#indexed-cb-stepping),
  trace `CLK`, `/RESET`, `/BUSRQ`, `/BUSACK`, `/M1`, `/MREQ`, `/RD` and
  address lines from both initial `CLK` levels, checking for three
  complete clocks while `/RESET` is low and an opcode fetch at `0000h`
  before `/BUSRQ`. Repeat at base `20000h` on the 512 KiB companion
  board, capturing bank-select outputs and comparing with
  [bank selection at reset](#bank-selection-at-reset).

[interactive target]: ../../../host-integration.md#start-the-monitor
[integration harness]: test-harness.md#outcome
[launcher]: ../../../../../firmware/test/integration/interactive.py
[monitor]: ../../../../../firmware/src/cli.c
[keyboard adapter]: ../../../../../firmware/test/integration/console.c
[scripted time or cycle limits]: ../../../host-integration.md#investigate-a-failure
[host executable]: ../../../../../firmware/test/integration/main.c
[host stream adapter]: ../../../../../firmware/test/integration/ihex.c
[MIT-licensed RZ80 model]: ../../../host-integration.md#how-the-host-runs-a-guest
[emulator build]: ../../../../../firmware/test/integration/rz80.c
[host adapter]: ../../../../../firmware/test/integration/board.c
[bus driver]: ../../../../../firmware/lib/bus/bus.c
[paired read]: ../../../../../firmware/lib/iox/mcp23s17.c
[debug with an address]: ../../../../../firmware/lib/bus/z80.c
[I/O dispatcher]: ../../../../../firmware/lib/bus/io.c
[pseudoterminal tests]: ../../../../../firmware/test/integration/test_terminal.py
[redirected input tests]: ../../../../../firmware/test/integration/test_interactive.py
[guest tests]: ../../../../../firmware/test/integration/guests.py
[reset mock]: ../../../../../firmware/test/bus_reset_mock_test.c
[I/O mock]: ../../../../../firmware/test/io_mock_test.c
[boot tests]: ../../../../../firmware/test/integration/romwbw.py
[GREET walkthrough]: ../../../../guides/monitor.md#debugging
[rehearse the board checks]: automated-rev6-validation.md#host-verification
[Loose ends]: ../../loose-ends/README.md
[macOS host checks]: ../../loose-ends/macos-host-checks.md
[Windows host checks]: ../../loose-ends/windows-host-checks.md
[four-window mapper check]: ../../loose-ends/four-window-mapper.md
