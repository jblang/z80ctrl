# RomWBW reset bank on Rev 6

**Complete.** Commit `b73f36d` fixed the silent launch.

## First opcode fetch

On Rev 6 it was possible to type `romwbw`, see the command echo and
get no further output. The [December 12 comparison](#rev-6-comparison-on-2026-12-12)
traced that hang to the very first instruction fetch. The Z80 could
fetch its opcode before the AVR had selected the starting RAM bank.
The [reset code](../../../../../firmware/lib/bus/z80.c) now selects the bank
on the companion board before giving the bus back. All 28 launches
with that change reached the menu, including seven after CP/M 3.
The [Rev 6 debugger tests](../builds-tests-and-documentation/interactive-host-console-and-debugger.md#bank-selection-at-reset)
also verified the first fetch with a short program in RAM.

Some earlier launches [returned to the monitor during the boot banner](#unexpected-halt-key-exits).
The [original run](../builds-tests-and-documentation/guest-service-board-tests.md#hardware-run-on-2026-12-11)
didn't capture UART1. Restricting the halt key to UART0 (`58cb5ec`)
fixed the reproducible UART1 exit, and no unsolicited exits recurred
across the 28 board trials below or subsequent 2026-12-17 automated Rev 6
runs; if an unexpected banner exit ever recurs, use the
[Original capture plan](#original-capture-plan) (capturing UART0 RX/TX,
UART1 RX and DTR with `watch halt on` and `watch reset on`, and
recording the last halt-latch writer and UART status before reading UDR).

- `9493b85` added the host harness and has the same production firmware as
  the board baseline, `f37047b`.
- `58cb5ec` restricts the halt key to UART0. Its child `de9aeff` adds the
  three-pulse reset fix. The reset-only build used `9493b85` with just
  the `bus.c` change from `de9aeff`.
- [CI run 16](https://github.com/jblang/z80ctrl/actions/runs/49008589398)
  passed the nine RomWBW scenarios on Linux, Windows and macOS with
  RomWBW `63e655c`. The two additional cases exercise CP/NET. Use the
  [PlatformIO replay instructions](../../../host-integration.md#replay-a-boot)
  for the maintained harness. The host still cannot establish the clock
  phase or UART1 input on a failed board launch.

The captures and experimental sources under `guest/build/` are ignored by
Git and exist only in the original checkout. The first host experiments logged input
bytes before I/O dispatch, so those values are placeholders. For the actual
UART1 read, see `boot-investigation-fced28f/after-0/aux.trace` under that
directory or `uart-aux.trace` from a current replay.

## Rev 6 comparison on 2026-12-12

Loading the 384 KiB RAM ROM leaves the mapper at BAh. Bank A starts with
`ED 73 26`. Bank 0 starts with `C3 6C 05` (`JP 056Ch`). The old firmware
selected 10h after [bus_reset](../../../../../firmware/lib/bus/bus.c) returned.
By then the clocks used to acquire the bus had already let the Z80 fetch
its first opcode. The next read came from the newly selected bank.

A temporary build of `9493b85` sampled the bus during the first /RD
after /RESET. With the clock stopped for sampling, /M1 and /MREQ were
low at 0000h on clock transition 6. The AVR saw /BUSACK low after
transition 13. The probe changes timing. These are software clock
transitions during bus acquisition, before the 10 MHz run loop.

| Mapper before `run 0` | First opcode | Vector read back after bus acquisition | Result |
| --- | --- | --- | --- |
| BAh | EDh | `C3 6C 05` | 2/2 silent, no I/O dispatched before recovery |
| 10h | C3h | `C3 6C 05` | 8/8 menus, first outputs C0h=00h and 78h=F0h |

To distinguish the two fetches on the board, a short program put a jump
at physical 00000h and a NOP at 50000h. The jump stored 22h at 0100h.
Falling through stored 11h from bank 0 or 33h from bank A. On the
reset-only firmware, starting `run 0` with 10h selected gave 22h three
times. Starting with BAh selected gave 11h three times. The same split
held on `de9aeff` and `66737c1`. With the mapper change all six trials
gave 22h. Reading the vector after reset alone misses this difference.

In a separate host replay, taking just the first opcode from bank A
produced `ED 6C 05 00 70` (NEG, DEC B, NOP, LD (HL),B). With the
registers left by CP/M 3 at seed 42, HL was zero and B was 02h.
The Z80 wrote 01h over the jump at cycle 22 and ran for 100 million
cycles without I/O. CP/M 2.2 left HL at E664h and the menu returned.
This explains how the same faulty launch could also appear to succeed.
The [host adapter](../../../../../firmware/test/integration/board.c) now checks
the mapping at reset, before the run loop starts.

### Board trials

The same 10 MHz board and default dev.24 card ran each build over
UART0 at 115200 baud. AVRDUDE verified each upload. The table counts
menus reached per launch. Each round started with a DTR reset. The
runner alternated bare boot and `ls` then boot as the first launch. After
the second menu the runner booted `1.0`, sent Ctrl+Y at `A>`, relaunched,
booted `1.3` and repeated the relaunch. A final bare launch followed
the last menu or recovery. A missing prerequisite menu cut the round
short. The direct bare column includes retries. No power cycles were used.

| Firmware | DTR, bare | DTR, ls | Direct bare | Direct ls | After 2.2 | After 3 | Menus |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Baseline `9493b85` | 1/2 | 1/2 | 2/4 | 1/2 | 2/2 | 0/2 | 7/14 |
| UART0 only `58cb5ec` | 0/2 | 1/2 | 2/4 | 0/2 | 2/2 | 0/2 | 5/14 |
| Three pulses only | 0/2 | 2/2 | 2/4 | 0/2 | 2/2 | 0/2 | 6/14 |
| Both `de9aeff` | 1/2 | 1/2 | 2/4 | 1/2 | 2/2 | 0/2 | 7/14 |
| Before mapper change `66737c1` | 1/1 | 0/1 | 0/1 | 0/1 | — | — | 1/4 |
| `66737c1` with early bank selection | 2/2 | 2/2 | 6/6 | 2/2 | 4/4 | 4/4 | 20/20 |

All 34 misses above echoed only the command. Ctrl+Y recovered the
monitor each time. The first timeout per historical build was 45 seconds,
then 10 seconds for retries and the shorter `66737c1` run. Menus normally
arrived in about 2.25 seconds. After each miss, `dump 0 f` showed 01h–05h
in place of C3h with the remaining 15 bytes intact.

In four separate trials per build, a short program set HL to zero and B
to 04h before `loadbin` loaded the ROM. On `66737c1`, both `run 0` attempts
with BAh selected stalled and both with 10h selected reached the menu.
With early bank selection all four reached the menu. After a final DTR
reset with default break and watch settings, four more `romwbw` launches
reached the menu. Three followed **Ctrl+]** at the banked CP/M 3 prompt.

There were no unsolicited halt-key returns. The instrumented baseline
read UART status before UDR. In the first silent run, all 131 UART1
receives had errors. In the next successful boot, 39 of 41 had errors.
The other eight ROM launches had no UART1 receives. The last halt-key
writer in all ten was UART0 after the host sent 19h. The auxiliary
traffic merits a pin capture, but these runs cannot identify the source
of the original key stops.

Raw UART0 bytes (`.rx`), timestamped host events with byte offsets
(`.jsonl`), annotated logs, scripts, builds and host traces are under
`guest/build/boot-66737c1-dmoSj2/` in the original checkout. The stock
Rev 6 build with AVR GCC 7.3.0 used 89,274 bytes of flash and 3,934
bytes of static SRAM at `66737c1`. Moving the mapper write kept both
totals unchanged (+0 flash, +0 SRAM). The four-window `BANK_BASE`
configuration keeps its existing post-reset setup.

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
captured. [Serial console and reset](../../../../guides/firmware-installation.md#open-the-serial-console)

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

## Earlier host experiments

The [host replay](../../../host-integration.md#replay-a-boot)
used the default-card hashes above. The firmware sources in `9493b85`
match `f37047b`. The original six scenarios reached all eight menus for
each of seeds 0 and 42. This included a pending Ctrl+Y before launch,
`ls`, alternate initial banks and both CP/M relaunches.

### Unexpected halt-key exits

The second unsolicited exit in `guest/build/network-check/hardware.log`
followed the disk table at `z80ctrl [RCZ80_z80ctrl_ram]`. Both scripts
were still waiting for the menu. Neither log records the auxiliary RX pin.

The [UART receive handler](../../../../../firmware/lib/avr/avr_uart.c) checked
both channels against the [UART0 halt key](../../../../reference/monitor-commands.md).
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
[GPIO test](../../../../../firmware/test/bus_reset_mock_test.c) runs the real
[bus reset sequence](../../../../../firmware/lib/bus/bus.c). After bus release,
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

## Original capture plan

The old captures used console data port 01h and auxiliary data port 03h.
With the [current default assignments](../../../../reference/dma-and-byte-io.md#default-ports),
trigger on 11h for ACIA0 and 13h for ACIA1. Save the output of `assign`
and `attach` with the trace.

Use disposable media as described in [Hardware Validation](../../../hardware-validation.md).
Keep separate counts for direct relaunches, DTR resets and power cycles.
On firmware with [signal watches](../../../../reference/monitor-commands.md#execution-and-debugging),
run `watch halt on` and `watch reset on` after each AVR reset or power
cycle. Key stops are silent, so use the serial capture and halt latch
to identify them. The original builds printed the key stop reason.
Use `break key` to check the current shortcut. It defaults to **Ctrl+]**
(1Dh). The original captures and the `aux` replay use Ctrl+Y (19h).

1. Capture UART0 RX/TX, UART1 RX and DTR. Test the configured halt byte on each
   input separately. For an unsolicited exit, identify the last writer
   of the latch and record the RX channel and status before reading UDR.
2. Trigger on /RESET. Count CLK edges, watch /BUSREQ and /BUSACK, and
   look back before /RESET for the write of 10h to port 78h. Check the
   physical page at the first /M1 fetch. The expected vector is `JP 056Ch`.
3. Look for `OUT (C0h),00h` followed by `OUT (78h),F0h`. If /WAIT remains
   asserted, record the stalled port. If DMA at 07h and console writes
   at 11h continue, compare UART0 TX at the pin with the host capture.
   Save the trace before pressing the configured halt key for recovery.
