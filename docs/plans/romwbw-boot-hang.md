# Reproduce the intermittent RomWBW boot failure

The first question is who stopped making progress after the monitor accepted
`romwbw`. In one run the AVR explicitly returned to the monitor during the
HBIOS banner. In another, the host saw only the command echo for 45 seconds.
Keep separate counts and traces for those two outcomes until evidence ties
them together.

## Evidence to preserve

| Outcome on Rev 6 | Where to find it in the local UART captures |
| --- | --- |
| Unexpected halt-key exit | In `guest/build/network-check/default-boot.log`, the first bare launch ends at `MD0: TYbreaking due to halt key`. The host had set `haltkey ^Y` but had not sent Ctrl+Y during that launch. The next attempt reached the menu despite a NUL in `TYP\0=RAM`. Later halt-key messages following an explicit host `\x19` are expected. |
| Silent relaunch | In `guest/build/board-prep-f37047b/board.log`, find the first boot-menu timeout after leaving banked CP/M 3. The command was echoed, no banner arrived, and Ctrl+Y recovered the monitor. Other attempts in `guest/build/network-check/hardware.log` also stalled before the menu. A serial timeout alone does not locate the Z80 PC. |
| Successful controls | The default-boot capture also has complete boots of CP/M 2.2 and banked CP/M 3. Unit 1 was `Z8CDSK0:`. Both requesters read `K:HELLO.TXT`. The dev.23 ROM reporting both controllers absent is a separate, explained DMA-version mismatch. |

In a later minicom session, resetting z80ctrl with **Ctrl+A**, then **H**
restored operation temporarily. The operator recalled running other
monitor commands before hangs. On one occasion `ls` may have been the
only preceding command. The exact sequence and last output were not
captured. [Serial console and reset](../guides/firmware-installation.md#open-the-serial-console)

Use stock AVR revision `f37047b`, 10 MHz Z80 clock (`clkdiv=2`), the
512 KiB RAM mapper with two 32 KiB windows at port `78h`, and the
dev.24 RAM ROM built from RomWBW `4ac3cc1`. The default-card test used
the stock NETWORK combo image from the changes committed as `63e655c`.
Preserve the raw serial bytes,
host commands and artifacts together before clearing ignored build files.

| Default-card build artifact | SHA-256 before guest writes |
| --- | --- |
| `ROMWBW.ROM` | `25aab6f5a3128dce021d09f5bf4662449500ee7daf2be8f04d6ef97f2ef55a7d` |
| `HD0.IMG` | `fb327a83c60dc8abdd57e5e6f82724ba8683963f5b9a8389eb23d415d415f495` |

## Host replay results

The [host replay](../guides/developer.md#run-the-host-integration-tests)
used the two files with the SHA-256 values above. With seeds 0 and 42,
each run reached eight boot menus across six scenarios. Both runs had
zero unexpected monitor returns and zero timeouts. Each deliberate
Ctrl+Y went through the UART receive interrupt and produced the expected
halt-key return.

Both CP/M versions left the mapper at F0h at the idle prompt. On direct
relaunch the first fetch used 10h, the reset vector began `C3 6C 05`,
and `watch_flag` was clear. The same first fetch occurred after `ls`,
with a queued Ctrl+Y before launch and with alternate starting banks D7h
and 39h. The seeds varied the delay after guest prompts. The monitor
command itself entered through `cli_dispatch`.

The intermittent board failure remains open. Capture the UART bytes around
the final command terminator and compare direct relaunch, DTR reset and
power cycling on Rev 6. The host currently models immediate bus grants
and TX service.

## First host experiment

1. Extend the proposed Z80 runner just far enough to reach the HBIOS boot
   menu. Mount a disposable FAT image containing the exact ROM and disk.
   Invoke the production monitor ROM loader, model the two bank windows,
   and route port I/O through the firmware dispatcher, including UART and
   DMA at `07h`. Use the production halt-key handling at the UART receive
   boundary. A flat 64 KiB CPU smoke test misses the bank handoff.
   [Host integration plan](guest-service-integration-testing.md)
2. Establish a repeatable good boot with `base 0`, `haltkey ^Y`,
   `haltsig halt`, and bare `romwbw`. Require the correct banner, unit
   table and boot prompt. Send a deliberate `19h` once as a positive
   control and confirm the monitor reports the same halt-key exit.
3. From the same reset state and working directory, compare bare `romwbw`
   against `ls` followed by `romwbw`. Wait for the monitor prompt after
   `ls`, leave the input idle after each launch, and record failures per
   attempt for each sequence. Next boot slice 3, reach the CCP, send Ctrl+Y
   at the idle prompt and relaunch. Compare against slice 0 with the same
   sequence. Distinguish a direct relaunch, an AVR reset via serial DTR,
   and a power cycle. Preserve guest RAM and mapper state across transitions
   where the board preserves them.
4. Give each boot a cycle budget and record the seed and input schedule.
   Vary one factor at a time: timing of the final UART byte, pending RX at
   reset, then the bank selected by the previous guest. Count boot prompts,
   unexpected monitor returns and timeouts separately. Save the first failing
   replay and its closest passing control.

## What would distinguish the causes?

| Hypothesis | Decisive observation to look for |
| --- | --- |
| A received byte or stale halt request stops the AVR run loop | Trace host TX, bytes delivered to the AVR RX handler, and every write and clear of `watch_flag`. At an unexpected exit, identify who last set the flag and whether an actual `19h` was received. Track UART direction so a byte printed in the banner cannot be mistaken for input. |
| The guest fetches from the wrong RAM bank on relaunch | At ROM-load completion, reset release and first instruction fetch, compare physical page selection, reset-vector bytes and PC against a good boot. Keep the last mapper writes and the active bank when the traces diverge. |
| The guest or AVR waits indefinitely, or console output alone stops | On timeout, capture the Z80 PC and recent instructions, last port transaction, DMA command and completion status, and last UART TX byte. Determine whether guest instructions still retire, a particular I/O request stays pending, or bytes were produced but never reached the host. |

Keep a bounded event history and dump it on failure. If a seed reproduces
the symptom, minimize the input sequence and make it a regression case
before changing firmware. If host replay stays clean, use the same sequence
on the board with a passive UART capture of TX, RX and DTR. For a silent
stall, add reset, clock, M1 and WAIT to locate the last fetch or bus wait.
A native host build cannot establish AVR interrupt timing or physical bus
behavior on its own. Record the failure rate before and after any fix on
both the reproducer and the board. [Hardware validation guide](../guides/developer.md#validate-on-hardware)
