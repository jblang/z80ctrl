# z80ctrl documentation overhaul

**Complete · 2026-12-09.** Commit `ce86ed6` consolidated the developer
guides and closed the overhaul. The wiki became a set of guides and
references organized by what the reader wants to do.

See the [documentation index] for current paths. The [full plan] lists every
file in the December 8 draft and where each earlier page moved.

## Outcome

- **Wiki import.** Commit `91ea263` imported ten pages from wiki revision
  `56466abafadd9059dfeafeb12c4c6b3f6a5b11aa` with matching filenames and
  blob IDs. Commit `39cbeaf` moved
  them into the documentation tree. The [migration record] lists the source
  pages, board photos and bills of materials.
- **Doxygen.** A pilot build with Doxygen 1.18.0 exposed undocumented
  symbols and gaps in conditional code. The [Doxygen plan] covers the
  audit that followed.
- **Agent guidance.** The root `AGENTS.md` routes each kind of change to its
  checks.

### Hardware and installation

Getting started recommends z80ctrl with the CPU/RAM/RTC board, then leads to
the Rev 3/4 or Rev 6 assembly guide. Each guide includes its parts list, and
the CSV files remain available for Mouser or DigiKey. One reference covers
jumpers for all revisions.

Firmware installation became a separate guide. We checked its USBasp command
in a PlatformIO dry run. Programming a blank chip is still an [open
check][USBasp bootloader].

### Monitor, CP/M and native programming

The monitor guide runs a first program before introducing files, debugging
and disk images. The [CP/M on FAT] guide uses MBASIC and Bagels to show
programs reading and writing the SD card. The [AltairZ80 guide] boots CP/M
2.2 from two disk images and builds the SPL factorial example.

z80asm and SjASMPlus built matching binaries for the [native programming]
tutorial. The examples ran in the emulator, with a simulated loopback for
the I/O expander.

## Original plan

1. Import the wiki and organize it by task.
2. Verify the guides and references and fill the gaps.
3. Generate a complete firmware reference with Doxygen.
4. Add agent guidance.
5. Check links, downloads and hardware procedures.

## Remaining checks

| Item at closeout | Where it went |
| --- | --- |
| USBasp bootloader test | [Open check][USBasp bootloader] |
| I/O expander loopback | [Open check][IOX hardware validation] |
| RTC retention and UART1 loopback | [Optional board tests] |
| Clean RomWBW build and Rev 6 walkthrough | CI builds and boots RomWBW. The [Rev 6 smoke test] covers the board. |
| Raw DMA example on hardware | Checked only in the emulator, where it printed `DMA OK`. |
| Assembly illustrations | Not started at closeout. Now an [open plan][Assembly illustrations]. |

[documentation index]: ../../../../README.md
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/builds-tests-and-documentation/documentation-overhaul.md
[migration record]: https://github.com/jblang/z80ctrl/blob/a421fb237063ad042d025cca123dd41346ba414a/DOCS_PLAN.md#migration-record
[Doxygen plan]: doxygen.md
[USBasp bootloader]: ../../builds-tests-and-documentation/alternate-hardware-checks.md#usbasp-bootloader
[CP/M on FAT]: ../../../../guides/cpm-on-fat.md
[AltairZ80 guide]: ../../../../guides/altairz80-disk-images.md
[native programming]: ../../../../guides/native-programming.md
[IOX hardware validation]: ../../builds-tests-and-documentation/alternate-hardware-checks.md#io-expander-and-peripherals
[Assembly illustrations]: ../../hardware-designs/kicad-updates.md#assembly-illustrations
[Optional board tests]: ../../../hardware-validation.md#optional-tests
[Rev 6 smoke test]: automated-rev6-validation.md#rev-6-results
