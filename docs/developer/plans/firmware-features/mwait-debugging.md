# Memory-wait debugging

**Open · 2026-12-17.** Deferred until logic-analyzer traces are available.
Gate support on a compile-time `FEAT_MWAIT` option, enabled by default on
every maintained board revision and clock build that can support it (Rev 6
definitely; Rev 4 possibly in external-clock builds; Rev 3 unsupported). Share
the debugger and command logic across supported builds while compiling only
the single hardware and clock path selected for each target image.

**Next.** On a Rev 6 board with the companion SRAM board, the AVR's hardware
clock running and J4 set to All I/O addresses, clear and arm `MWAIT` on the
MCP23S17 and capture `CLK`, `/WAIT`, `/MREQ`, `/IORQ`, `/RD`, `/WR`,
`/BUSREQ`, `/BUSACK` and `/M1` across repeated bus handoffs at a slow clock
and at 10 MHz.

## Original plan

The monitor normally single-steps the Z80 by controlling its clock. If
another board supplies the clock, or if the hardware clock stays running,
the Z80 can still stop at each memory request when z80ctrl holds it in a
wait state. Starting from `6f6b567`, verify the memory-wait circuit on
Rev 6 with its own hardware clock running first, add a compile-time
`FEAT_MWAIT` feature with a session-local `mwait` debugger mode that
preserves normal `run` and I/O dispatch behavior, then evaluate external
clocks on Rev 6 and Rev 4.

