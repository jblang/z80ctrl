# Memory-wait debugging

**Open · 2026-12-17.** Deferred until logic analyzer traces are available. No
work has started.

**Next.** Capture bus handoffs with memory waits on. Use a Rev 6 board with the
CPU/RAM/RTC board, the AVR's hardware clock running and J4 set to all I/O
addresses. Set `MWAIT` on the MCP23S17 and capture `CLK`, /WAIT, /MREQ, /IORQ,
/RD, /WR, /BUSREQ, /BUSACK and /M1 at a slow clock and at 10 MHz.

The [full plan] has more detail on the shared code and register settings.

## Original plan

The monitor normally steps the Z80 by controlling its clock. It can't do that
when another board supplies the clock. If z80ctrl holds the Z80 in a wait state
at each memory request instead, the debugger can work with a running clock.

Starting from `6f6b567`, prove the wait circuit on Rev 6 with its own clock.
Then add an `mwait` debugger mode behind a `FEAT_MWAIT` build option, without
changing `run` or I/O handling. Look at external clocks on Rev 6 and Rev 4
last.

It may also be the only way to speed up wide breakpoints on Rev 6. The upper
address byte is behind an SPI expander there. The [software-clock
debugger][debugger] reaches about 676–967 kHz on ranges under 256 bytes, not
counting serial output, but only about 195 kHz on wider ones.

You need:

- A Rev 6 board and the CPU/RAM/RTC board or compatible SRAM. A Rev 4 board is
  needed only for its own trial.
- A logic analyzer on the control and clock lines, and an external RCBus clock
  for the later trials.
- Disposable media for DMA and disk checks.

## How the wait circuits work

| Revision | Memory wait circuit | Proposed `FEAT_MWAIT` default |
| --- | --- | --- |
| Rev 6, and Rev 5 if built | `MWAIT` is active high on expander pin `GPA7`. The AVR reads /WAIT on `PB1`. /BUSREQ releases both I/O and memory waits. | On |
| Rev 4 | `MWAIT` is active low on `PD6`, connected by [J9] pins 2–3. The AVR can't read /WAIT. /BUSREQ releases only I/O waits. | On for external clocks once proved. Off for the internal clock, which also needs `PD6`, and an error if forced on. |
| Rev 3 | None. Its flip-flop holds only I/O requests. | Off, and an error if enabled |

**Rev 6.** While `MWAIT` is high, every /MREQ pulls /WAIT low. Asserting
/BUSREQ releases the wait so the Z80 can finish its cycle and acknowledge. The
AVR can leave `MWAIT` on for a whole session and step with /BUSREQ, which saves
an SPI write on every cycle. /WAIT looks the same for a memory wait, an I/O
wait or a wait from another board, so check the bus signals before handling it.

**Rev 4.** A memory wait needs an external clock, because `PD6` can't drive
both `CLK` and `MWAIT`. Since the AVR can't read /WAIT, detect a wait from
/IORQ on `PB1` or /MREQ on `PB2`, and refresh from /RFSH on expander pin
`GPB1`. To release it, assert /BUSREQ and raise `PD6` until /BUSACK goes low.
Whether `PD6` can go low again in time for the next memory cycle is the open
question.

See the [circuit history], the [Rev 6][Rev 6 schematic], [Rev 4][Rev 4
schematic] and [Rev 3][Rev 3 schematic] schematics and the [Z80 bus request
timing].

## Hardware bring-up

### Phase 1: Rev 6 with the AVR clock

1. Remove any other source of /WAIT. Clear the `MWAIT` latch before making
   `GPA7` an output and preserve the other expander outputs. Check a cold start
   and an AVR reset with the expander still powered.
2. With the AVR holding the bus, set `MWAIT` high and give the bus back.
   Capture repeated handoffs, first at a slow clock and then at 10 MHz. Record
   `CLK`, /WAIT, /MREQ, /IORQ, /RD, /WR, /BUSREQ and /BUSACK, and /M1 when
   checking fetches and interrupt acknowledges.
