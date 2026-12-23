# RomWBW reset bank on Rev 6

**Complete · 2026-12-12.** Commit `b73f36d` fixed the silent launch by
selecting the starting RAM bank before the Z80 can fetch its first opcode. All
28 board launches with the change reached the menu.

The [full plan] has the complete host experiments and capture instructions.

## Outcome

Three separate problems came out of this investigation.

| Problem | Change | Result |
| --- | --- | --- |
| The Z80 fetched its first opcode from the wrong bank | `b73f36d` selects the bank on the companion board before giving the bus back | Fixed the silent launch |
| A byte received on UART1 could match the halt key | `58cb5ec` limits the halt key to UART0 | Fixed the exit reproduced on the host |
| Reset could produce two complete clock pulses instead of three | `de9aeff` drives CLK low with /RESET asserted | Meets the [Z80 reset requirement], but didn't affect the hang |

The bank change cost no flash or SRAM. The UART change added 6 bytes of flash
and the reset change added 2.

### Lessons

- **Check the first fetch itself.** Reading the reset vector back after reset
  showed the correct bytes even when the Z80 had fetched the wrong opcode.
- **A successful boot doesn't clear the firmware.** The same faulty launch
  could reach the menu, depending on the registers left by the previous
  program.
- **A serial timeout doesn't locate the Z80.** Two different faults injected on
  the host gave the same echo with no further output.
- **Reset the emulated CPU as the board does.** The host adapter reset it
  instantly and missed this fault. It now checks the mapping at reset, before
  the run loop starts.

### What remains unknown