[Software-clock debugger optimization](../complete/firmware/debugger-optimization.md#outcome)
is complete and separate; those trials need no logic analyzer or external
clock. Because `ADDRHI` sits behind the MCP23S17 SPI expander on Rev 6,
software-clock low-byte pre-filtering reaches `~676–967 kHz` pure Z80
clock on narrow ranges (`<256 B`) but inherently saturates at `~195 kHz`
on wide ranges (`≥256 B`). Accelerating wide-range breakpoints beyond
`~200 kHz` on Rev 6 therefore belongs in this memory-wait debugging plan.

Required equipment for bring-up: a Rev 6 board (and a Rev 4 board if testing
the `J9` circuit), the 512 KiB companion CPU/RAM/RTC board or compatible
SRAM, disposable SD media for DMA and disk checks, a logic analyzer probing
the Z80 control and clock lines, and an external RCBus clock source for
external-clock trials.

## Compile-time configuration and revision support

Follow the existing feature-switch pattern in
[emulation_config.h](../../../../firmware/lib/emulation/emulation_config.h)
and [avr.ini](../../../../firmware/avr.ini). Enable `FEAT_MWAIT` by default
for every [maintained revision](../../../hardware/known-issues.md) whose
hardware configuration supports memory waits, and allow `-DFEAT_MWAIT=0` to
omit the feature completely when saving flash.

| Revision | Maintained | Hardware wait circuit | `FEAT_MWAIT` default |
| --- | --- | --- | --- |
| Rev 6 (`BOARD_REV == 6`) | Yes | Active-high `MWAIT` on MCP23S17 `GPA7`, `/WAIT` readback on `PB1`, `/BUSREQ` releases both I/O and memory waits | `1` (both internal-clock and external-clock builds) |
| Rev 4 (`BOARD_REV == 4`) | Yes | Active-low `MWAIT` (`U3C` `74HCT02` NOR with `/MREQ`) routed from `PD6` via `J9` (`WAIT`, pins 2–3); no `/WAIT` pin; `/BUSREQ` releases I/O waits only | Evaluate on hardware: `1` in external-clock builds once verified; `0` (`#error` if forced) in internal-clock builds where `PD6` drives `CLK` |
| Rev 3 (`BOARD_REV == 3`) | Yes | `74HCT74` flip-flop (`U3A`) latches `J4`-decoded `/IORQ` only; no `/MREQ` wait path ([Rev 3 schematic](../../../../hardware/rev3/z80ctrl.pdf)) | `0` (`#error` if `FEAT_MWAIT` is enabled) |
| Rev 5 (`BOARD_REV == 5`) | No | Same `GPA7` / `PB1` / NAND circuit as Rev 6 in [bus_rev56.h](../../../../firmware/lib/bus/bus_rev56.h) | Shares the Rev 5/6 header path if built, but Rev 5 is not a maintained target |

### Shared implementation, one active path per build

- **Zero cost when disabled.** When `FEAT_MWAIT == 0` (including Rev 3), omit
  the `mwait` command entry, handler, state and continuous-clock debugger
  branches completely instead of compiling a runtime error stub.
- **Share all revision-independent logic.** Implement `cli_mwait`, exit
  cleanup, cycle qualification, breakpoint and watch matching, prefix state
  tracking, I/O dispatch handoff and bounded `/BUSACK` timeout handling once
  in [z80.c](../../../../firmware/lib/bus/z80.c),
  [bus.c](../../../../firmware/lib/bus/bus.c) and
  [io.c](../../../../firmware/lib/bus/io.c).
- **Compile one hardware and clock path per image.** Select board-specific
  primitives through [bus_rev56.h](../../../../firmware/lib/bus/bus_rev56.h)
  or [bus_rev34.h](../../../../firmware/lib/bus/bus_rev34.h) and select the
  internal-clock vs. external-clock primitives at compile time. Never ship
  runtime board-revision branches or both clock drivers in the same binary:
  1. *Arm and disarm:* `MWAIT_HI` / `MWAIT_LO` on MCP23S17 `GPA7` (Rev 6) vs.
     active-low `PD6` output control (Rev 4 external-clock).
  2. *Wait detection and refresh check:* `!GET_WAIT` on `PB1` plus `CTRLX`
     snapshot and inferred refresh (`!MREQ && RD && WR`) on Rev 6 vs.
     `!(CTRL1_READ & (IORQ | MREQ))` on `PB1`/`PB2` (with `J4` on All I/O
     addresses) plus direct `RFSH` on MCP23S17 `GPB1` on Rev 4.
  3. *Release into `/BUSACK`:* `BUSRQ_LO` alone while leaving `MWAIT` armed
     on `GPA7` (Rev 6) vs. asserting `BUSRQ_LO` and raising `PD6` (`MWAIT`
     inactive) until `/BUSACK` asserts, then re-arming `PD6` low on `BUSRQ_HI`
     (Rev 4). Pair with `CLK_TOGGLE` / hardware PWM in internal-clock builds
     or bounded `/BUSACK` polling in external-clock builds.

## How the wait circuits work

### Rev 6 (and Rev 5 header wiring)

On Rev 5 and Rev 6, `MWAIT` is an active-high output on pin `GPA7` of the
MCP23S17. While `MWAIT` is high, an asserted `/MREQ` pulls the shared `/WAIT`
line low. The AVR reads `/WAIT` on `PB1`. Asserting `/BUSREQ` goes to the
final NAND gate and releases the wait generated by z80ctrl, so the Z80 can
finish the current machine cycle and acknowledge `/BUSREQ`. This lets the AVR
leave `MWAIT` armed throughout a debug session and use `/BUSREQ` to step from
wait to wait, saving an SPI write on every cycle.

The AVR sees the same `/WAIT` level for a memory wait, a `J4`-selected I/O
wait, or a wait asserted by another board. While `MWAIT` is armed, the
debugger must inspect the bus strobes before deciding whether to call
`iorq_dispatch` or handle a memory cycle.

### Rev 4 (external-clock candidate)

On Rev 4 ([Rev 4 schematic](../../../../hardware/rev4/z80ctrl_schematic_REV4.pdf)),
jumper [J9](../../../reference/classic-jumpers.md#j9-clock-and-wait-selection-on-rev-4)
connects AVR pin 20 (`PD6`) either to `CLK` (pins 1–2) or to active-low
`MWAIT` on `U3C` (`74HCT02` NOR with `/MREQ`, pins 2–3, with a 10 kΩ pull-up
`R3` holding `MWAIT` inactive otherwise). Because `PD6` cannot drive `CLK`
and `MWAIT` simultaneously, Rev 4 `MWAIT` requires an external RCBus clock
with `J9` on pins 2–3 (`WAIT`) and `J4` on All I/O addresses.

Unlike Rev 6, `/BUSREQ` on Rev 4 gates only the I/O wait NOR gate (`U3B`) and
does not clear the memory wait gate (`U3C` into `U3D`). Releasing a memory
wait therefore requires asserting `/BUSREQ` and driving `PD6` high so `/WAIT`
releases, allowing the external clock to advance the Z80 into `/BUSACK` low.
Rev 4 also has no `/WAIT` input on the AVR, but `/IORQ` (`PB1`) and `/MREQ`
(`PB2`) are wired directly to `PORTB` and `/RFSH` is wired to MCP23S17 `GPB1`.

- [Classic I/O and memory wait circuit history](../../../hardware/classic-design.md#iorq-handling)
- [Rev 6 schematic](../../../../hardware/rev6/z80ctrl_schematic_REV6.pdf)
- [Rev 4 schematic](../../../../hardware/rev4/z80ctrl_schematic_REV4.pdf)
- [Rev 5 and Rev 6 bus signal definitions](../../../../firmware/lib/bus/bus_rev56.h)
- [Rev 3 and Rev 4 bus signal definitions](../../../../firmware/lib/bus/bus_rev34.h)
- [Z80 bus request and acknowledge timing](https://www.zilog.com/docs/z80/z80cpu_um.pdf#page=33)

## Hardware bring-up

### Phase 1 — Rev 6 with the AVR clock

1. Start with the companion SRAM board, the AVR's hardware clock, and `J4`
   set to All I/O addresses. Keep any other source of `/WAIT` out of this
   first test so the trace shows which waits come from z80ctrl.
2. Explicitly clear the expander's `MWAIT` output latch before configuring
   `GPA7` as an output. Preserve the other expander outputs. Check both a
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
   request stops again. Observe refresh separately: a `/WAIT` pulse during
   refresh may have different timing from a stretched memory read.

### Phase 2 — External clock on Rev 6 and Rev 4 evaluation

1. Repeat the Rev 6 handoff trace with the external-clock build option and an
   external RCBus oscillator, confirming `PD6` stays high impedance from power
   on and `/BUSACK` handoffs succeed across supported frequencies.
2. If a Rev 4 setup with an external clock is available, move `J9` to `WAIT`
   (pins 2–3) and `J4` to All I/O addresses. Preload `PD6` high before
   enabling it as an output. Trace `CLK`, `/MREQ`, `/IORQ`, `/RFSH`, `MWAIT`
   (`PD6`), `/WAIT`, `/BUSREQ` and `/BUSACK`. Verify whether asserting
   `/BUSREQ` before raising `PD6` cleanly hands off to `/BUSACK` and whether
   lowering `PD6` after `/BUSREQ` release catches the very next memory cycle
   without re-triggering on the finishing cycle or missing back-to-back
   fetches. Enable `FEAT_MWAIT` by default for external-clock Rev 4 builds
   only if this timing is reliable.

## Monitor integration

When `FEAT_MWAIT` is enabled in an internal-clock build, keep the existing
software-clock debugger as the default and expose an explicit, session-local
setting: `mwait on` selects memory-wait mode for `debug` and `step`,
`mwait off` selects the software-clock debugger, and `mwait` prints the
current mode. `run` always uses the normal execution path with `MWAIT`
disarmed. (In an external-clock build where software-clock stepping cannot
drive `CLK`, decide whether `debug` and `step` default directly to `MWAIT` or
refuse `mwait off`, while compiling only the external-clock bus primitives.)

- Use the compiled revision primitives (`/MREQ`, `/IORQ`, `/RD`, `/WR`, `/M1`
  and inferred or sampled `/RFSH`) to distinguish memory reads and writes,
  opcode fetches, I/O, refresh, and interrupt acknowledge. Qualify the
  snapshot before dispatching an I/O request or counting a step. Establish
  which requests give a stable stop on the bench and how to handle short or
  unclassified waits, including a `/WAIT` held low by another board after
  z80ctrl releases its own wait.
- Reuse the existing I/O dispatcher for z80ctrl's I/O and DMA services and
  keep those requests distinct from memory waits. Audit its bus handoff calls
  for use while the clock is running. Share the debugger's existing
  breakpoint, watch, and opcode classification logic where the captured cycle
  provides the same information. Define what a `step` counts, which cycles
  the hardware observes, and whether the reported cycle has completed when
  the monitor returns. Check that resuming neither skips nor reports the same
  stop twice. Test writes for both the reported value and their actual effect
  in memory.
- Add a bounded bus handoff for the continuously clocked path. Wait for
  `/BUSACK` to assert before driving address, data, or control lines, and
  release those lines before giving the bus back. On timeout, disarm `MWAIT`,
  leave the AVR's bus drivers inactive, and report whether a reset is needed.
  Keep the halt key, Halt button, and reset checks responsive while waiting
  for a bus event or acknowledge.
- Disarm `MWAIT` on every exit, including a breakpoint, halt, reset, timeout,
  and transition to `run`. Check that commands such as memory examine, write,
  and disassemble see the normal monitor state when the debugger returns
  control. Re-entering `debug` or `step` arms `MWAIT` again when selected.

- [Debugger and run loops](../../../../firmware/lib/bus/z80.c)
- [Bus ownership helpers](../../../../firmware/lib/bus/bus.c)
- [I/O and DMA handoff](../../../../firmware/lib/bus/io.c)

## External clock support

Select external-clock operation at compile time so each build includes only
one clock implementation and configures `PD6` safely before initialization:

- **Rev 6 external clock:** Keep `PD6` high impedance (input, pull-up off) and
  leave Timer2 disconnected throughout the build so the AVR never contends
  with the external oscillator.
- **Rev 4 external clock (`J9` on `WAIT`):** Disconnect Timer2 and dedicate
  `PD6` exclusively to active-low `MWAIT` (preloaded high before setting
  `DDRD`), never toggling it as a clock.

Audit every clock-driving path—reset, `bus_request`, `bus_release`,
`iorq_dispatch` wait release, and the debugger—so external-clock builds
compile bounded waits on the supplied clock (for example, holding `/RESET`
across the required duration or observed cycles and polling `/BUSACK` with a
timeout when the external clock is missing or stopped) while internal-clock
builds retain direct AVR clock control.

## Verification and documentation

- Record linked flash and static SRAM before and after on Rev 6 (with
  `FEAT_MWAIT=1` and `FEAT_MWAIT=0`) and on Rev 3 (`FEAT_MWAIT=0`), confirming
  zero size overhead when disabled and verifying through disassembly/symbols
  that only one board and clock path is linked into each target.
- Extend the [conditional-code Doxygen audit](../../build-docs.md#audit-conditional-code)
  so `rev6`, `rev4`, `minimal` and `optional` cover enabled and disabled
  `FEAT_MWAIT` builds cleanly.
- Add host unit and integration cases for `MWAIT` arm/disarm cleanup, request
  classification, and `/BUSACK` timeout recovery. Exercise transitions
  between `run`, `debug`, and `step`, including reset and the halt key.
  Verify that a memory request never reaches `iorq_dispatch` and that
  ordinary I/O and DMA paths still run with `MWAIT` disarmed.
- On hardware, compare captured memory and I/O events against the test
  program, exercise repeated stepping and opcode breakpoints, and verify a
  full-speed guest run after leaving the debugger. Use disposable media for
  DMA or disk checks. Record the supported clock rates, board revision,
  jumper positions (`J4`, and `J9` on Rev 4), RAM board, and analyzer traces.
- Update the command table, dispatcher mock, feature-flag documentation,
  monitor guide, and command reference together once hardware verification
  passes.

- [Firmware builds and testing](../../firmware-build.md#build-rev-6)
- [Select firmware features](../../../guides/firmware-installation.md#select-firmware-features)
- [Monitor command table](../../../../firmware/src/cli_commands.h)
- [Monitor command dispatch mock](../../../../firmware/test/cli_mock_test.c)
- [Monitor debugging guide](../../../guides/monitor.md#debugging)
- [Monitor command reference](../../../reference/monitor-commands.md#execution-and-debugging)
