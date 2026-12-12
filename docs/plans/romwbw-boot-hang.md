# Reproduce the intermittent RomWBW boot failure

The first question is who stopped making progress after the monitor accepted
`romwbw`. In one run the AVR explicitly returned to the monitor during the
HBIOS banner. In another, the host saw only the command echo for 45 seconds.
Keep separate counts and traces for those two outcomes until evidence ties
them together.

## Where to resume

Both firmware fixes are on `platformio`. Neither has been verified against
the intermittent failures on the physical Rev 6 board. Start with the
[original board results](guest-service-board-tests.md#hardware-run-on-2026-12-11)
and the [next Rev 6 capture](#next-rev-6-capture).

- `9493b85` added the host harness and has the same production firmware as
  the board baseline, `f37047b`.
- `58cb5ec` restricts the halt key to UART0. Its child `de9aeff` adds the
  three-pulse reset fix, so testing `de9aeff` exercises **both** fixes.
  For a reset-only comparison, apply the `de9aeff` change to `9493b85`.
- [CI run 16](https://github.com/jblang/z80ctrl/actions/runs/49008589398)
  passed the nine RomWBW scenarios on Linux, Windows and macOS with
  RomWBW `63e655c`. The two additional cases exercise CP/NET. Use the
  [PlatformIO replay instructions](../guides/host-integration.md#replay-a-boot)
  for the maintained harness. The host still cannot establish the clock
  phase or UART1 input on a failed board launch.

The captures and experimental sources under `guest/build/` are ignored by
Git and exist only in the original checkout. The one-off traces log input
bytes before I/O dispatch, so those values are placeholders. For the actual
UART1 read, see `boot-investigation-fced28f/after-0/aux.trace` under that
directory or `uart-aux.trace` from a current replay.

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

## What the host reproduced

The [host replay](../guides/developer.md#run-the-host-integration-tests)
used the default-card hashes above. The firmware sources in `9493b85`
match `f37047b`. The original six scenarios reached all eight menus for
each of seeds 0 and 42. This included a pending Ctrl+Y before launch,
`ls`, alternate initial banks and both CP/M relaunches.

### Unexpected halt-key exits

The second unsolicited exit in `guest/build/network-check/hardware.log`
followed the disk table at `z80ctrl [RCZ80_z80ctrl_ram]`. Both scripts
were still waiting for the menu. Neither log records the auxiliary RX pin.

The [UART receive handler](../../firmware/lib/avr/avr_uart.c) checked
both channels against the [UART0 halt key](../reference/monitor-commands.md).
The new `aux` case delivers one byte through the UART1 receive ISR at
`MD0: TY`, with UART0 idle. The injection point was chosen to match the
capture. The same input on the board remains unconfirmed.

| Seeds 0 and 42 | Unmodified firmware | UART0-only halt key |
| --- | --- | --- |
| Bare boot | 2 menus in 2 attempts | 2 menus in 2 attempts |
| UART1 receives 19h during the banner | 2 early returns in 2 attempts | 2 menus in 2 attempts |

Before the fix, `watch_flag` rose at cycle 769982, PC 1C5Dh, bank F0h.
The last guest output was `OUT 01h,59h` (Y). After the fix the latch stayed
clear, the guest read 19h from port 03h at cycle 1585104, and the deliberate
UART0 Ctrl+Y stopped execution at the menu. Across all seven scenarios
the updated runner reached 18 of 18 menus with no unexpected returns.

### Silent relaunch

The integration adapter resets the emulated CPU instantly. A separate
[GPIO test](../../firmware/test/bus_reset_mock_test.c) runs the real
[bus reset sequence](../../firmware/lib/bus/bus.c). After bus release,
CLK can be high. The first high write then has no effect. The original
sequence generated two complete pulses from high and three from low.
Driving CLK low with /RESET asserted gives three complete pulses from
both starting levels, meeting the [Z80 reset requirement](https://www.zilog.com/docs/z80/um0080.pdf#page=20).
The clock phase on the failed board launches is unknown.

With the stock Rev 6 flags and AVR GCC 7.3.0, `9493b85` used 88,834
bytes of flash and 3,934 bytes of static SRAM. The UART change added
6 bytes of flash and the reset change added 2. Together they used
88,842 bytes of flash (+8) and 3,934 bytes of static SRAM (+0).

Additional one-off runs used disposable FAT images. Local logs and traces
are under `guest/build/boot-investigation-fced28f/`.

- The archived `board-prep-f37047b/transfer` ROM matches the default ROM.
  Its `GSVTEST.IMG` differs from the default disk (SHA-256
  `4d138878a9130b41dc39c5a249a1ed3e5fb97e7d278298df5426329e88e9fb58`).
  Using that disk, read-only HD7 and the archived share, replaying the
  CP/M 2.2 and CP/M 3 command batches at 120000 cycles per byte reproduced
  the successful CP/M 2.2 reads and CP/M 3 invalid K: errors. After Ctrl+Y,
  `mount` and `share C /SHARE ro` from `/GSVTEST`, the explicit ROM relaunch
  reached the menu both times. CP/M 3 left F0h selected for seed 0 and FEh
  for seed 42. Both relaunches fetched `C3 6C 05` at 0000h in mapping 10h.
- Passing commands through the UART0 ISR and cooked terminal with CR,
  LF or CRLF, trying `ls` before launch, and delaying an extra LF until
  guest cycle 1, 869, 501340 or 1000000 produced eight menus in eight runs.
  All-FF RAM and two pseudorandom initial RAM fills also booted.

Two injected faults produced the same echo-only symptom. In both runs
Ctrl+Y recovered the monitor after 100 million guest cycles. Neither
fault occurred spontaneously in the emulator.

| Fault injected on the host | Distinguishing observations |
| --- | --- |
| Drop the mapper write of 10h after reset | Mapping stayed at BAh from the ROM load. The first bytes were `ED 73 26`. Fetches continued, PC reached 26F5h at timeout, and there was no guest I/O. |
| Unassign the console data port 01h | Mapping was 10h. The guest accessed port C0h and completed DMA. PC was 82DCh at timeout with mapping FEh and no UART0 transmission. |

## Next Rev 6 capture

No board was connected during these tests. The physical failure rates
before and after the changes remain unknown. On [disposable media](../guides/developer.md#validate-on-hardware),
compare the original firmware and each change separately. Keep counts
per sequence for bare boot, `ls` then boot, and relaunch after each
CP/M version. Separate direct relaunches, DTR resets and power cycles.
On firmware with [signal watches](../reference/monitor-commands.md#execution-and-debugging),
run `watch halt on` and `watch reset on` after each AVR reset or power
cycle. Key stops are silent, so use the serial capture and halt latch
to identify them. The original builds printed the key stop reason.
Use `break key` to check the current shortcut. It defaults to **Ctrl+]**
(1Dh). The original captures and the `aux` replay use Ctrl+Y (19h).

1. Capture UART0 RX/TX, UART1 RX and DTR. Test the configured halt byte on each
   input separately. For an unsolicited exit, identify the last writer
   of the latch and record the RX channel and status before reading UDR.
2. Trigger on /RESET. Count CLK edges, watch /BUSREQ and /BUSACK, and
   check the write of 10h to port 78h and the physical page at the first
   /M1 fetch. The expected vector is `JP 056Ch`.
3. Look for `OUT (C0h),00h` followed by `OUT (78h),F0h`. If /WAIT remains
   asserted, record the stalled port. If DMA at 07h and console writes
   at 01h continue, compare UART0 TX at the pin with the host capture.
   Save the trace before pressing the configured halt key for recovery.
