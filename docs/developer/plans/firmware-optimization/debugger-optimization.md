# Debugger optimization

**Open · 2026-12-17.** Keep the software-clock debugger as the default.
Run performance trials after [disk I/O](disk-io-optimization.md) and
[normal execution](iorq-optimization.md). The proposed MWAIT mode has
a separate hardware prerequisite. It can wait until traces are available.

**Next.** Check whether marking [debug_hit](../../../../firmware/lib/bus/z80.c)
inline changes the linked code under the selected flags. If the HEX
is identical, skip board timing for that pair. The earlier gain came
with local `-O2`. Check both the directive and the flags before attributing
the gain to either one.

## Original plan

Improve stepping and breakpoint checks while preserving watch output,
stop locations, hit counts and normal execution. A debugger speedup can
justify more flash than a comparable change elsewhere. Accept a debugger
slowdown for size only if flash is running short. Apply the
[flash budget](firmware-optimization.md#when-to-spend-flash-for-speed)
to any major increase.

The second goal is to investigate debugging with a continuously running
clock. Keep the software trial independent of that hardware work.

## Ranked experiments

Run these on the software clock. All four can use the existing board
and the [same stop and listing checks](#verification). Keep the
[MWAIT proposal](#mwait-proposal) separate.

| Rank | Experiment | Potential payoff | Effort |
| ---: | --- | --- | --- |
| 1 | Inline `debug_hit` | Earlier long steps improved about 19% with local `-O2`. The gain under uniform `-Os` is unknown. | Low. Compare linked images first. |
| 2 | Move watch reporting out of the match checks | Fewer saved registers or calls on unwatched cycles could help every long step | Low. Compare one helper and its callers. |
| 3 | Format instruction bytes with the existing hex writer | Replaces one formatted print per byte on watched instructions | Low. Compare listings byte for byte. |
| 4 | Shorten single-instruction reads | A watched NOP currently fetches 16 bytes. Only the byte loop gets shorter within a page. | Moderate. Check long instructions and ordinary listings. |

1. **Inlining.** Compare the current definition with plain `inline` at
   fixed flags. If GCC leaves the call in place, try `always_inline`
   separately. Skip identical HEX files. Compare all three
   [long steps](#debugger-trials), counted hits and the stack frame.
   Reuse any matching [compiler trial](avr-compiler-flags.md#recheck-inlining-after-flag-changes).
   Drop the hint if it produces no repeatable gain.
2. **Watch reporting.** In [debug_hit](../../../../firmware/lib/bus/z80.c),
   move `bus_log` and the following `uart_flush` into a helper called
   only on a watch match. Keep logging before the breakpoint count
   changes. Check the linked code for fewer saves on a miss. Time an
   unmatched memory watch and a matching watch with a counted break.
   Reject any change to the listing, hit count or stop address.
3. **Hex output.** In [disasm_next_byte](../../../../firmware/lib/util/disasm.c),
   compare the per-byte `printf_P` with [append_hex_byte](../../../../firmware/lib/util/strutil.c)
   and a trailing space. Preserve lowercase digits, padding and output
   order. Compare watched NOP cycles before the final UART drain and
   elapsed time for a full listing at fixed baud. Stop if the saving
   disappears when producing the same output.
4. **Watch reads.** Try an eight-byte refill only when `disasm_mem`
   starts and ends at the same address. Keep the 16-byte window for
   longer listings. Check the [seven-byte limit and address wrap](../complete/firmware/disassembler-size.md#memory-reads-and-stack-use),
   prefixes and page crossings. Count refills and time watched NOPs
   and prefixed instructions. Drop the extra branch if it slows normal
   listings or fails to improve watches.

## Software-clock debugger

### Current baseline

Three [diagnostic runs](debugger-optimization/diagnostics.csv) on
`f115218` averaged 1,836.0 AVR cycles per
single step, 796.1 per counted hit and 9,504.1 per watched NOP. Each
run checked 16 steps, 128 hits in groups of eight and 16 watches.
The watch case includes formatting and queueing the listing and ends
before the final UART drain. The diagnostic uses 327 bytes of local
arrays during the test. Peak stack use remains unmeasured.

### What the earlier inline trial measured

The original uniform `-Os` build and the same build with only
`debug_hit` marked `inline` produced identical HEX files
(`cbeb0bb5e55d`). Compiling `bus/io.c` and `bus/z80.c` at `-O2`
changed that result. The regular image went from `b6c96243db0c`
to `46eb91c3e528`. This is why a fresh comparison under the selected
flags matters.

The [stepping samples](debugger-optimization/stepping.csv) give five
board runs per case. Compare `test-local` with `test-onlyinline` for
the two columns below. Both use the same two local `-O2` overrides.
`test-enabled` also checks for enabled read ranges. The first three
rows below give mean milliseconds per monitor command. The rest give
mean AVR cycles per operation. Keep these earlier trials separate
from the [current runs](firmware-optimization.md#supporting-evidence).

| Test | Original | Inline `debug_hit` |
| --- | ---: | ---: |
| `step 4096`, opcode fetch | 136.292 | 110.652 |
| `step 4096`, memory read | 139.556 | 113.002 |
| `step 4096`, unmatched read watch | 136.314 | 110.501 |
| Single step | 1,822.0 | 1,812.0 |
| Counted hit | 774.59 | 662.25 |
| Watched NOP | 9,542.2 | 9,526.4 |

### Debugger trials

At base zero, run `fill 1000 2000 00` and `poke 2001 76` in scratch
RAM. Clear all breakpoints and watches between cases. Use
`break opfetch 1000 2000` and `watch opfetch 2000` for the first
case. Replace `opfetch` with `memrd` for the second. For the third,
use the first case with an additional `watch memrd 3000`.
Run `debug 1000` before timing each `step 4096`. Require exactly
one break at 2000h of the expected type.

**Deferred.** With local `-O2`, five diagnostic runs per build showed
that marking `debug_hit` inline cut the three long step times by
18.8–19.0% and counted hits by 14.5%. The regular build grew from
82,636 to 82,738 flash bytes (+102) with 3,867 static SRAM bytes (+0).
The debugger loop's frame grew from 20 to 38 bytes. This still needs
regular firmware verification if revisited. Drop the separate test
for enabled read ranges. It slowed the two memory watch cases by
2.9% and 4.6%.

### Verification

Compare one change at a time. For distinct images, [rehearse on the
host](firmware-optimization.md#run-the-benchmarks-on-the-host-first),
then repeat the same cases on the board. Check the exact watch listing,
[GREET stops and disassembly](../../hardware-validation.md#breakpoints-and-watches),
resuming after a breakpoint, the halt key and a normal run after debug.
Time the long cases on regular firmware and check flash, static SRAM
and the deepest call chain. Compare with the [regular flag trials](avr-compiler-flags.md#local-optimization-of-the-bus-modules)
only when the build and workloads match.

## MWAIT proposal

**Deferred.** The memory-wait circuit limits this part of the plan to
the boards described below. No analyzer is needed for the software
experiments. Leave the proposed commands and external clock support
out of the existing debugger until hardware bring-up succeeds.

The monitor normally single-steps the Z80 by controlling its clock.
If another board supplies the clock, the Z80 could still stop at each
memory request if z80ctrl held it in a wait state. The idea is to try
this on Rev 6 with its own hardware clock running first, then try an
external clock.

Rev 5 has the same wait circuit and could use the same firmware once
it's been checked on hardware. Rev 4 used J9 to route an AVR pin to
a different memory-wait circuit, so this plan covers Rev 5 and Rev 6.

### How the wait circuit works

On Rev 5 and Rev 6, `MWAIT` is an active-high output on pin GPA7 of the
MCP23S17. While `MWAIT` is high, an asserted `/MREQ` can pull the shared
`/WAIT` line low. The AVR reads `/WAIT` on PB1. Asserting `/BUSREQ` releases
the wait generated by z80ctrl, so the Z80 can finish the current machine
cycle and acknowledge the bus request. This lets the AVR leave `MWAIT`
enabled during debugging and use `/BUSREQ` to release each wait, saving an
SPI write on each step. The firmware already has `MWAIT_HI` and `MWAIT_LO`
definitions. It currently initializes the pin as an output and has no
debugger mode that uses it.

The AVR sees the same `/WAIT` level for a memory wait, a J4-selected I/O
wait, or a wait asserted by another board. The normal run loop currently
uses a low `/WAIT` to enter the I/O dispatcher. A debugger with `MWAIT`
enabled must check the request type before it calls that dispatcher.

- [Classic I/O and memory wait circuit history](../../../hardware/classic-design.md#iorq-handling)
- [Rev 6 schematic](../../../../hardware/rev6/z80ctrl_schematic_REV6.pdf)
- [Rev 5 and Rev 6 bus signal definitions](../../../../firmware/lib/bus/bus_rev56.h)
- [Z80 bus request and acknowledge timing](https://www.zilog.com/docs/z80/z80cpu_um.pdf#page=33)

### Rev 6 bring-up

1. Start with the companion SRAM board, the AVR's hardware clock, and J4
   set to All I/O addresses. Keep any other source of `/WAIT` out of this
   first test so the trace shows which waits come from z80ctrl.
2. Explicitly clear the expander's `MWAIT` output latch before configuring
   its pin as an output. Preserve the other expander outputs. Check both a
   cold start and an AVR-only reset with the expander still powered.
3. With the AVR holding the bus, set `MWAIT` high and give the bus back to
   the Z80. Capture `CLK`, `/WAIT`, `/MREQ`, `/IORQ`, `/RD`, `/WR`,
   `/BUSREQ`, and `/BUSACK` across repeated handoffs. Capture `/M1` as well
   when checking opcode fetches and interrupt acknowledges. Check at a
   slow clock first, then at the normal 10 MHz setting.
4. Use a short test program with known opcode fetches, memory reads and
   writes, and I/O. While the Z80 is held in a wait, check which address,
   data, and control signals are stable enough to capture. Save a snapshot
   before asserting `/BUSREQ` when the debugger needs to describe the
   cycle. Check that asserting `/BUSREQ` releases the wait and that the AVR
   only drives the bus after `/BUSACK` confirms the handoff. With `MWAIT`
   still enabled, release the bus and check that the next qualifying
   request can stop again. Observe refresh separately. A `/WAIT` pulse
   during refresh may have different timing from a stretched memory read.

### Monitor integration

Keep the existing software-clock debugger as the default. Give the
memory-wait debugger an explicit, session-local setting. A proposed
`mwait on` selects this mode for `debug` and `step`, `mwait off` selects
the software-clock debugger, and `mwait` displays the current setting.
`run` uses the normal execution path with `MWAIT` low. Report that the
mode is unavailable on boards without the Rev 5/6 circuit.

- Use `/MREQ`, `/IORQ`, `/RD`, `/WR`, and `/M1` to distinguish memory
  reads and writes, opcode fetches, I/O, refresh, and interrupt
  acknowledge. Qualify the snapshot before using it to dispatch an I/O
  request or count a step. Establish which requests give a stable stop
  on the bench and how to handle short or unclassified waits. The AVR
  has no readback of the J4 position, so the debugger's criteria for
  servicing an I/O wait must agree with the documented jumper setting.
  A wait asserted by another board can remain low even after z80ctrl
  releases its own wait, so verify how the debugger responds to that
  case.
- Reuse the existing I/O dispatcher for z80ctrl's I/O and DMA services
  and keep those requests distinct from memory waits. Audit its bus
  handoff calls for use while the clock is running. Share the debugger's
  existing breakpoint, watch, and opcode classification logic where the
  captured cycle provides the same information. Define what a `step`
  counts, which cycles the hardware can observe, and whether the
  reported cycle has completed when the monitor returns. Check that
  resuming neither skips nor reports the same stop twice. Test writes
  for both the reported value and their actual effect in memory.
- Add a bounded bus handoff for the continuously clocked path. Wait for
  `/BUSACK` to assert before driving address, data, or control lines,
  and release those lines before giving the bus back. On timeout, leave
  the AVR's bus drivers inactive and report whether a reset is needed.
  Keep the halt key, Halt button, and reset checks responsive while
  waiting for a bus event or acknowledge.
- Clear `MWAIT` on every exit, including a breakpoint, halt, reset,
  timeout, and transition to `run`. Check that commands such as memory
  examine, write, and disassemble see the normal monitor state when the
  debugger returns control. Re-entering `debug` or `step` can arm
  `MWAIT` again for the next session.

- [Debugger and run loops](../../../../firmware/lib/bus/z80.c)
- [Bus ownership helpers](../../../../firmware/lib/bus/bus.c)
- [I/O and DMA handoff](../../../../firmware/lib/bus/io.c)

### External clock support

On Rev 5 and Rev 6, the AVR clock pin is wired to the bus clock. Select
external-clock operation before firmware initialization would configure
that pin as an output. Use a build-time selection for the first test.
Keep the pin high impedance and the clock timer disconnected throughout
that mode. A monitor command issued after a normal boot comes too late
to prevent two clock outputs from driving the line.

Audit the clock drives in reset, bus acquisition and release, the I/O
dispatcher, and the debugger. In external-clock mode, those paths must
use the supplied clock. For example, reset must hold the Z80 in reset
for the required number of observed clock cycles, and a bus handoff
must wait for `/BUSACK` while the external clock runs. Check timeout
behavior with a missing or stopped clock. Confirm that returning to the
prompt or changing debugger settings leaves the external clock under its
original source's control.

### Verification and documentation

- Add host cases for `MWAIT` initialization and cleanup, request
  classification, and bus-acknowledge timeout. Exercise transitions
  between `run`, `debug`, and `step`, including reset and the halt key.
  Verify that a memory request never reaches the I/O dispatcher and
  that the ordinary I/O and DMA paths still run with `MWAIT` off.
- Follow the firmware build and host test guide. On hardware, compare
  the memory and I/O events against the test program, exercise repeated
  stepping and an opcode breakpoint, and verify a full-speed guest run
  after leaving the debugger. Use disposable media for DMA or disk
  checks. Record the supported clock rates, board revision, J4 position,
  RAM board, and analyzer results when reporting the test. Run the
  same handoff checks with an external clock before documenting that
  configuration as supported.
- When the monitor setting is implemented, update the command table,
  dispatcher mock, monitor guide, and command reference together.
  Document the tested clock configuration, J4 requirements, how to leave
  the mode, and what a breakpoint or step means when the clock keeps
  running.

- [Firmware builds and testing](../../firmware-build.md#build-rev-6)
- [Clock and bus timing](../loose-ends.md#clock-and-bus-timing)
- [Monitor command table](../../../../firmware/src/cli_commands.h)
- [Monitor command dispatch mock](../../../../firmware/test/cli_mock_test.c)
- [Monitor debugging guide](../../../guides/monitor.md#debugging)
- [Monitor command reference](../../../reference/monitor-commands.md#execution-and-debugging)
