# z80ctrl documentation overhaul

Make this repository the home for z80ctrl documentation. Start at the root
README for a project overview and at `docs/README.md` for paths to assemble a
board, use the monitor, boot software, write guest programs, or work on the
firmware. Publish the RomWBW and CP/NET setup and guest protocol, generate a
Doxygen reference for firmware developers, and add concise agent guidance.

## Migration record

- On December 8, 2026, the wiki HEAD matched the planned revision.
  `91ea263` imported all ten files with matching names and Git blob IDs.
  `39cbeaf` moved them to the destinations below without content changes.
- The classic Rev 4 and Rev 6 and companion Rev 2 BOMs were restored
  from z80ctrl commit `505023d`. Their blob IDs match that revision.
  The Rev 4 photo uses its original commit. The Rev 6 and expansion-board
  photos and schematics come from the current tree.
- The classic Rev 6 and I/O expander Rev 2 Gerber links are retained from
  the wiki. The downloaded archives still need inspection against their
  revisions. Use the checked-in KiCad files for design review.
- The [monitor guide](docs/guides/monitor.md) retains native loading,
  file management, and debugging examples. First boot and the live
  `help` command replace the wiki's introductory help transcript. Syntax
  lives in the [monitor command reference](docs/reference/monitor-commands.md).
- Compatible Software, the standalone MBASIC session in Running Programs,
  and the CP/M Disk Images session moved to the
  [CP/M and storage guide](docs/guides/cpm-and-storage.md). The guest source
  README now points to the [guest tutorial](docs/guides/guest-programming.md).
- The classic assembly page's historical AVR Makefile instructions were
  superseded by the PlatformIO procedure in the
  [build and test guide](docs/development/build-and-test.md).
