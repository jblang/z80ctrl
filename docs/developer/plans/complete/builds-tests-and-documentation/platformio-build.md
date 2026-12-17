# PlatformIO migration

**Complete.** Commit `377d88f` retired the guest Makefile and the old
host build scripts. The checkboxes show what had been verified before
the switch.
See the [developer guide](../../../firmware-build.md#build-rev-6) for current commands
and [CI coverage](../../../ci-and-releases.md).

Migration from the [guest Makefile](https://github.com/jblang/z80ctrl/blob/d43c07934a41e591421ed1bbbf256988bebb2771/guest/Makefile) and
the compiler and linker commands in the [host](https://github.com/jblang/z80ctrl/blob/d43c07934a41e591421ed1bbbf256988bebb2771/firmware/test/run_host_tests.py)
and [integration](https://github.com/jblang/z80ctrl/blob/d43c07934a41e591421ed1bbbf256988bebb2771/firmware/test/run_integration.py) runners.

The first acceptance test is a Windows checkout with Git, the pinned
RomWBW submodule and PlatformIO. From PowerShell or the PlatformIO IDE,
build the Rev 6 firmware, assemble the guests, stage an SD card and run
the host tests without installing MSYS2, GNU Make, a separate SCons or
a Z80 assembler. Test with a checkout path containing spaces. Treat
automatic host compiler installation as an open question until a clean
Windows machine passes.

## Target commands

Keep `pio run` defaulting to Rev 6. Use a separate environment for programs
that run on the build machine. The table uses `host` on Linux and macOS.
Use `host-win` on Windows while testing the PlatformIO MinGW package.
Both environments share the same target definitions.

| Invocation | Result |
| --- | --- |
| `pio run -e rev6` | Existing AVR image, flags and upload workflow |
| `pio run -e host` | Standalone C integration executable |
| `pio run -e host -t check` | Build and execute all host regression variants |
| `pio run -e host -t sanitize` | Run the suite with ASan and UBSan, fail if unavailable |
| `pio run -e host -t z80asm` | Build the pinned assembler |
| `pio run -e host -t mtools` | Build GNU mtools for FAT image tests |
| `pio run -e host -t guest` | Build z80asm and assemble 13 binaries in `guest/build/platformio/` |
| `pio run -e host -t sd-card` | Stage guest binaries, assets, source and licenses in `guest/build/sd-card/` |
| `pio run -e host -t romwbw` | Build and stage the ROM and combo image under `romwbw/` in that card |
| `pio run -e host -t integration` | Run monitor and guest scenarios using staged binaries |
| `pio run -e host -t integration-all` | Build RomWBW and test boots, relaunches and CP/NET reads |

Allow integration runs to select an existing card directory, group,
seed and retained output as in the [current guide](../../../host-integration.md).
An explicit card is read-only input and bypasses guest and ROM builds.
Provide a staging directory override for CI packaging. Keep firmware
uploads and the `classic-bootloader` environment independent of host tools,
guest sources and RomWBW.

## 1. Prove the Windows toolchain first

- [x] Test Linux with GCC and Clang, including the sanitized mock suite
  and AVR header checks. Verify the Rev 6 image remains byte-identical
  to `8101fed` at 88,842 flash bytes and 3,934 static SRAM bytes.
- [x] Cross-compile with PlatformIO MinGW and run the Windows executables
  under Wine. Verify z80asm, 53 mocks, monitor and guest tests and boot
  scenarios using the pinned GNU mtools build. Wine required a private
  setup file to skip missing WinMD files.
- [ ] Verify automatic compiler installation, builds, mtools and tests
  with [Windows x86](https://docs.platformio.org/en/latest/platforms/windows_x86.html)
  on a clean native Windows machine, including a checkout with spaces.
- [x] Run the [Native](https://docs.platformio.org/en/latest/platforms/native.html)
  host checks and guest integration tests on macOS with Clang.

## 2. Define one build graph

Use [PlatformIO extra scripts](https://docs.platformio.org/en/latest/scripting/index.html)
and [custom targets](https://docs.platformio.org/en/latest/scripting/custom_targets.html).
Declare the environments in [firmware/platformio.ini](https://github.com/jblang/z80ctrl/blob/d43c07934a41e591421ed1bbbf256988bebb2771/firmware/platformio.ini)
and retain the [root shim](https://github.com/jblang/z80ctrl/blob/d43c07934a41e591421ed1bbbf256988bebb2771/platformio.ini). Move shared AVR-only
options out of global defaults. Resolve source paths from the firmware
directory so builds work from both entry points.

- [x] Use SCons program, object, command and copy nodes for the actual
  outputs. Declare source, header, assembly include, tool and flag
  dependencies. Give incompatible feature sets and sanitized objects
  separate build directories under the existing PlatformIO workspace.
- [x] Use aliases to group outputs. Always execute requested tests, even
  when their binaries are current. A second unchanged build should run
  no compiler or assembler. Support parallel builds without shared
  scratch filenames or concurrent writes to a card image.
- [x] Use the PlatformIO Python interpreter and portable path and copy
  operations. Pass argument lists to external tools. Avoid shell commands
  such as `cp`, `mkdir -p` and shell redirection. Clean only owned outputs.
  Preserve user-supplied cards, saved traces and local hardware captures.

## 3. Assemble the guest software

Use the [host tool builds](../../../host-integration.md#build-the-host-tools)
for z80asm 1.8 and GNU mtools 4.0.50. Pin the official release archives by
SHA-256 and cache them across builds. Preserve a common assembly dialect for
external callers and the bundled programs. See the
[guest build guide](https://github.com/jblang/z80ctrl/blob/d43c07934a41e591421ed1bbbf256988bebb2771/guest/README.md#build-the-guest-software).

- [x] Build the assembler outside the source directory. Leave its
  license and sources in the extracted archive. Check a build without RomWBW.
- [x] Compare all 13 outputs byte for byte with system z80asm and
  SjASMPlus baselines. Check the unmodified [library](https://github.com/jblang/z80ctrl/blob/d43c07934a41e591421ed1bbbf256988bebb2771/guest/z80ctrl.asm)
  in a small external program. Repeat with Windows z80asm under Wine,
  including CRLF inputs and paths containing spaces.
- [x] Check a no-op build, then edit `test_fixture.asm` and verify that
  only BDOSTEST and CPNTEST reassemble. Check all 11 consumers of
  `z80ctrl.asm` after a change to that library. Verify staged copies after
  both edits and confirm an assembly error fails the build.
- [ ] Repeat on a native Windows installation and macOS. Check the staged
  copies after each edit. Keep the existing Makefile during the transition.

## 4. Move the tests without losing coverage

- [x] Share 47 Rev 6 configurations between both host runners, including
  the bus reset regression. Keep the six peripheral mocks, warning flags,
  two device header checks, CP/NET FAT16 fixture, floppy and font inputs.
- [x] Make AVR header checks mandatory in Linux CI and report local skips.
- [x] Build the [C harness](https://github.com/jblang/z80ctrl/blob/d43c07934a41e591421ed1bbbf256988bebb2771/firmware/test/integration/main.c) once.
  Keep scenario setup, mtools verification, timeouts and output assertions
  in Python. Pass the executable path to the runner.
- [x] Run both negative controls. Compare all nine RomWBW logs and traces
  for seeds 0 and 42 between the Python and PlatformIO builds on Linux.
- [ ] Remove nested compiler and Make calls after native CI passes.
- [x] Keep interactive use a separate follow-up. A terminal front end can
  reuse the same C board model with Windows and POSIX console handling,
  a disposable card, Ctrl+Y and optional tracing. Keep unattended runs
  deterministic and bounded.

## 5. Stage and verify RomWBW

Keep the submodule responsible for its own build. The z80ctrl target
selects the platform-specific entry point and stages its results.

- [ ] On Windows test the submodule's command and PowerShell scripts for
  shared components, images and the `RCZ80_z80ctrl_ram` ROM. Verify the
  selected configuration runs unattended. The CP/NET batch file invokes
  `python3` directly. Pass the PlatformIO interpreter through to
  `mkndos3.py` and test without a system Python alias.
- [x] On Unix retain RomWBW's upstream Make recipes and
  [their prerequisites](../../../romwbw-port.md#build-the-rom-and-disk-image)
  for this optional target. Building ordinary guests must never invoke them.
- [x] Preserve the release layout, including `firmware/firmware.hex`,
  `sd_card/romwbw/romwbw.rom`, `hd0.img`, the source revision and licenses.
  Rebuild after a CP/NET transport change. Verify the new client reaches
  both archives, the CP/M 2.2 and CP/M 3 slices, the combo disk and the ZIP.
  Boot both slices from the extracted package and read a shared file.

## Original cutover criteria

[Run 8](https://github.com/jblang/z80ctrl/actions/runs/48991100901) passed
the Windows host checks. The monitor fixture then treated an mtools
image path as a Windows drive. Verify the path fix, guest tests and
RomWBW PowerShell build on native Windows before retiring the old
entry points.

Run the existing and proposed builds side by side in CI until the Linux
and Windows jobs pass. Compare the Rev 6 image and record flash and static
SRAM with identical inputs. Check a clean build, a no-op rebuild, a changed
include and a missing tool on each host. Verify that a failed build cannot
publish a stale package. Check macOS host builds with Clang.

Switch CI, repository instructions and user guides together. Retire
superseded entry points only after their replacements pass. Follow
[Hardware Validation](../../../hardware-validation.md) for the packaged
firmware and guests. Publish current commands in the guides.
