# Permanent host integration tests

**Complete.** The proposal expanded in `4ae8d62`. See the [implementation and test results](#outcome) and the [host guide](../../../host-integration.md).

Add two opt-in test runners under `firmware/test/`. One runs monitor commands
against a disposable FAT image. The other runs assembled guest programs on an
emulated Z80 and routes their I/O to a native build of the firmware. Both
complement the existing [host regression suite](https://github.com/jblang/z80ctrl/blob/f23d9d837c5c2b4669a496ebb37de759f3fdbef1/firmware/test/run_host_tests.py).

## 1. Start with the FAT-image runner

- Build the production monitor handlers and bundled FatFs with the host C
  compiler. Reuse the existing AVR and stdio compatibility headers where they
  fit. Back FatFs disk reads, writes, and syncs with a temporary image file.
- Generate a fresh FAT image for each case or scenario. The prototype used
  `mformat`, `mmd`, and `mcopy` to seed files and directories, and `mtype`
  to compare contents. Keep those tools as dependencies of the integration
  runners and list them in the test instructions.
- Call the production handlers with monitor-style arguments. The existing
  CLI mock already covers command dispatch and argument counts. Capture the
  console output and check the resulting filesystem after each operation.
- Turn the recent path fixes into regression cases. Start in `/TESTS`, list
  the root and nested directories, copy and move files into the root, and
  delete a root file while preserving a same-named file in `/TESTS`. Cover
  absolute wildcards, `rmdir /EMPTY/`, and rejected file, root, and wildcard
  directory operands. Confirm that `mount` opens an absolute image path and
  that `share` distinguishes an existing file from a missing path.

## 2. Add the Z80 guest runner

- Keep the CPU integration small. Load programs through the firmware's
  `.PRG` and `.COM` loaders, supply guest RAM, and route Z80 port reads and
  writes through `iorq_dispatch`. Return control to the harness on `HALT`.
  Give each invocation an instruction or cycle budget so a stuck guest reports
  a failure with its console output and last program counter.
- The prototype compiled Ian Collier's xz80 CPU core from the separate `guest/RomWBW/` checkout's ZXCC tools
  and changed the `HALT` handler to return to the runner. Those sources carry
  GPL-2.0-or-later notices. Choose the backend before committing the runner.
  If adopting ZXCC, pin its source and record the license, attribution, and
  local patch for the test target. The prototype also used a local C
  compiler, the host compatibility headers, and mtools for FAT fixtures. A permissively licensed core is another
  option if keeping the test target under the project's MIT license matters.
- Reuse the FAT-image backend for native file DMA, BDOS, CP/NET, and disk
  images. Simulate UART queues at the AVR UART boundary so the production
  channel and ACIA code handles aliasing, status, and RX flush. Keep RTC,
  NVRAM, and IOX state deterministic. Drive the firmware timer hook from an
  explicit simulated clock, preferably based on the CPU's cycle count. The
  prototype advanced the timer every few I/O operations, which let it verify
  timer behavior but tied the rate to the guest's polling pattern.
- Build the guest artifacts through the [guest Makefile](https://github.com/jblang/z80ctrl/blob/f23d9d837c5c2b4669a496ebb37de759f3fdbef1/guest/Makefile).
  Generate the two-block read fixture and disposable floppy image during
  setup. Use a fresh image for each suite and verify the floppy's bytes after
  the restoration tests. Exercise `greet`, `args`, `cat`, `ticks`, `clock`, and `cpmtest`
  through the same loader path.

| Suite | Expected with all fixtures |
| --- | --- |
| `z8ctest block <unit>` | 16 passes |
| `bdostest` | 12 passes |
| `cpntest` | 12 passes |
| `dsktest <unit>` | 8 passes |
| `aciatest loopback` | 10 passes |

Check the individual results, the summary, and the return to the monitor.
Keep a few failure cases that prove the runner can catch a regression, such
as an absent serial alias and a short floppy image that must remain unchanged.
Keep electrical timing and wired UART1 loopback on the board checklist.
[Guest test guide](../../../guest-tests.md)

## 3. Make the runs repeatable

- Add a documented command that runs either integration suite or both. Put
  the dependency checks in that entry point and reuse the compiler and
  sanitizer selection from the existing host runner where practical.
- Run from a clean checkout with generated files in a temporary directory.
  On failure, print the case, its expected result, and the captured output.
  Allow the developer to retain the image and log for inspection.
- Check the FAT cases and all 58 guest checks locally before adding a CI job.
  Run the existing host suite and a PlatformIO firmware build to verify that
  the test support stays out of the firmware image.

## Prototype references

The initial verification used these local scratch files. The permanent
[integration harness](../../../../../firmware/test/integration) builds without them.

- Monitor runner and build command in `/tmp/z80ctrl-path-check-PsSpR5qD/`.
- Guest runner `smoke.c` and fixture script `verify.py` in
  `/tmp/z80ctrl-guest-fix-B7ZALk4h/`.
- ZXCC core reference in `guest/RomWBW/Tools/unix/zxcc/` in the local
  RomWBW checkout. [ZXCC prototype license](https://github.com/jblang/RomWBW/blob/63e655c268066c95edfd38fc4c713f67d316aa43/Tools/unix/zxcc/COPYING)

Two local prototypes preceded the permanent runners.
`guest/build/path-check.EvmK50/full.c` exercised the file-backed disk and
program search path. `guest/build/fixed-dma-emulator/smoke.c` connected
the guest loaders to emulated I/O. Neither was tracked in Git.

## Outcome

Commit `9493b85` added the automated host tests. By `90899f6`, CI also exercised the packaged guests and RomWBW. The
[interactive console and debugger](interactive-host-console-and-debugger.md)
and [guest service board tests](guest-service-board-tests.md) have their own plans.

A file opened by a guest crosses the Z80 loader, the I/O dispatcher, the
firmware service and FatFs. The host integration tests exercise those paths
on disposable media. The Rev 6 board run uses the same guest programs and
fixtures to check bank switching, UART timing, RTC, video RAM and SD writes
on real hardware. The existing host regression suite remains the fast check
for individual firmware components. [Host regression suite](../../../firmware-build.md#run-the-host-tests)

### Host implementation and verification

PlatformIO builds one host executable for the [integration runner](https://github.com/jblang/z80ctrl/blob/828a0dff4ac102f12bf12418f658b66f0c7c3d2b/firmware/test/run_integration.py)
to use in monitor, guest and RomWBW cases. The monitor and guest test
groups passed with GCC and with Clang 22 under ASan and UBSan. A clean
source tree built the guests with z80asm. The staged package also passed,
including the two negative controls. A looping PRG exhausted its cycle
budget and reported the expected repeated fetch at 0100h.
[Run the host integration tests](../../../host-integration.md)

The monitor cases use the firmware command table and dispatch. Both
integration groups share the [sector adapter](https://github.com/jblang/z80ctrl/blob/828a0dff4ac102f12bf12418f658b66f0c7c3d2b/firmware/test/fat_image.h)
with the CP/NET image test. The [board model](https://github.com/jblang/z80ctrl/blob/828a0dff4ac102f12bf12418f658b66f0c7c3d2b/firmware/test/integration/board.c)
connects the pinned chips core to the production run loop, memory transfers
and port dispatcher. The zlib-licensed core exposes memory, I/O and HALT
signals on each cycle. The [UART model](https://github.com/jblang/z80ctrl/blob/828a0dff4ac102f12bf12418f658b66f0c7c3d2b/firmware/test/integration/uart.c) calls
the production receive and transmit interrupt handlers.
[Z80 core](https://github.com/floooh/chips/blob/master/chips/z80.h) · [CP/NET image test](https://github.com/jblang/z80ctrl/blob/828a0dff4ac102f12bf12418f658b66f0c7c3d2b/firmware/test/cpnet_fat_image_test.c)

[CI](../../../ci-and-releases.md) now tests the
extracted package on Linux and builds and boots RomWBW on Windows and macOS.
The [Rev 6 board trials](../firmware/romwbw-boot-hang.md#board-trials) confirmed the
reset-bank fix; no unsolicited halt-key exits have recurred on UART0
(see the [capture notes](../firmware/romwbw-boot-hang.md#original-capture-plan)
if an unexpected exit ever returns).

The [guest tests](https://github.com/jblang/z80ctrl/blob/828a0dff4ac102f12bf12418f658b66f0c7c3d2b/firmware/test/integration/guests.py) check that
GREET returns quietly by default. After `watch halt on`, GREET must
report a HALT both before and after `break reset off`. The RomWBW cases
use the recorded HALT-only setting.

### Guest suite changes by handoff

The stock guest builds used different expectations from the original packet-based
suite above. `z8ctest block 4` expected 15 passes, `bdostest.com` expected
13, and `cpntest.prg` reported `CPNTEST PASS`. The floppy and ACIA loopback
counts stayed at eight and ten. Match the suite to the packaged guest.
[Guest guide](../../../guest-tests.md)