- The [RomWBW](docs/guides/romwbw.md) and [CP/NET](docs/guides/cpnet.md)
  procedures now live with the operator guides. The
  [implementation record](firmware/ROMWBW_CPNET.md#verification-record)
  retains prior observations, port notes, and optional designs. Both client
  archives built at the documented fork revision. The fresh full ROM and
  disk-image rebuild and the board walkthroughs remain open.
- The [local link checker](docs/development/check_links.py) passed, and every
  command in the monitor table was found in the reference. The documented
  guest tutorial built with both assemblers and its example ran with
  the existing prototype emulator. See the December 8, 2026 results in the
  [test report](firmware/test/README).
- The [DMA and byte-I/O reference](docs/reference/dma-and-byte-io.md) covers
  the unified port, service mailboxes, and channel bindings. Its raw system
  info and byte-output example built with both assemblers and printed
  `DMA OK` through the prototype loader. The Rev 6 check remains open.
- The Doxygen pilot, subsequent first-party comment audit, and remaining
  asset and hardware verification are still open.

## Readers and writing style

- Give each page a primary reader and one job. Open with what the reader can
  accomplish and what they need to have ready. Use short paragraphs for
  explanations and bullets for choices, prerequisites, and symptoms. In the
  index, use task names such as “Boot CP/M” that a newcomer will recognize.
- **Tutorials** should sound like someone helping at the workbench. Address
  the reader as “you.” Lead with one working setup, put prerequisites in a
  short bullet list, and number the steps that must happen in order. Label
  host, monitor, and CP/M commands. After each important command, show what
  the reader should see. Put alternatives and troubleshooting after the
  first successful run.
- **References** should answer a lookup quickly. Use headings by command
  family or service, compact tables for comparable values, and bullets for
  conditions, side effects, and errors. Name the buffer, units, and number
  base wherever a value could be ambiguous. Split a wide table at the point
  where a reader would have to scroll sideways to match inputs to results.
- **Design notes and verification records** serve maintainers. Explain the
  current design and the reason for a constraint in the architecture docs.
  Give test configurations, dates, observed results, and open questions in
  the verification records. Link to these from guides when the detail helps
  the reader make a decision.

## 1. Import and organize existing documentation

### Wiki inventory

The inventory covers the ten Markdown files at wiki commit
`56466abafadd9059dfeafeb12c4c6b3f6a5b11aa`. When the migration begins,
clone `https://github.com/jblang/z80ctrl.wiki.git` and check for changes
since that revision. [GitHub wiki](https://github.com/jblang/z80ctrl/wiki)

1. Copy the wiki pages into `docs/` with their original filenames and contents.
   Verify that the names and Git blob IDs match the chosen wiki revision.
   **Commit the unedited import by itself** and record the source wiki commit
   in the commit message.
2. After that commit, move the pages to the destinations below. Make link
   repairs, formatting changes, and content revisions in follow-up commits
   so readers can compare each page with the original.

| Wiki file | Destination | Reader and task |
| --- | --- | --- |
| `Home.md` | `docs/README.md` | A newcomer can choose a starting point by task and board revision. |
| `Board-Assembly-Instructions.md` | `docs/hardware/classic-assembly.md` | A kit builder can select the correct BOM, identify parts and pins, set jumpers, install the bootloader if needed, and reach the upload guide. |
| `Breadboard-Instructions.md` | `docs/hardware/breadboard.md` | Someone reproducing the prototype can identify its firmware, parts, and wiring. |
| `CPU,-RAM,-&-RTC-Board.md` | `docs/hardware/cpu-ram-rtc.md` | A builder can assemble the companion board and check bank selection against the schematic and photo in `hardware/z80ram/`. |
| `Hardware-Design-Notes.md` | `docs/hardware/classic-design.md` | A hardware maintainer can trace bus wiring, clock, `/WAIT`, halt, and SPI behavior for a named revision. |
| `IO-Expander-Board.md` | `docs/hardware/io-expander.md` | An expansion-board owner can choose parts, wire the connectors, set the address and reset line, and test access from the monitor or a guest. |
| `Known-Issues.md` | `docs/hardware/known-issues.md` | A builder troubleshooting a symptom can find affected revisions, a diagnosis, and a documented workaround. |
| `Monitor-User-Guide.md` | `docs/guides/monitor.md` | A new operator can run a first session. A returning user can look up syntax in `docs/reference/monitor-commands.md`. |
| `Software-Design-Notes.md` | `docs/development/firmware-architecture.md` | A firmware contributor can trace a request from the monitor or Z80 to its handler and find the relevant code, tests, and Doxygen contracts. |
| `z80ctrl-Front-Panel.md` | `docs/hardware/front-panel-proposal.md` | A hardware designer can see what was proposed. Check the relationship to `hardware/z80blinken/` before describing what was built. |

- Preserve examples, tables, attribution, and revision notes as pages are
  reorganized. Track where each original section lands if a page is split or
  merged.
- Convert links between wiki pages and headings to relative Markdown links.
  Prefer existing repository photos, schematics, and design files where they
  match the revision. The wiki Git tree has no local assets. Audit its external
  images, BOMs, Gerbers, downloads, datasheets, and old `master` paths. Recover
  revision-specific assets from history or their original source where possible
  and record unresolved assets with their revision and impact. Verify links
  and anchors on GitHub, including links into and out of relocated content.
- Point project READMEs to the imported pages as their corrected versions
  land. Keep the wiki-to-repo mapping in this plan. Check incoming links to
  moved headings as well as the links inside each page.

### Repository document inventory

Use `docs/guides/` for procedures, `docs/reference/` for command and protocol
details, `docs/hardware/` for board documentation, and `docs/development/`
for contributor material. Keep short READMEs where readers land near source
and design files. Link to the canonical guide when material moves.

| Current file | Primary reader | Disposition |
| --- | --- | --- |
| [README.md](README.md) | Prospective or new board owner | Keep the overview, RomWBW and CP/NET summary, license link, and off-site resources. Link to the docs index and starting points. |
| [LICENSE.md](LICENSE.md) | Someone redistributing the project | Retain the licensing terms and attribution at the root. |
| `DOCS_PLAN.md` | Documentation contributor | Track migration, corrections, and verification here. |
| [firmware/README.md](firmware/README.md) | Firmware contributor | Link to `docs/development/build-and-test.md` for build, upload, serial, and host-test procedures. Send users of standalone BDOS to the CP/M guide. |
| [firmware/include/README](firmware/include/README) and [firmware/lib/README](firmware/lib/README) | Contributor navigating the source | Replace PlatformIO boilerplate with the purpose of each directory and a link to the architecture guide. |
| [firmware/lib/avr/README.md](firmware/lib/avr/README.md) | AVR driver maintainer | Keep MCU routing and bring-up notes beside the drivers. Link to the GPIO, UART, SPI, and timer contracts in the headers. |
| [firmware/ROMWBW_CPNET.md](firmware/ROMWBW_CPNET.md) | Port maintainer | Move setup and interfaces into the guides and protocol reference. Retain design decisions, dated results, and proposals. |
| [firmware/FIRMWARE_REFACTORING_PLAN.md](firmware/FIRMWARE_REFACTORING_PLAN.md) | Firmware maintainer | Keep the proposal and baseline. Annotate the old File DMA compatibility condition with the later protocol change. |
| [firmware/test/README](firmware/test/README) | Reviewer checking a build | Record current coverage and Rev 6 footprint by commit and date. Label the historical File DMA and build figures. Link to the runnable procedures. |
| [firmware/test/HARNESS_PLAN.md](firmware/test/HARNESS_PLAN.md) | Test harness developer | Keep the proposal. Correct the RomWBW checkout path and identify local prototype dependencies. |
| [guest/README.md](guest/README.md) | First-time Z80 guest programmer | Keep a source and examples index. Move the tutorial and assembler workflow to `docs/guides/guest-programming.md`. |
| [guest/REFERENCE.md](guest/REFERENCE.md) | Z80 programmer looking up a call | Keep the reference beside `z80ctrl.asm`. Link it from the docs index and guest tutorial and cross-link the raw protocol. |
| [guest/TESTS.md](guest/TESTS.md) | Board or guest software tester | Keep the procedures beside the guest suites and fixtures. Link from the docs index and firmware test guide. |
| [hardware/iox/README.md](hardware/iox/README.md) | I/O expander builder | Replace the wiki pointer with the I/O expander guide and local design files. |
| [hardware/nextgen/README.md](hardware/nextgen/README.md) and [hardware/nextgen/LUTS.md](hardware/nextgen/LUTS.md) | Next-generation board designer | Keep the design, images, and lookup tables beside the KiCad files. Identify board status separately from MCU backend test results. Link from the hardware index. |

## 2. Verify and fill gaps in the guides and references

The firmware baseline for this inventory is the `platformio` branch at
`3228010`. Name the tested z80ctrl and RomWBW revisions in the build and
setup guides. The wiki’s `master` checkout and firmware Makefile describe an
older tree. Verify current behavior against handlers and tests, and board
wiring against the schematic for the revision in hand.

### Rev 6 first boot and monitor

- Make the first walkthrough end with the reader running a program. Starting
  with an assembled Rev 6, give the firmware upload steps, UART0 connection
  at 115200 baud, and a FAT32 card with the checked-in `guest/hello.prg`.
  Show `dir`, `haltsig halt`, and `hello world`, the greeting and argument
  on the console, and the return to the monitor. Link to the assembler tutorial
  once this works. [Guest example and transcript](docs/guides/guest-programming.md#try-the-examples) · [Hello source](guest/hello.asm)
- Give builders a revision and support table. Identify the PlatformIO target,
  board-tested combinations, and prototype or historical designs. Replace
  `make install` and `PAGE_BASE` in the current instructions. Cover first-time
  bootloader installation, the root and firmware build paths, and how to
  diagnose a missing prompt, unreadable SD card, or RAM problems.
  [PlatformIO configuration](firmware/platformio.ini) · [Root shim](platformio.ini) · [Schematics](hardware/classic) · [Bus revision selection](firmware/lib/bus/bus.h)
- Keep monitor walkthroughs for file transfers, loading programs, and
  debugging together. In the command reference, check syntax, aliases,
  build-dependent and help-hidden commands, argument parsing, wildcards,
  paths, and startup scripts against the command table **and** handlers.
  Update the expander guide from `ioxread`/`ioxwrite` and `IOX_BASE` to
  `ioxrd`/`ioxwr`, byte channels, and DMA. Explain port conflicts and jumper
  dependencies. [Command table](firmware/src/cli_commands.h) · [Monitor source](firmware/src) · [Device table](firmware/lib/bus/io_devices.h) · [Port dispatch](firmware/lib/bus/io.c)

### CP/M users and guest programmers

- In `docs/guides/cpm-and-storage.md`, help a CP/M user pick a launch path
  for a `.COM` file, an Altair/SIMH disk, or RomWBW. Show what lives in a
  disk image and what lives in an exported SD directory. Cover drive numbers
  and letters, sector sizes, paths, read-only mounts, flushing and unmounting,
  and mounted-image protection. [Monitor loaders](firmware/src/cpm.c) · [Disk images](firmware/lib/emulation/diskimg.c) · [Floppy controller](firmware/lib/emulation/floppy.c)
- Give owners of older SD cards an upgrade example. Pair the firmware with
  its matching `guest/bdos.bin` for standalone CP/M and show how a native
  program using `filedma.asm` at `0x0B` moves to the handle-based interface
  at `0x07`. Link this note from migrated wiki examples. A port address
  change alone leaves the old mailbox and FatFs object layout in place.
  [Protocol history](firmware/test/README) · [Port map](firmware/ROMWBW_CPNET.md#z80-port-assignments) · [Guest library](guest/z80ctrl.asm)
- Check the guest tutorial with z80asm and SjASMPlus. In the library reference,
  verify entry addresses, register and flag conventions, clobbers, shared
  mailbox lifetime, error handling, and bank requirements. Name the base of
  each offset. For `z8c_fat_stat`, the mailbox returns attributes at `+2`
  and size at `+8..11`. The optional 22-byte result buffer stores size at
  `+0..3` and attributes at `+8`.
  [Guest Makefile](guest/Makefile) · [Wire layouts](firmware/lib/emulation/fat.h) · [FAT handler](firmware/lib/emulation/fat.c) · [FAT mock](firmware/test/fat_mock_test.c)

### RomWBW and CP/NET setup guides

Write `docs/guides/romwbw.md` for the board owner going from a working
monitor to a CP/M prompt. Write `docs/guides/cpnet.md` for someone at that
prompt who wants to read a file from an exported FAT directory. Give a small
SD-card directory tree showing each required file and where to obtain or
build it. Label the sample commands by where the reader types them.

- Cover cloning the fork’s `z80ctrl` branch to the gitignored `guest/RomWBW/`
  and record the tested revision. Document host tools, `make -C guest/RomWBW/Tools`,
  SRecord’s `srec_cat`, exact targets, and artifact paths for
  `RCZ80_z80ctrl` (`MM_Z2`, 512 KiB ROM and 512 KiB RAM) and
  `RCZ80_z80ctrl_ram` (`MM_Z80CTRL`, ROMless 512 KiB RAM). Include the required
  hardware for each and the roles of `z8cdsk`, `z8crtc`, and `z8cser`.
  [RomWBW fork](https://github.com/jblang/RomWBW/tree/z80ctrl) · [Implementation record](firmware/ROMWBW_CPNET.md)
- Show which ROM and disk images to copy to the SD card, the default
  `/ROMWBW/ROMWBW.ROM` and `romwbw [filename]`, and a working
  `/ROMWBW/DISKS.CFG` example with unit, relative path, and `ro`. Explain
  the fallback images, manual mount precedence, disk and slice selection,
  and expected output for CP/M 2.2, ZSDOS, and CP/M 3. Explain Rev 6 `J4`
  `/WAIT` settings with the default Quadrant 0 assignments and any externally
  decoded bank or video peripherals. Cover the stock polled `INTMODE = 0`
  configuration, system timer, and HBIOS clock readback with `WDATE`.
  [ROM loader](firmware/src/cpm.c) · [Image configuration](firmware/lib/emulation/diskimg.c)
- Explain local FAT directory exports, node `00`, drive and user-area
  conventions, path resolution, permissions, and `netmount`, `netunmount`,
  and `netdbg`. Include both `CPN12Z8C.LBR` and `CPN3Z8C.LBR` build or
  extraction steps. Verify CP/M 2.2’s `NULU 4:CPN12Z8C`, extraction,
  `CPNETLDR` and `LOGIN`, and CP/M 3’s `NDOS3` startup. Use a known text
  file to show the FAT directory exported by the monitor, the CP/NET server
  drive, the client drive-letter mapping, and the file contents read in CP/M.
  Show a verified `RDATE` clock readback. Help readers diagnose unavailable
  mounts, a mismatched client package, or missing RTC support.
  [CP/NET implementation](firmware/lib/emulation/cpnet.c) · [Rev 6 verification](firmware/ROMWBW_CPNET.md#verification-record)
- In the CP/M storage guide, explain how to build and deploy `guest/bdos.bin`
  for standalone `.COM` launches, its current-directory and SD-root search
  order, and the FAT-backed `A:` and `netmount`ed `B:`–`H:` mapping.
  Link the 8 KiB block geometry, allocation vector, and supported calls to
  the BDOS protocol section. [Guest Makefile](guest/Makefile) · [BDOS source](firmware/lib/emulation/bdos.c)

### Port `0x07` DMA and byte-I/O reference

Write `docs/reference/dma-and-byte-io.md` for someone implementing a guest
driver.

- Start with a complete transaction. Reading `0x07` resets framing and
  returns `0x5A`. Show the little-endian mailbox address, command byte, and
  when results are available. Assemble and run small Z80 examples for raw
  DMA and byte I/O through the normal guest loader.
- Explain how guests serialize access from mailbox setup through result
  consumption, check 64 KiB boundaries, and keep the correct bank mapped
  for each mailbox and buffer.
- Document channels 0–3 and the control/data semantics of `NONE`, `UART`,
  `ACIA`, `IOX`, and `FAT`. Show Quadrant 0 defaults, the Altair aliases at
  `0x10–0x13`, and channel 3 starting unassigned. Cover monitor `assign` and
  `DMA_CMD_CHAN_CFG` bindings, relocation, flags, protected ports, and reset
  behavior. [Channel declarations](firmware/lib/emulation/channel.h) · [Default mappings](firmware/lib/bus/io.c) · [Guest assembly library](guest/z80ctrl.asm)
- For every opcode, give its number, mailbox size and byte offsets, inputs,
  outputs, flags, units, ranges, and error codes. Identify fields that
  change meaning across commands or on return. Cover observable behavior for
  unsupported commands and bad pointers.

| Opcodes | Coverage |
| --- | --- |
| `0x00–0x04` | Disk init, info, read, write, and floppy info. Cover `dma_disk_mailbox_t`, config and `HD0.IMG` through `HD3.IMG` fallback, 512-byte block I/O, floppy byte count, and write protection. |
| `0x10–0x13` | System info, clock divider, baud, and `.PRG` arguments. Include feature bits and the 5-bit RomWBW `SER_BAUD*` codes. |
| `0x14–0x15` | CP/NET mount, unmount, and info. Cover `cpnet_mount_mailbox_t`, `CPNET_*` flags, and relative paths, `.`, and `..`. |
| `0x16–0x17` | Get and set the 50 Hz timer. Cover `dma_timer_mailbox_t`, `DMA_TMR_F_*`, ticks, seconds, subticks, and IRQ state and acknowledgement. |
| `0x18–0x19` | Channel configuration and info with `channel_mailbox_t`. |
| `0x20–0x25` | RTC time read and write, NVRAM byte read and write, and direct IOX register access. Cover BCD field order, feature detection, and device limits. |
| `0x30–0x41` | `FAT_CMD_OPEN` through `FAT_CMD_GETFREE`, `fat_mailbox_t`, `fat_stat_t`, `FA_*`, `AM_*`, and `FR_*`, four file and two directory handles, cleanup on guest exit, and mounted-image cluster protection. |
| `0x50` | `BDOS_CMD`, `bdos_mailbox_t`, supported calls, the disk parameter block for 8 KiB allocation blocks, the allocation vector, and the `A:` and `netmount`ed `B:`–`H:` mapping. |
| `0xC0–0xC1` | CP/NET DMA send and receive, half-duplex `cpnet_msg_t`, packet length and status conventions, and the supported CP/NET 1.2 and 3.0 functions. |

[DMA](firmware/lib/emulation/dma.h) · [FatFs service](firmware/lib/emulation/fat.h) · [BDOS](firmware/lib/emulation/bdos.h) · [CP/NET](firmware/lib/emulation/cpnet.h)

### Firmware architecture

Give contributors a source map and trace one Z80 I/O request from the run
loop through dispatch to a handler. Connect this to startup, bus ownership,
AVR backends, DMA, byte channels, and the storage path. Link the tests that
exercise each interface. [Firmware entry point](firmware/src/z80ctrl.c) · [Z80 run loop](firmware/lib/bus/z80.c) · [AVR notes](firmware/lib/avr/README.md) · [Host runner](firmware/test/run_host_tests.py)

## 3. Generate a complete firmware code reference with Doxygen

### Configuration and coverage

- Update the [firmware Doxyfile](firmware/Doxyfile). The current configuration
  dates to Doxygen 1.8.13, scans `.` nonrecursively, and enables
  `EXTRACT_ALL`, which suppresses undocumented-member warnings. Document the
  tested Doxygen version and a reproducible root invocation such as
  `doxygen firmware/Doxyfile`. Configure explicit recursive inputs for
  `firmware/src`, `firmware/include`, and first-party code in `firmware/lib`.
  Generate searchable C-oriented HTML in an ignored build directory. Use a
  brief firmware overview as the main page, with groups for the monitor, bus,
  guest services, AVR and peripherals, and utilities. Link the docs index to
  the generation command and the location of the resulting HTML index in the
  contributor guide.
  [Doxygen configuration reference](https://www.doxygen.nl/manual/config.html)
- Include first-party integration code and configuration in `lib/fatfs`,
  including `diskio.c` and `ffconf.h`. Exclude vendored FatFs internals,
  generated output, and mocks from the firmware API. Document test entry
  points and non-obvious fixtures alongside the tests. Keep guest assembly
  register contracts in its source comments and Markdown reference, and link
  to them from the generated firmware docs.
- Exercise Doxygen preprocessing with the Rev 6 board, MCU, and feature
  definitions. Use additional passes or targeted source review for branches
  outside that profile, including AVR128DB64 backends, Rev 3/4 bus code,
  alternate RTC selection, and optional monitor commands. Verify that packed
  mailbox structures, ISR and AVR attributes, and tables driven by macros
  appear as intended. Track coverage against the tracked C and header files,
  including files that a preprocessor profile may hide.
- Use `EXTRACT_ALL = NO` and `EXTRACT_STATIC = YES` in the coverage pass.
  Check for undocumented symbols, bad references, and incorrect or incomplete
  parameter lists. Record the initial warnings and the files actually parsed.
  Check both again as modules land. A quiet build can still omit an entire
  source directory or a conditional interface.
- Test the configuration and comment style on three real entries before
  applying them across the tree. A reader should be able to find the stop
  conditions returned by `get_haltmask()` in one sentence, tell how
  `mem_stream_from_file()` handles a short read and reports partial progress,
  and identify each input and output of the packed `channel_mailbox_t`.
  Check the rendered pages, including which header owns each declaration.
  [Z80 run loop](firmware/lib/bus/z80.c) · [Memory streams](firmware/lib/bus/memstream.c) · [Channel interface](firmware/lib/emulation/channel.h)

### Source comments

- Audit every first-party firmware C and header file. Add file or group
  documentation for module responsibility and invariants. Document every
  public interface. Cover callbacks, ISRs, and static helpers at their
  definitions when the contract is private. Give small functions a concise
  description and capture shared context at the module level. Cover shared state,
  meaningful constants and macros, enum values, and public or wire-format
  fields. Reuse accurate comments and fix stale ones, including incorrect
  `@file` names.
- Put public function comments on the declaration in the owning header and
  private function comments at the definition. Use a short purpose statement,
  plus `@param[in]`, `@param[out]`, `@return`, or `@retval` where they clarify
  the contract. Specify units, ranges, buffer size and lifetime, success and
  failure results, relevant side effects, and resource ownership as needed.
  Link to shared contracts instead of repeating them across wrappers.
- Match detail to consequence. A straightforward accessor can use one
  sentence. A bus, DMA, storage, or interrupt routine may need to say who owns
  the bus, which bank must be mapped, whether it blocks or requires interrupts,
  what gets flushed, and which outputs are valid after failure. Describe
  implementation details when they explain an observable constraint or a
  hardware invariant that a maintainer needs to preserve.
- After the first three entries, review the bus and memory interfaces, DMA
  and storage emulation, AVR and peripherals, utilities, and monitor commands
  module by module. Put any resulting code-behavior questions in the review
  record so the documented contract describes what callers can use today.

## 4. Add agent guidance

Write the root `AGENTS.md` for an agent starting a change in a fresh checkout.
Introduce it with the docs index so it can help with the overhaul itself.
Keep instructions short, imperative, and specific to this repository. Put
shared conventions at the root. Add a nested file only for a directory with
a distinct workflow and describe only the local differences.
[OpenAI’s guide to AGENTS.md](https://learn.chatgpt.com/docs/agent-configuration/agents-md)

- Give exact commands, their working directory, and when to run them. For
  a firmware change, start with the Rev 6 build and host regression commands.
  For guest assembly, point to the two Makefile builds and explain which
  outputs are tracked. Link to setup details in the contributor guides.
- Route common changes directly to the files that must agree. For a monitor
  command, check its handler, `cli_commands.h`, the command reference, and
  dispatch tests. A DMA layout change needs review of the firmware header and
  handler, guest assembly, wire reference, and affected mocks or guest suite.
  Identify `guest/RomWBW/` as a separate checkout for changes involving HBIOS.
- Send prose changes to the link and example checks, and API comment changes
  to the Doxygen build. Put hardware prerequisites and disposable-image
  instructions in the linked validation guide. Use placeholders for local
  serial ports and put dated results in the verification record.
- Try the guidance on two tasks from the root, such as adding a monitor
  alias and editing a tutorial. An agent should be able to find the right
  files and run the relevant check using only the instructions and their
  links. Update those pointers when commands or paths change.

## 5. Verify each deliverable

- **Migration and navigation.** Match every wiki and repository document to
  its destination. Run a repeatable local check for relative links, images,
  and heading anchors. Review external assets against the named board
  revision. Put the local check in the contributor guide for future edits.
- **Tutorials.** Follow the actual written steps starting with the reader’s
  stated equipment and files. For Rev 6, the finish is a greeting and a
  monitor prompt. For RomWBW, it is a CP/M prompt from the selected disk
  and slice. For CP/NET, it is reading the exported file on the chosen client
  drive. Record the revision and configuration used for each walkthrough.
- **References.** Reconcile command names, aliases, and feature guards with
  `firmware/src/cli_commands.h`, default ports with `firmware/lib/bus/io.c`,
  and every DMA opcode and layout with its handler, C header, and assembly
  constants. Try a lookup as a driver author, for example finding the disk
  status byte at mailbox offset 1 and the system-info status byte at offset 0.
- **Documented build and test procedures.** Build Rev 6 with
  `pio run -e rev6` from the root and run
  `python3 firmware/test/run_host_tests.py`. Build guest examples and suites
  with `make -C guest ASSEMBLER=z80asm` and
  `make -C guest ASSEMBLER=sjasmplus`. Compare both outputs with the
  checked-in files. Build the documented RomWBW variants, exercise standalone
  BDOS, and run the affected guest suites and DMA examples with disposable
  media. Record which target was built and which image was actually booted.
- **Evidence for hardware claims.** The existing record reports 58 of 58
  guest checks on the prototype emulator and 57 of 58 across Rev 6 runs.
  The permanent emulator runner is a proposal. Cite the dated run for
  previously observed behavior. Record fresh measurements for new claims and
  list any open board checks, with the equipment needed, alongside the
  results. This matters for UART1 loopback, RTC retention, `/WAIT`, and
  optional sound and video. [Verification record](firmware/ROMWBW_CPNET.md#verification-record) · [Harness proposal](firmware/test/HARNESS_PLAN.md)
- **Code reference.** Run the documented Doxygen command from a clean
  checkout. Resolve first-party documentation warnings, check input and
  symbol coverage, and read a rendered page from each module. Record the
  verified Rev 6 footprint with the build results. Keep generated HTML in
  the documented output directory.
