# z80ctrl developer guide

Keep the [command cheat sheet] handy for routine builds, tests and releases.

## Set up a fresh checkout

Install Git and Python 3.11.5 or newer. On Linux, install a native C/C++
compiler and build tools (for example, `build-essential` on Debian or
Ubuntu, and `python3-venv` for the virtual environment below). On macOS,
install the Xcode command line tools with `xcode-select --install`.
PlatformIO downloads the AVR toolchain and, on Windows, MinGW.

Clone the project and initialize its pinned RomWBW submodule. On macOS
or Linux, choose a case-sensitive filesystem and a path without spaces
if you plan to build RomWBW.

```sh
git clone https://github.com/jblang/z80ctrl.git
cd z80ctrl
git submodule update --init guest/RomWBW
```

The Rev 6 build and host unit tests work with just the parent repository.
The interactive monitor and integration tests stage guest files by default.
That step needs the ZSDOS license in the submodule. After switching branches
or pulling changes, check `git submodule status`. A leading `+` means that
RomWBW differs from the pin in the index. Check for local work inside
`guest/RomWBW` before repeating the submodule update.

Install [PlatformIO Core] in a virtual environment. On Linux or macOS, run
the following from the repository root.

```sh
python3 -m venv scratch/venv
source scratch/venv/bin/activate
python -m pip install platformio==6.2.0
pio --version
```

On Windows, run the equivalent PowerShell commands.

```powershell
python -m venv scratch/venv
.\scratch\venv\Scripts\Activate.ps1
python -m pip install platformio==6.2.0
pio --version
```

You can also use the PlatformIO terminal if you have its VS Code extension.
Activate your chosen environment again in new terminals.
If PowerShell blocks the activation script, you can use Command Prompt and
activate it with `scratch\venv\Scripts\activate.bat`.

Build the Rev 6 firmware and run the host unit tests from the repository root.
The first build downloads the tools. On Windows, use `host-win` in place of
`host` in PlatformIO commands.

```sh
pio run -e rev6
pio run -e host -t check
```

The build prints the flash and RAM usage and writes
`firmware/.pio/build/rev6/firmware.hex`. The checks should exit successfully.
See [host test prerequisites] for optional AVR header and sanitizer checks.
To try the monitor and run a guest without any hardware, follow the
[host console walkthrough]. To build RomWBW from source, install the
[additional RomWBW tools].

## Firmware and guest software

- Follow the [coding conventions] for C and Z80 assembly.
- [Firmware architecture] explains how the AVR and Z80 share the bus.
  Start with the [source map] to find a subsystem or look up the
  [AVR driver interfaces].
- [Monitor implementation] covers command dispatch, memory access,
  [floppy boot], the [disassembler] and ZMODEM.
- [Standalone ZSDOS runtime] follows a COM program from launch through
  CALL 5 to a [BDOS control request].
- [RomWBW port] covers bank switching, HBIOS drivers and
  [file copies between local and CP/NET drives].

## Build and test

Before submitting a change, use [Verifying changes] to choose the checks
and measure its size and speed.

| Change | Build | Verify |
| --- | --- | --- |
| AVR firmware | [Build Rev 6] | [Find the handler and its tests] and [run the host checks]. |
| Z80 disassembler | [Opcode map and decoder] | [Compare with an assembler listing] and [step through GREET]. |
| Guest programs | [Assemble the guests] and [stage a card] | [Compare all 13 binaries with SjASMPlus] and [run the guest suites]. |
| RomWBW and CP/NET | [Build the ROM, disk and clients] | [Replay a boot] and [test the packaged clients]. |
| Hardware designs | [Edit and export KiCad designs] | Check the design and [test on hardware][Hardware Validation]. |

- **Host.** [Run z80ctrl on your computer] to step through a program at
  the monitor or [run the integration tests].
- **[Hardware Validation].** On Linux, [prepare the test card] once and
  [run the smoke test] with the CPU/RAM/RTC board.
  [Update the card] only when a firmware change requires matching guest
  programs. The [optional tests] cover extra peripherals and alternate builds.

## Documentation

Use the [documentation style guide] to choose where a topic belongs.

- [Check links] and [preview the site locally].
- [Add a page to the site] or [publish a blog post].
- [Generate the firmware reference] and [audit conditional builds].

## Project maintenance

- [CI and release packaging] describes how the workflows select jobs and
  publish the Rev 6 package. Before release, [test the ZIP] and
  [verify the guest files].
- [Open plans] list work in progress and the next checks to run on the
  host or board.
- [Completed plans] record design decisions, measurements and test results.

## Contribute changes

For setup and hardware questions, use [retro-comp]. For a reproducible
problem, search [GitHub issues] and open an issue if necessary. Include the
following information where applicable.

- Board and memory revision, or host operating system and compiler.
- Firmware and guest versions, parent and RomWBW Git revisions, local build
  flags, or the downloaded package's `manifest.json` if present. See
  [CI and release packaging] for the build record and file hashes.
