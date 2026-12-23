# Permanent host integration tests

**Complete · 2026-12-12.** Commit `9493b85` added automated monitor and
guest tests that run on the build machine. By `90899f6`, CI also tested the
packaged guests and RomWBW.

See [Host integration tests] to run them. The [full plan] has the original
steps.

## Outcome

A file opened by a guest crosses the Z80 loader, the I/O dispatcher, the
firmware service and FatFs. The integration tests exercise that whole path
on disposable media. The [host regression suite] remains the quick check
for individual firmware components. Rev 6 board runs cover bank switching,
UART timing, the RTC, video RAM and SD writes on real hardware.

- **One executable.** Monitor, guest and RomWBW cases share a single host
  build. Monitor cases use the firmware's own command table. The
  [board model] connects an emulated Z80 to the production run loop, memory
  transfers and port dispatcher. The [UART model] stops at the AVR UART
  boundary and calls the production interrupt handlers, so the firmware's own
  code handles port aliases, status and receive flushes.
- **CPU core.** The prototype used the xz80 core from RomWBW's ZXCC tools,
  which carries GPL-2.0-or-later notices. The plan raised a permissively
  licensed core as the way to keep the test target under the project's MIT
  license. The permanent harness used the zlib-licensed [chips core], which
  exposes memory, I/O and HALT signals on each cycle. The [interactive
  console] later replaced it with RZ80 to support the debugger.
- **Timer.** The prototype advanced the timer every few I/O operations,
  which tied its rate to the guest's polling pattern. The permanent harness
  drives the firmware's timer from a count of CPU cycles.

The monitor and guest groups passed with GCC, and with Clang 22 under ASan
and UBSan. A clean source tree built the guests with z80asm. The staged
package passed too, including two negative controls. A looping PRG used up
its cycle budget and reported the expected repeated fetch at 0100h.

GREET returns quietly by default. After `watch halt on` it must report a
HALT both before and after `break reset off`. The RomWBW cases use the
recorded HALT-only setting.

The [Rev 6 board trials] confirmed the reset-bank fix. The console and the
[guest service board tests] have their own plans.

## Original plan

Add two opt-in runners under `firmware/test/`. One would run monitor
commands against a disposable FAT image. The other would run assembled
guests on an emulated Z80 and route their I/O to a native build of the
firmware. The acceptance criteria were to

- call the production handlers, with a fresh image for each scenario
- turn recent path fixes into regression cases, covering root and nested
  directories, absolute wildcards and rejected operands
- give each guest a cycle budget and report its last program counter
- keep a few cases that prove the runner can catch a regression, such as a
  missing serial alias or a short floppy image that must stay unchanged
- run from a clean checkout and keep test support out of the firmware image

Electrical timing and wired UART1 loopback stayed on the board checklist.

The original packet-based suites totaled 58 guest checks. The stock guests had
different counts by the handoff, so match the suite to the packaged guest. See
[Guest test suites] for the current checks.

| Suite | Planned passes | At handoff |
| --- | ---: | --- |
| `z8ctest block <unit>` | 16 | 15 |
| `bdostest` | 12 | 13 |
| `cpntest` | 12 | Reports `CPNTEST PASS` |
| `dsktest <unit>` | 8 | 8 |
| `aciatest loopback` | 10 | 10 |

[Host integration tests]: ../../../host-integration.md
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/builds-tests-and-documentation/test-harness.md
[host regression suite]: ../../../firmware-build.md#run-the-host-tests
[board model]: https://github.com/jblang/z80ctrl/blob/828a0dff4ac102f12bf12418f658b66f0c7c3d2b/firmware/test/integration/board.c
[UART model]: https://github.com/jblang/z80ctrl/blob/828a0dff4ac102f12bf12418f658b66f0c7c3d2b/firmware/test/integration/uart.c
[chips core]: https://github.com/floooh/chips/blob/master/chips/z80.h
[interactive console]: interactive-host-console-and-debugger.md
[Rev 6 board trials]: ../firmware/romwbw-boot-hang.md#board-trials
[guest service board tests]: guest-service-board-tests.md
[Guest test suites]: ../../../guest-tests.md