3. Run a short program with known fetches, reads, writes and I/O. Find out
   which signals are stable during a wait. Save the address, data and control
   signals **before** asserting /BUSREQ, because that lets the cycle finish.
   Check that:
   - Asserting /BUSREQ releases the wait.
   - The AVR drives the bus only after /BUSACK.
   - The next memory request stops again after the bus is released.
4. Look at refresh separately. A /WAIT pulse during refresh may have different
   timing from a held memory read.

### Phase 2: external clocks

1. Repeat the Rev 6 capture with an external oscillator. `PD6` must stay high
   impedance from power-on.
2. On Rev 4, move J9 to pins 2–3 and set `PD6` high before making it an output.
   Capture /RFSH and `PD6` with the other signals. Check that the handoff works
   and that the very next memory cycle stops, without stopping twice on one
   cycle or missing back-to-back fetches. Turn the feature on by default only
   if this is reliable.

## Monitor design

In a build with the internal clock, `mwait on` selects memory waits for `debug`
and `step`, `mwait off` returns to the software clock and `mwait` shows the
setting. It lasts for the session. `run` always works with `MWAIT` off. For
external clocks, decide whether to use memory waits automatically or refuse
`mwait off`.

- **Classify the cycle first.** Tell reads, writes, fetches, I/O, refresh and
  interrupt acknowledge apart before handling a request or counting a step.
  Decide what to do when another board keeps /WAIT low.
- **Define a step.** Decide which cycles count and whether the reported cycle
  has finished. Resuming must neither skip a stop nor report it twice. Check
  that a reported write reached memory.
- **Bound the handoff.** Wait for /BUSACK with a timeout before driving the
  bus. On timeout turn `MWAIT` off, release the bus and say whether a reset is
  needed. The halt key, Halt button and reset must keep working.
- **Turn `MWAIT` off on every exit,** so other monitor commands see the usual
  state.
- **Reuse what exists.** Share the breakpoint, watch and opcode matching and
  the I/O dispatcher. Check that the dispatcher's bus handoffs work with the
  clock running.

### Build options

Each image gets one board and one clock path, chosen at compile time through
[bus_rev56.h] or [bus_rev34.h]. With `FEAT_MWAIT=0`, leave out the command, its
state and the debugger branches entirely.

External-clock builds must never drive the clock from `PD6`. Go through every
path that drives it now: reset, bus request and release, wait release and the
debugger. Each needs a bounded wait that notices a stopped clock.

## Finished when

- Captured memory and I/O events match the test program on Rev 6. Stepping and
  fetch breakpoints repeat reliably and the program still runs at full speed
  afterward.
- Host tests cover turning `MWAIT` on and off, cycle classification, /BUSACK
  timeouts, reset and the halt key. A memory request never reaches the I/O
  dispatcher, and ordinary I/O still works.
- Flash and static SRAM are recorded for Rev 6 with the feature on and off and
  for Rev 3. Turning it off costs nothing, and each image contains one board
  and clock path.
- The [conditional code audit] covers builds with and without the feature.
- The command table, feature list, monitor guide and command reference are
  updated. The clock rates, jumper positions, RAM board and traces are recorded
  here.

[bus_rev34.h]: ../../../../firmware/lib/bus/bus_rev34.h
[bus_rev56.h]: ../../../../firmware/lib/bus/bus_rev56.h
[circuit history]: ../../../hardware/classic-design.md#iorq-handling
[conditional code audit]: ../../build-docs.md#audit-conditional-code
[debugger]: ../complete/firmware/debugger-optimization.md#outcome
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/firmware-features/mwait-debugging.md
[J9]: ../../../reference/classic-jumpers.md#j9-clock-and-wait-selection-on-rev-4
[Rev 3 schematic]: ../../../../hardware/rev3/z80ctrl.pdf
[Rev 4 schematic]: ../../../../hardware/rev4/z80ctrl_schematic_REV4.pdf
[Rev 6 schematic]: ../../../../hardware/rev6/z80ctrl_schematic_REV6.pdf
[Z80 bus request timing]: https://www.zilog.com/docs/z80/z80cpu_um.pdf#page=33