The early logs didn't record UART1, so the source of the original
[unexpected exits](#unexpected-halt-key-exits) was never identified. None
recurred in the 28 board trials or the automated Rev 6 runs on December 17. If
one does, use the [capture plan](#original-capture-plan). The clock phase
during the failed launches is also unknown.

## First opcode fetch

After `romwbw`, the monitor sometimes echoed the command and printed nothing
more. Loading the 384 KiB RAM ROM leaves the mapper at BAh. The old firmware
selected 10h after [bus_reset] returned. By then the clocks used to acquire the
bus had already let the Z80 fetch its first opcode. The next read came from the
newly selected bank.

A temporary build of `9493b85` stopped the clock to sample the bus during the
first /RD after /RESET. /M1 and /MREQ were low at 0000h on clock transition 6.
The AVR saw /BUSACK low after transition 13. The probe changes timing, and
these are software clock transitions before the 10 MHz run loop.

| Mapper before `run 0` | First opcode | Vector read back after bus acquisition | Result |
| --- | --- | --- | --- |
| BAh | EDh | `C3 6C 05` | 2/2 silent, no I/O dispatched before recovery |
| 10h | C3h | `C3 6C 05` | 8/8 menus, first outputs C0h=00h and 78h=F0h |

A short program told the two fetches apart. It put a jump at physical 00000h
and a NOP at 50000h. The jump stored 22h at 0100h. Falling through stored 11h
from bank 0 or 33h from bank A. On the reset-only build, `de9aeff` and
`66737c1`, starting with 10h selected gave 22h three times and starting with
BAh gave 11h three times. With the mapper change all six trials gave 22h. The
[Rev 6 debugger tests] later verified the first fetch the same way.

In a host replay, taking just the first opcode from bank A produced
`ED 6C 05 00 70` (NEG, DEC B, NOP, LD (HL),B). CP/M 3 left HL at zero, so the
Z80 wrote over the jump at address 0 and ran for 100 million cycles without
I/O. CP/M 2.2 left HL at E664h and the menu returned.

### Board trials

The same 10 MHz board and default dev.24 card ran each build over UART0 at
115200 baud. The table counts menus reached per launch. Each round began with
a DTR reset, then booted CP/M 2.2 and banked CP/M 3 and relaunched after each.
A missing menu cut the round short. No power cycles were used.

| Firmware | DTR, bare | DTR, ls | Direct bare | Direct ls | After 2.2 | After 3 | Menus |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Baseline `9493b85` | 1/2 | 1/2 | 2/4 | 1/2 | 2/2 | 0/2 | 7/14 |
| UART0 only `58cb5ec` | 0/2 | 1/2 | 2/4 | 0/2 | 2/2 | 0/2 | 5/14 |
| Three pulses only | 0/2 | 2/2 | 2/4 | 0/2 | 2/2 | 0/2 | 6/14 |
| Both `de9aeff` | 1/2 | 1/2 | 2/4 | 1/2 | 2/2 | 0/2 | 7/14 |
| Before mapper change `66737c1` | 1/1 | 0/1 | 0/1 | 0/1 | — | — | 1/4 |
| `66737c1` with early bank selection | 2/2 | 2/2 | 6/6 | 2/2 | 4/4 | 4/4 | 20/20 |

- All 34 misses echoed only the command. Ctrl+Y recovered the monitor each
  time. Menus normally arrived in about 2.25 seconds, and the timeouts were 45
  or 10 seconds.
- After each miss, address 0 held 01h–05h in place of C3h. The next 15 bytes
  were intact.
- Four trials per build set HL to zero and B to 04h before loading the ROM. On
  `66737c1`, both launches from BAh stalled and both from 10h reached the menu.
  With early bank selection all four reached the menu.
- Four more launches succeeded after a DTR reset with default break and watch
  settings. Three followed **Ctrl+]** at the banked CP/M 3 prompt.
- No unsolicited exits occurred. In the instrumented baseline's first silent
  run, all 131 UART1 receives had errors. In the next successful boot, 39 of 41
  did. The other eight ROM launches had none. The last halt-key writer in all
  ten was UART0, after the host sent 19h.

The stock build used 89,274 bytes of flash and 3,934 bytes of static SRAM
before and after the mapper change. The four-window `BANK_BASE` configuration
kept its existing setup after reset.

## Unexpected halt-key exits

Some earlier launches returned to the monitor during the boot banner. In the
[default boot log], the first bare launch ends at
`MD0: TYbreaking due to halt key`, although the host hadn't sent Ctrl+Y. A
second exit in the [hardware log] followed the disk table. Later halt-key
messages that follow an explicit `\x19` from the host are expected.

The [UART receive handler] checked both channels against the UART0 halt key.
The host's `aux` case delivers one byte through the UART1 receive interrupt at
`MD0: TY` with UART0 idle. The injection point was chosen to match the capture.
The same input on the board was never confirmed.

| Seeds 0 and 42 | Unmodified firmware | UART0-only halt key |
| --- | --- | --- |
| Bare boot | 2 menus in 2 attempts | 2 menus in 2 attempts |
| UART1 receives 19h during the banner | 2 early returns in 2 attempts | 2 menus in 2 attempts |

After the fix the guest read 19h from port 03h and the deliberate Ctrl+Y on
UART0 stopped execution at the menu. All seven scenarios reached 18 of 18 menus
with no unexpected returns.

## Host experiments

The [host replay] reached every menu with the unmodified firmware at seeds 0
and 42, including a pending Ctrl+Y, `ls` before launch, other initial banks and
both CP/M relaunches. These variations also failed to reproduce the hang.

- Replaying the archived CP/M sessions with their original disk. Both
  relaunches reached the menu.
- Sending commands through the UART0 interrupt with CR, LF or CRLF and delaying
  an extra LF. All eight runs reached the menu.
- Filling RAM with FFh or two pseudorandom patterns.

A [GPIO test] of the real reset sequence found the missing clock pulse. CLK can
be high after bus release, so the first high write had no effect. That gave
two complete pulses from high and three from low.

Two injected faults gave the same symptom. Neither occurred on its own in the
emulator.

| Fault injected on the host | Distinguishing observations |
| --- | --- |
| Drop the mapper write of 10h after reset | Mapping stayed at BAh from the ROM load. The first bytes were `ED 73 26`. Fetches continued, PC reached 26F5h at timeout, and there was no guest I/O. |
| Unassign the console data port 01h | Mapping was 10h. The guest accessed port C0h and completed DMA. PC was 82DCh at timeout with mapping FEh and no UART0 transmission. |

[CI run 16] passed the nine RomWBW scenarios on Linux, Windows and macOS with
RomWBW `63e655c`.

## Evidence

The [board log], [default boot log] and [hardware log] are tracked in Git. In
the board log, the first boot-menu timeout after leaving banked CP/M 3 shows a
silent relaunch.

The text captures behind the results above are beside this plan. Board
transcripts interleave the serial output with each host command and its time.
The `-results.txt` files list each launch and any memory readback.

| Files | What they show |
| --- | --- |
| [baseline.log], [uart.log], [reset.log], [both.log] and [results][baseline-results.txt] beside them | Board trials of `9493b85`, `58cb5ec`, the reset change alone and `de9aeff` |
| [current.log], [current-results.txt] | `66737c1` before the mapper change, with the bank and HL experiments |
| [current-fixed.log], [fixed-results.txt] | `66737c1` with early bank selection |
| [probe-rx.log], [probe-results.txt] | First opcode, vector and UART1 receive counts from the instrumented baseline |
| [m1-cpm3.trace], [m1-cpm22.trace] | Host replay of the wrong first opcode after each CP/M system |
| `host/m1-2.trace` to `m1-6.trace` | The same replay with HL at zero and B from 2 to 6 |
| [before-0-aux.trace], [after-0-aux.trace] | 19h received on UART1 before and after `58cb5ec` |
| [drop.trace], [silent-tx.trace] | The two injected faults |

To read them:

- **Results files.** `bare` launches with no command before it and `ls` runs
  `ls` first. `-DTR` marks the first launch after a reset, and `after22` and
  `after3` are relaunches after CP/M 2.2 and 3. `menu` is a success. `echo` is
  a miss that returned only the typed command.
- **`m1-*.trace`.** Read the `first opcode` line. The `first fetch` line comes
  from the older harness and shows the mapping *after* the switch, so it looks
  correct even when the opcode was wrong.
- **`PROBE` lines.** `rx` and `err` give counts for UART0,UART1, so `rx=1,131`
  means 1 and 131. `key` is the halt-key channel and its UART status. `stop`
  and `bank0` are the byte at address 0 after the run, read through the current
  mapping and from bank 0. `io` lists the first port and data pairs. The short
  `poke 0` programs only set HL and B and aren't among the ten launches.

The copies drop carriage returns and trailing spaces and show other control and
non-ASCII bytes as `\xNN`. [originals.sha256] has the hashes and paths of the
raw files. The binaries, disk images, capture scripts and remaining logs are
ignored by Git and exist only in the original checkout, under `guest/build/`.
The first host experiments logged input bytes before I/O dispatch, so those
values are placeholders. Use [after-0-aux.trace] for the actual UART1 read.

The original failures were on stock AVR revision `f37047b`. The board trials
used the builds in the table above. All runs had a 10 MHz Z80, the 512 KiB RAM
mapper with two 32 KiB windows at port 78h and the dev.24 ROM built from RomWBW
`4ac3cc1`. `HD0.IMG` is the stock NETWORK combo image from `63e655c`. The
production sources in `9493b85` match `f37047b`.

| Default-card build artifact | SHA-256 before guest writes |
| --- | --- |
| `ROMWBW.ROM` | `25aab6f5a3128dce021d09f5bf4662449500ee7daf2be8f04d6ef97f2ef55a7d` |
| `HD0.IMG` | `fb327a83c60dc8abdd57e5e6f82724ba8683963f5b9a8389eb23d415d415f495` |

## Original capture plan

This is the procedure for an unexplained hang or exit. The old captures used
console data port 01h and auxiliary data port 03h. With the [default ports],
trigger on 11h for ACIA0 and 13h for ACIA1. Save the output of `assign` and
`attach` with the trace.

Use disposable media and count direct relaunches, DTR resets and power cycles
separately. Run `watch halt on` and `watch reset on` after each AVR reset. Key
stops are silent on current firmware, so use the serial capture and halt latch
to identify them. `break key` shows the current shortcut, which defaults to
**Ctrl+]** (1Dh). The original captures used Ctrl+Y (19h).

