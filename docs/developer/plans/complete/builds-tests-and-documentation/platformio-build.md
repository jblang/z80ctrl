# PlatformIO migration

**Complete · 2026-12-12.** Commit `377d88f` retired the guest Makefile and
the old host build scripts. PlatformIO now builds the firmware, guest
programs, host tests and RomWBW card files on Linux, macOS and Windows.

See [Build Rev 6] for current commands and [CI and releases] for test
coverage. The [full plan] has the original steps and target table.

## Outcome

- **One build graph.** The `rev6` environment kept its image, flags and
  upload workflow. `host` and `host-win` share one set of targets for the
  tools, guests, tests and SD card.
- **Pinned tools.** The build downloads z80asm 1.8 and GNU mtools 4.0.50 by
  SHA-256. Building the ordinary guests needs neither RomWBW nor a system
  assembler.
- **RomWBW builds itself.** The z80ctrl target calls the submodule's Make
  recipes on Unix or its command and PowerShell scripts on Windows, then
  stages the results.

### Decisions and lessons

- **Tests always run.** Requested tests run even when their binaries are
  current.
- **Variants stay apart.** Incompatible feature sets and sanitized objects
  have their own build directories. Parallel builds never share a scratch
  filename or write to the same card image.
- **Portable file operations.** The scripts use Python and argument lists in
  place of `cp`, `mkdir -p` and shell redirection. A clean removes only files
  the build owns and preserves user cards, saved traces and hardware captures.
- **RomWBW's Python.** Its CP/NET batch file calls `python3` directly. The
  [RomWBW script] supplies PlatformIO's interpreter so the build works
  without a system alias. It also checks that both outputs changed, because
  `BuildDsk.ps1` exits successfully even when its final copy fails.
- **Paths with spaces.** Every Windows and macOS job uses one except RomWBW on
  macOS. Its Unix Makefiles expand absolute paths without quoting them.
- **Skipped checks.** AVR header checks are mandatory in Linux CI. Local runs
  report a skip when the headers are missing.

### Steps left at the switch

Four steps were still unchecked. They closed as follows.

| Step | Result |
| --- | --- |
| Remove nested compiler and Make calls | Done in `377d88f`. |
| Build and test on native Windows from a path with spaces | The `windows-latest` firmware, check, guest and integration jobs passed at `1129e1f` on 2026-12-17. The step also asked for automatic compiler installation on a clean Windows machine. That and a run on a local machine are still [open][Windows host checks]. |
| Repeat the incremental guest builds on Windows and macOS | The guest jobs on both systems passed at `1129e1f`. They edit each shared include, check which programs reassemble and compare the staged copies. |
| Build RomWBW with its Windows scripts | The Windows job built and booted RomWBW at `1129e1f`. |

## Original plan

Replace the [guest Makefile] and the compiler commands in the [host] and
[integration] runners.

The first acceptance test was a Windows checkout with only Git, the pinned
RomWBW submodule and PlatformIO. From there it had to build the Rev 6
firmware, assemble the guests, stage an SD card and run the host tests.
MSYS2, GNU Make, a separate SCons and a Z80 assembler were ruled out as
prerequisites.

Other requirements were to

- keep `pio run` defaulting to Rev 6, with firmware uploads independent of
  the host tools, guest sources and RomWBW
- track real dependencies, so an unchanged build runs no compiler, while
  requested tests always run
- treat a card supplied by the user as read-only
- run the old and new builds side by side until Linux and Windows passed,
  and never publish a stale package after a failed build

## Verification before the switch

- The Rev 6 image stayed byte-identical to `8101fed` at 88,842 flash bytes
  and 3,934 static SRAM bytes.
- GCC and Clang passed on Linux, including the sanitized mock suite and AVR
  header checks. Host checks and guest tests passed on macOS with Clang.
- MinGW executables passed 53 mocks and the monitor, guest and boot tests
  under Wine. Wine needed a private setup file to skip missing WinMD files.
- All 13 guest binaries matched the system z80asm and SjASMPlus builds. An
  external program using the unmodified guest library also matched. Under Wine,
  the Windows z80asm handled CRLF input and paths with spaces.
- Editing `test_fixture.asm` reassembled only BDOSTEST and CPNTEST. Editing
  `z80ctrl.asm` reassembled its 11 users. An assembly error failed the build.
- Nine RomWBW logs and traces matched between the Python and PlatformIO
  builds for seeds 0 and 42. Both negative controls passed.
- A changed CP/NET transport reached both client archives, both slices, the
  combo disk and the ZIP. Both slices booted from the extracted package and
  read a shared file.

[Run 8] passed the Windows host checks, then the monitor fixture mistook an
mtools image path for a Windows drive. Commit `d43c079` separated the two
path types.

[Build Rev 6]: ../../../firmware-build.md#build-the-firmware
[CI and releases]: ../../../ci-and-releases.md
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/builds-tests-and-documentation/platformio-build.md
[Windows host checks]: ../../builds-tests-and-documentation/windows-host-checks.md
[RomWBW script]: ../../../../../firmware/scripts/romwbw.py
[guest Makefile]: https://github.com/jblang/z80ctrl/blob/d43c07934a41e591421ed1bbbf256988bebb2771/guest/Makefile
[host]: https://github.com/jblang/z80ctrl/blob/d43c07934a41e591421ed1bbbf256988bebb2771/firmware/test/run_host_tests.py
[integration]: https://github.com/jblang/z80ctrl/blob/d43c07934a41e591421ed1bbbf256988bebb2771/firmware/test/run_integration.py
[Run 8]: https://github.com/jblang/z80ctrl/actions/runs/48991100901