- Monitor `survey` and `about features` output, the shortest command sequence
  that reproduces the problem, and the expected and actual result.
- Relevant console output, failing test logs and disposable test inputs.

To submit a fix, fork the repository, create a branch with the change, and
open a [pull request] against `master`. Use the [source map] and
[coding conventions], update the relevant guides and tests, and run the
[checks for affected paths] before submitting. Keep the firmware and guest
changes together when changing their interface. For changes in RomWBW,
follow the [release procedure][CI and release packaging] so a reviewer can
fetch the pinned fork commit. Include the results and any checks you could
not run in the pull request.

## Switch coding agents

Ask the outgoing agent for a [handoff] and give it to the next agent
along with your current request. If the new tool needs a starting
prompt, replace the placeholders below.

```text
Read AGENTS.md and docs/developer/agent-workflow.md. Resume <task> from <plan or handoff>.
Check the actual checkout against the handoff. Keep <constraints>.
Continue through <stopping point>.
```

The [repository instructions] cover the rules for every task. The
[agent workflow] covers resuming, scope and handoffs.

[coding conventions]: coding-style.md
[command cheat sheet]: cheat-sheet.md
[PlatformIO Core]: https://docs.platformio.org/en/latest/core/installation/index.html
[host test prerequisites]: firmware-build.md#run-the-host-tests
[host console walkthrough]: host-integration.md#start-the-monitor
[additional RomWBW tools]: romwbw-port.md#build-the-rom-and-disk-image
[Firmware architecture]: firmware-architecture.md
[source map]: firmware-architecture.md#source-map
[AVR driver interfaces]: ../../firmware/lib/avr/README.md
[Monitor implementation]: monitor-implementation.md
[floppy boot]: monitor-implementation.md#altairz80-floppy-boot
[disassembler]: monitor-implementation.md#z80-disassembler
[Standalone ZSDOS runtime]: zsdos-runtime.md
[BDOS control request]: zsdos-runtime.md#bdos-control-requests
[RomWBW port]: romwbw-port.md
[file copies between local and CP/NET drives]: romwbw-port.md#copy-between-local-and-mapped-drives
[Build Rev 6]: firmware-build.md#build-rev-6
[Find the handler and its tests]: firmware-build.md#handlers-and-matching-tests
[run the host checks]: firmware-build.md#run-the-host-tests
[Opcode map and decoder]: monitor-implementation.md#z80-disassembler
[Compare with an assembler listing]: host-integration.md#check-the-assembler-listing
[step through GREET]: hardware-validation.md#breakpoints-and-watches
[Assemble the guests]: ../../guest/README.md#build-the-guest-software
[stage a card]: ../../guest/README.md#stage-an-sd-card
[Compare all 13 binaries with SjASMPlus]: ../../guest/README.md#check-compatibility-with-sjasmplus
[run the guest suites]: guest-tests.md
[Build the ROM, disk and clients]: romwbw-port.md#build-the-rom-and-disk-image
[Replay a boot]: host-integration.md#replay-a-boot
[test the packaged clients]: romwbw-port.md#verify-a-change
[Run z80ctrl on your computer]: host-integration.md#start-the-monitor
[run the integration tests]: host-integration.md#run-the-integration-tests
[Hardware Validation]: hardware-validation.md
[Edit and export KiCad designs]: hardware-design.md
[prepare the test card]: hardware-validation.md#prepare-the-card
[run the smoke test]: hardware-validation.md#run-the-checks
[Update the card]: hardware-validation.md#update-the-card
[optional tests]: hardware-validation.md#optional-tests
[documentation style guide]: style-guide.md
[Repository instructions]: ../../AGENTS.md
[Check links]: build-docs.md#check-documentation-changes
[preview the site locally]: build-docs.md#preview-the-site-locally
[Add a page to the site]: build-docs.md#add-pages-to-the-site
[publish a blog post]: build-docs.md#publish-a-blog-post
[Generate the firmware reference]: build-docs.md#generate-the-firmware-reference
[audit conditional builds]: build-docs.md#audit-conditional-code
[agent workflow]: agent-workflow.md
[handoff]: agent-workflow.md#hand-off-to-another-agent
[CI and release packaging]: ci-and-releases.md
[test the ZIP]: host-integration.md#test-a-package-before-copying-it-to-a-card
[verify the guest files]: ci-and-releases.md#verify-a-guest-release
[Open plans]: plans/README.md
[Completed plans]: plans/complete/README.md
[retro-comp]: https://groups.google.com/g/retro-comp
[GitHub issues]: https://github.com/jblang/z80ctrl/issues
[pull request]: https://github.com/jblang/z80ctrl/pulls
[Verifying changes]: verifying-changes.md
[checks for affected paths]: verifying-changes.md#required-checks
