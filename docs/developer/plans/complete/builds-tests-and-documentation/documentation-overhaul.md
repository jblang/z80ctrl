# z80ctrl documentation overhaul

**Complete.** Commit `ce86ed6` consolidated the developer guides and
closed the overhaul. The [Doxygen work](doxygen.md) finished separately.
The inventory and review checklist below describe the December 8 draft.
See the [documentation index](../../../../README.md) for current paths.

Updated December 8, 2026. The documentation is organized by what the
reader wants to do. The root README introduces the project. The docs
index leads to hardware assembly, firmware installation, monitor and
CP/M use, native programming, and reference material.

## 1. Import and organize existing documentation

The wiki import and initial reorganization are in Git. Commit
`91ea263` imported the ten pages from wiki revision
`56466abafadd9059dfeafeb12c4c6b3f6a5b11aa` with matching filenames
and blob IDs. Commit `39cbeaf` moved those pages into the documentation
tree. The [original migration record](https://github.com/jblang/z80ctrl/blob/a421fb237063ad042d025cca123dd41346ba414a/DOCS_PLAN.md#migration-record)
lists the source pages, board photos and bills of materials.
The READMEs alongside source and hardware files give readers a short
description and a link to the guide or reference they need.

### Review inventory

The review included new pages and renamed destinations alongside the pages they replaced.

| Area | Files in the draft |
| --- | --- |
| Index and navigation | `README.md`, `docs/README.md`, `docs/overview.md`, `AGENTS.md` |
| Hardware selection and assembly | `docs/hardware/getting-started.md`, `docs/hardware/classic-assembly-rev34.md`, `docs/hardware/classic-assembly-rev6.md`, `docs/hardware/cpu-ram-rtc.md`, `docs/hardware/io-expander.md`, `docs/reference/classic-jumpers.md` |
| Hardware history and reference | `docs/hardware/breadboard.md`, `docs/hardware/classic-design.md`, `docs/hardware/nextgen-design.md`, `docs/hardware/known-issues.md`, `docs/reference/nextgen-wait-logic.md`, `hardware/iox/README.md`, `hardware/nextgen/README.md` |
| Installation and monitor | `docs/guides/firmware-installation.md`, `docs/guides/monitor.md`, `docs/reference/monitor-commands.md` |
| CP/M and disk images | `docs/guides/romwbw.md`, `docs/guides/cpnet.md` |
| Native programming and interfaces | `docs/reference/dma-and-byte-io.md` |
| Firmware development and verification | `docs/development/build-and-test.md`, `docs/development/firmware-architecture.md`, `docs/development/avr-backends.md`, `docs/development/romwbw-cpnet-implementation.md`, `firmware/README.md`, `firmware/include/README`, `firmware/lib/README`, `firmware/lib/avr/README.md`, `firmware/test/README` |
| Plans and proposed hardware | `docs/plans/front-panel-proposal.md`, `docs/plans/mwait-debugging.md`, `docs/plans/firmware-refactoring.md`, `docs/plans/test-harness.md` |
| Doxygen pilot | `docs/development/doxygen-main.dox`, with configuration changes in `firmware/Doxyfile` and `firmware/.gitignore`. |

Review these moves alongside their replacements.

| Previous path | Replacement |
| --- | --- |
| `docs/hardware/classic-assembly.md` | Getting started and the Rev 3/4 and Rev 6 assembly guides |
| `docs/guides/cpm-and-storage.md` | Direct CP/M on FAT and AltairZ80 disk image guides |
| `docs/hardware/front-panel-proposal.md`, `firmware/FIRMWARE_REFACTORING_PLAN.md`, `firmware/test/HARNESS_PLAN.md` | The corresponding pages in `docs/plans/` |
| `firmware/ROMWBW_CPNET.md`, `guest/TESTS.md`, the test report in `firmware/test/README` | The implementation record, guest tests, and firmware test report in `docs/development/` |
| `guest/REFERENCE.md`, `hardware/nextgen/LUTS.md` | The guest assembly reference and wait logic tables in `docs/reference/` |

The bootloader environment in `firmware/platformio.ini` is also
uncommitted. Review it with the firmware installation guide.

## 2. Verify and fill gaps in the guides and references

### Hardware and installation

Getting started explains what to buy, recommends z80ctrl with the
CPU/RAM/RTC companion board, and explains compatible RC2014 options
and where the separately sourced backplane fits. It then sends the
reader to the Rev 3/4 or Rev 6 assembly guide. Those guides have
step-by-step assembly and embedded BOMs. The CSVs remain available
for Mouser or DigiKey upload. One reference covers jumper settings
across revisions. The companion and I/O expander guides explain
which RTC to populate and select in firmware when both boards are used.

The classic design notes follow the evolution of bus ownership,
clock control, and wait handling. Known issues record the Rev 5
differences and which revisions to avoid. The MWAIT firmware work has
its own plan.

Firmware installation is a separate guide with numbered instructions.
It covers one-time bootloader programming, firmware uploads, and
the serial console. The USBasp command was checked in a PlatformIO
dry run. Flashing a factory chip on the board still needs a USBasp
test.

### Monitor, CP/M, and native programming

The monitor draft runs a first program and then walks through file
management, hardware management, program loading, debugging, and disk
images. Command syntax belongs in the command reference. The overview
helps readers choose among standalone CP/M programs on FAT, AltairZ80
disk images, and RomWBW. The
[direct CP/M guide](../../../../guides/cpm-on-fat.md) uses MBASIC and Bagels to
show how programs read and write files on the SD card. The
[AltairZ80 disk image guide](../../../../guides/altairz80-disk-images.md) covers booting
CP/M 2.2 with two mounted disk images and building the SPL factorial example.
RomWBW and CP/NET have separate setup guides.

The native programming tutorial builds with z80asm and SjASMPlus. It
puts the `.prg` files in `/EXAMPLES` and shows console output,
command-line arguments, SD file access, the timer, the RTC, and I/O
expander access. Both assemblers produced matching binaries. The examples were exercised
in the emulator, with a simulated loopback for the I/O expander.
The DMA and byte-I/O reference is in `a421fb2`. Its raw example
printed `DMA OK` in the emulator.

- [Native z80ctrl programming](../../../../guides/native-programming.md)
- [DMA and byte-I/O reference](../../../../reference/control-interface.md)

## 3. Generate a complete firmware code reference with Doxygen

A pilot build ran with Doxygen 1.18.0 and generated
`firmware/.doxygen/html/index.html`. The draft Doxyfile scans
first-party firmware recursively and excludes vendored FatFs sources,
mocks, and generated output. The first run reported undocumented
symbols. The [Doxygen record](doxygen.md) covers the API audit and final checks.

After review, check the rendered entries for `get_haltmask()`,
`mem_stream_from_file()`, and `channel_mailbox_t` before auditing
the remaining modules. Document public entry points in their owning
headers and cover private helpers, callbacks, and ISRs at their
definitions when callers need their contracts. Cover packed fields,
return values, buffer ownership, and bus or interrupt state where they
affect callers.

Generate from the root with `doxygen firmware/Doxyfile`. Check the
source and symbol coverage along with the warnings. The Rev 6
preprocessor profile needs additional coverage for the AVR128DB64
backend, Rev 3/4 bus code, alternate RTCs, and optional commands.
Once verified, document the tested Doxygen version, command, and HTML
output in the build and test guide.

## 4. Add agent guidance

The root `AGENTS.md` routes firmware, guest assembly, monitor, DMA,
and documentation changes to their respective checks. Check its links
again when the remaining reference and verification moves land.

## 5. Verify each deliverable

- Run `python3 docs/development/check_links.py` after the review edits.
  Check external downloads against the documented hardware revisions,
  including the Rev 6 and I/O expander Rev 2 Gerber archives.
- Verify the revised installation and monitor walkthroughs on Rev 6.
  Record the USBasp bootloader test, RTC retention, UART1 loopback,
  I/O expander loopback, and the raw DMA example when the equipment
  is available.
- Both CP/NET client archives built from the documented RomWBW fork
  revision, and earlier hardware runs covered both CP/NET clients
  and all three documented CP/M variants. A clean ROM and disk-image
  rebuild and a fresh Rev 6 walkthrough are still open. Keep the
  tested commits, image, and slice in the implementation record.
- The [firmware test report](../firmware/firmware-code-review.md#outcome)
  records dated firmware build, host regression, and Open SIMH results.
  Run the firmware checks for firmware changes and rebuild both sets of
  guest binaries when the guest sources change.

## Follow-up assembly illustrations

Start with one top-down KiCad export for the Rev 6 SD breakout step.
Highlight the two mounting rows at J7 and the four resistors beneath
the breakout, and check that the labels read clearly at guide width.
Review that illustration before making the set. Use each revision's
PCB file for the remaining steps, and show which two pins a jumper
covers where the image illustrates a setting.
