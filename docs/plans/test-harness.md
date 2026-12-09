# Permanent host integration tests

Add two opt-in test runners under `firmware/test/`. One runs monitor commands
against a disposable FAT image. The other runs assembled guest programs on an
emulated Z80 and routes their I/O to a native build of the firmware. Both
complement the existing [host regression suite](../../firmware/test/run_host_tests.py).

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
  that `netmount` distinguishes an existing file from a missing path.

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
- Build the guest artifacts through the [guest Makefile](../../guest/Makefile).
  Generate the two-block read fixture and disposable floppy image during
  setup. Use a fresh image for each suite and verify the floppy's bytes after
  the restoration tests. Exercise `greet`, `args`, `cat`, `ticks`, `clock`, and `cpmhello`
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
[Guest test guide](../guides/developer.md#guest-test-suites)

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

The following are local scratch files from the initial verification. The
paths are useful while those files are available.

- Monitor runner and build command in `/tmp/z80ctrl-path-check-PsSpR5qD/`.
- Guest runner `smoke.c` and fixture script `verify.py` in
  `/tmp/z80ctrl-guest-fix-B7ZALk4h/`.
- ZXCC core reference in `guest/RomWBW/Tools/unix/zxcc/` in the local
  RomWBW checkout.