1. Capture UART0 RX and TX, UART1 RX and DTR. Test the halt byte on each input
   separately. For an unsolicited exit, identify the last writer of the latch
   and record the RX channel and status before reading UDR.
2. Trigger on /RESET. Count CLK edges, watch /BUSREQ and /BUSACK, and look back
   before /RESET for the write of 10h to port 78h. Check the physical page at
   the first /M1 fetch. The expected vector is `JP 056Ch`.
3. Look for `OUT (C0h),00h` followed by `OUT (78h),F0h`. If /WAIT stays
   asserted, record the stalled port. If DMA at 07h and console writes at 11h
   continue, compare UART0 TX at the pin with the host capture. Save the trace
   before pressing the halt key.

[baseline.log]: romwbw-boot-hang/board/baseline.log
[baseline-results.txt]: romwbw-boot-hang/board/baseline-results.txt
[both.log]: romwbw-boot-hang/board/both.log
[current.log]: romwbw-boot-hang/board/current.log
[current-fixed.log]: romwbw-boot-hang/board/current-fixed.log
[current-results.txt]: romwbw-boot-hang/board/current-results.txt
[fixed-results.txt]: romwbw-boot-hang/board/fixed-results.txt
[probe-results.txt]: romwbw-boot-hang/board/probe-results.txt
[probe-rx.log]: romwbw-boot-hang/board/probe-rx.log
[reset.log]: romwbw-boot-hang/board/reset.log
[uart.log]: romwbw-boot-hang/board/uart.log
[after-0-aux.trace]: romwbw-boot-hang/host/after-0-aux.trace
[before-0-aux.trace]: romwbw-boot-hang/host/before-0-aux.trace
[drop.trace]: romwbw-boot-hang/host/drop.trace
[m1-cpm22.trace]: romwbw-boot-hang/host/m1-cpm22.trace
[m1-cpm3.trace]: romwbw-boot-hang/host/m1-cpm3.trace
[silent-tx.trace]: romwbw-boot-hang/host/silent-tx.trace
[originals.sha256]: romwbw-boot-hang/originals.sha256
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/firmware/romwbw-boot-hang.md
[Z80 reset requirement]: https://www.zilog.com/docs/z80/um0080.pdf#page=20
[bus_reset]: ../../../../../firmware/lib/bus/bus.c
[Rev 6 debugger tests]: ../builds-tests-and-documentation/interactive-host-console-and-debugger.md#bank-selection-at-reset
[default boot log]: ../builds-tests-and-documentation/guest-service-board-tests/default-boot.log
[hardware log]: ../builds-tests-and-documentation/guest-service-board-tests/hardware.log
[board log]: ../builds-tests-and-documentation/guest-service-board-tests/board.log
[UART receive handler]: ../../../../../firmware/lib/avr/avr_uart.c
[host replay]: ../../../host-integration.md#replay-a-boot
[GPIO test]: ../../../../../firmware/test/bus_reset_mock_test.c
[CI run 16]: https://github.com/jblang/z80ctrl/actions/runs/49008589398
[default ports]: ../../../../reference/io-ports.md#default-ports
