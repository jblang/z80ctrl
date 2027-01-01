# Documentation Mermaid diagrams and prose review

**Complete · 2026-12-31.** Audited all 14 planned documentation files across
15 commits (`ba430d3` through `6b7b990`), replacing legacy flowcharts with 13
content-matched Mermaid diagrams and aligning prose and tables with current
firmware, schematics, and host tooling.

## Outcome

- **Implementation commits (parent `master`):**
  - Pass 1 & reorganizations: `ba430d3` ([firmware-architecture.md]),
    `1768024` ([ci-and-releases.md]), `f3e69bd` ([host-integration.md]),
    `1046e80` ([monitor-implementation.md]), `4787f66` ([romwbw-port.md]),
    `d005f18` ([zsdos-runtime.md]), `65ed5c9` ([romwbw.md], [sd-card.md]),
    `6b7b990` ([disassembler.md]).
  - Review refinements: `d2be79d` ([zsdos-runtime.md]), `2cb86ac`
    ([romwbw-port.md]), `e2689ea` ([bdos-service.md]), `46f82e5` and `25aab07`
    ([control-interface.md]), `4fbaccb` ([io-ports.md]), `51b3d0a`
    ([classic-design.md]).
- **Final diagram inventory (13 diagrams across 9 pages, all passing Mermaid
  `12.2.0` parsing):**
  - `packet-beta` (1): [bdos-service.md] (`0003h` IOBYTE).
  - `block-beta` (3): [firmware-architecture.md], [host-integration.md],
    [romwbw-port.md].
  - `stateDiagram-v2` (4): [firmware-architecture.md], [control-interface.md],
    [io-ports.md], [disassembler.md].
  - `flowchart LR` (3): [ci-and-releases.md], [romwbw-port.md],
    [disassembler.md].
  - `sequenceDiagram` (2): [firmware-architecture.md],
    [monitor-implementation.md].
- **Key decisions and deviations from the original plan:**
  - Replaced multi-field `packet-beta` diagrams in [control-interface.md],
    [bdos-service.md] (SNIOS frame), and [disassembler.md] with Markdown
    tables where fixed-width bit boxes obscured variable-length or sparse
    fields.
  - Replaced `block-beta` diagrams in [zsdos-runtime.md], [io-ports.md], and
    [classic-design.md] with structured tables, and aligned [romwbw-port.md]'s
    `block-beta` horizontally using `:2`/`:1` spans and `fill:none,stroke:none`
    labels.
  - Dropped the [cpnet.md] `flowchart LR` on review and reverted [cpnet.md]
    cleanly.
  - Moved `block-beta` accessible titles to YAML frontmatter (`title:`) for
    Mermaid `12.2.0` compatibility.
  - Rewrote [disassembler.md] as a four-generation conversational blog draft
    (*Code Golf with a Z80 disassembler*), adding the unmerged November 2025
    `disasm` branch (`0a76a58`–`1b8c2e3`) and AVR GCC 7.3.0 measurements
    across every round.
- **Verification and limits:**
  - Passed: `python3 -B docs/check_links.py`, `git diff --check`, local
    `mkdocs-sumi` preview build (stubbed Doxygen; `doxygen` is not installed
    in this sandbox), Node Mermaid `12.2.0` `mermaid.parse()` (`13/13`),
    `python3 -B docs/review.py plan`, and user visual review (2026-12-31).
  - Automated headless browser checks were unavailable in this environment
    (earlier headless Firefox timed out; Chrome remote debugging was not
    active), so visual and GitHub `-beta` confirmation relied on the user's
    review. Reopen or follow up if any rendering glitch appears later.

## Original plan

**Problem and goal.** Existing Mermaid diagrams are limited to basic
`flowchart TD` blocks and one minimal `sequenceDiagram`. Some repeat adjacent
tables or prose, while dense hardware, memory-map, wire-format, and
protocol-state sections lack visuals that clarify them.

**Acceptance criteria.**

- Each diagram uses the Mermaid type matched to its content
  (`stateDiagram-v2`, `sequenceDiagram`, `packet-beta`, `block-beta`, or
  `flowchart LR`), includes `accTitle`, avoids hardcoded colors so Sumi's
  light/dark `base` theme works cleanly, and renders without errors or
  clipping in both light and dark modes.
- Surrounding prose and tables complement rather than duplicate the diagrams;
  stale RomWBW `HDSK`/`HDSK0:` references are updated to `Z8CDSK`/`Z8CDSK0:`.
- `python3 -B docs/check_links.py`, `python3 -B .github/ci/edits.py --task
  <scope>`, and `git diff --check` pass cleanly; `-beta` diagrams
  (`packet-beta`, `block-beta`) are checked for GitHub Markdown compatibility
  (or adjusted/noted before merging).

**Starting checkout.** Parent revision `53c66fc` with `guest/RomWBW` at
`860bd9e`. Unrelated local edits in `firmware/.vscode/c_cpp_properties.json`
and `guest/RomWBW` are out of scope.

**Exclusions.** Procedural walkthrough guides without structural ambiguity, PCB
assembly illustrations (tracked in [assembly illustrations]), published blog
posts under [docs/blog/], and gimmicky diagram types (`mindmap`, `pie`,
`quadrantChart`, `journey`, `gantt`).

**Renderer and technical notes.**

- `mkdocs-sumi==0.6.1` bundles Mermaid `12.2.0` locally with lazy per-diagram
  chunks and `theme: 'base'` light/dark CSS variables. Do not hardcode
  `style ... fill:#...` colors; follow the [documentation style guide] for
  79-column wrapping and reference-style links in guides and hardware pages.
- Verified source facts:
  - [io.c] asserts `/BUSRQ` and waits for `/BUSACK` to release `/WAIT` on
    every waited port cycle, not just deferred DMA. A DMA callback uses that
    granted bus window for RAM access before releasing `/BUSRQ`.
  - Rev 6 direct-AVR vs MCP23S17 pin split is verified from [bus.h] and
    [bus_rev56.h].
  - `Z8CDSK0:` device output is verified from [romwbw.py].
  - [control-interface.md] notes that native `20h–2Fh` block commands cancel
    pending staged `FDh` writes; that cancellation path is currently missing
    from [io-ports.md].

## Steps

### Pass 1 — Existing diagrams, surrounding prose, and stale RomWBW transcripts

1. [firmware-architecture.md]
   - Replace the bus-ownership `flowchart TD` with `stateDiagram-v2`
     (composite `AVR owns bus` vs `Z80 owns bus`, distinguishing monitor
     prompt, paused guest retaining handles/state, `reset`, `/WAIT`, and
     `/BUSRQ`→`/BUSACK` for both sync release and deferred DMA). Rename the
     heading to *Bus ownership and execution states* and tighten the intro.
   - Upgrade the DMA `sequenceDiagram` with `Wait latch (J4)`, activation
     bars, and an `alt` grant/timeout branch. Tighten prose so it explains
     *why* rather than re-narrating arrows.
2. [ci-and-releases.md]
   - Rebuild the Pages pipeline as `flowchart LR`, grouping parallel component
     builds with explicit built-vs-reused paths feeding `z80ctrl-rev6.zip`,
     package test, docs, and deploy.
   - Condense the two inline reuse examples into one concise rule while
     keeping manifest verification, `downloads/`, and the PR non-deploy rule.
3. [host-integration.md]
   - Replace `flowchart TD` with a `block-beta` layered architecture (real
     firmware vs host shims `board.c` + `RZ80` + `fat_image.h` vs external FAT
     image/`mtools`/staged card).
   - Reorder paragraphs so firmware-vs-shim prose precedes the diagram and
     `mtools`/RomWBW/CP/NET file inspection follows it.
4. [disassembler.md]
   - Replace the redundant decode `flowchart TD` with `packet-beta` bit
     layouts (opcode `xx yyy zzz` and literal token `[len-1 | slot]`), trim
     bit-counting prose, and qualify hardcoded current-map indices (`16`,
     `38`, `40`, `72`).
   - Add `stateDiagram-v2` for `instruction_start` M1 prefix stepping and
     tighten the transition table around `DD CB 05 46 00` and the 4-prefix
     bound.
   - Split the 20-node build `flowchart TD` into a compact `flowchart LR`
     (3 include phases) plus a `block-beta` flash layout (`literals`,
     `opcodes.luts`, 3-column `opcodes.templates` stride) and focus prose on
     *why*.
5. [romwbw.md]
   - Update stale `HDSK0:` labels in the two boot transcripts to `Z8CDSK0:`.
6. [sd-card.md]
   - Update stale `HDSK0:`/`HDSK1:` labels in the RomWBW disk upgrade
     transcript and prose references (`HDSK0:0`, `HDSK0:3`, `HDSK1:0`,
     `HDSK1:3`) to `Z8CDSK0:`/`Z8CDSK1:`.

### Pass 2 — New high-value diagrams and prose tightening

7. [romwbw-port.md]
   - Add a side-by-side `block-beta` comparing `MM_Z80CTRL` (two 32 KiB
     windows, port `78h`, bank 15 common) and `MM_Z2` (four 16 KiB windows,
     `78h–7Ch`) and tighten the config table.
   - Fix stale SIMH `HDSK` (`0`/`1` status) text in *Read a block into another
     bank* to `Z8CDSK` (`20h–2Fh`, HBIOS status codes).
   - Add `flowchart LR` for `PIP A:=K:HELLO.TXT` showing `NDOS` routing local
     `A:` vs mapped `K:` onto FatFs/SD.
8. [zsdos-runtime.md]
   - Add a `block-beta` 64 KiB Z80 memory map (`0000h–00FFh`, `0100h–F0FCh`,
     `F0FDh–FEFFh`, `FF00h–FFFFh`) and trim the address table to
     initialization ownership.
   - Replace the ASCII kernel stack block with a side-by-side `block-beta`
     (Function 11 via `save_a` vs Function 20 direct to `dos_exit`).
9. [monitor-implementation.md]
   - Add a `sequenceDiagram` with a `par` block for ZMODEM double-buffered RX
     (UART0 ISR decoding into the spare 1 KiB buffer while foreground writes
     the verified buffer via FatFs).
   - Split the dense RX paragraph into windowing/double-buffering vs
     write-failure cleanup.
10. [control-interface.md]
    - Add a `stateDiagram-v2` for per-command control transactions (`Idle`,
      `Receiving operands`, `Executing`, `Draining reply`, any-state `CTRL`
      abort, `00h` cancel, early `DATA` → `FFh`, missed grant → `FFh`) and
      separate the one-time `01h` SYSINFO probe from the per-command numbered
      steps.
    - Add `packet-beta` bit/byte layouts for the external expander command
      byte (`88h–BFh`), SPI selection byte (`03h`), native PRG 6-byte header,
      and SYSINFO feature/route layout where helpful; trim prose bit-counting
      sentences and cross-link [romwbw-port.md] for banking.
11. [bdos-service.md]
    - Add `packet-beta` diagrams for IOBYTE (`0003h`) and the CP/NET SNIOS
      packet frame.
    - Drop the prose bit-pair enumeration for `0003h` and condense the 6-row
      CP/NET header table to a compact field-values summary.
12. [io-ports.md]
    - Add a `block-beta` showing the 256-port space in J4's four quadrants
      (`00h–3Fh`, `40h–7Fh`, `80h–BFh`, `C0h–FFh`) and tighten the dense
      opening paragraph.
    - Add a `stateDiagram-v2` for HDSK (`FDh`) staged writes (6 parameter OUTs
      → staged → commit on status IN vs cancel by `01h` reset / 32× recovery,
      unmount, or native `20h–2Fh` block command) and add the missing
      `20h–2Fh` cancellation note to the prose.
13. [classic-design.md]
    - Add a Rev 6 `block-beta` diagram of ATmega1284P direct pins (`A0–A7`,
      `D0–D7`, `/RD`, `/WR`, `CLK`, `/BUSREQ`, `/BUSACK`, `/WAIT`, `IOXINT`)
      vs MCP23S17 Port B (`A8–A15`) and Port A (`/M1`, `/RESET`, `/INT`,
      `/IORQ`, `/NMI`, `/HALT`, `/MREQ`, `MWAIT`) vs 74HCT139 (J4 wait decoder
      plus SPI chip selects `SD_CS`, `IOXCS`, `AUXCS1`, `AUXCS2`).
    - Reorder *Z80 Bus Interface* to lead with the current Rev 6 layout before
      summarizing Rev 1–5 evolution.
14. [cpnet.md]
    - Add a compact `flowchart LR` mapping `/SHARE` on SD → monitor
      `share C /SHARE` (`C:`) → CP/M `NETWORK K:=C:[0]` (`K:`), alongside `A:`
      inside `/ROMWBW/HD0.IMG`, with one short framing sentence.

## Progress and evidence

- **2026-12-31 — Pass 1 and Pass 2 applied (14 files).** Upgraded all six
  existing Mermaid blocks, added new diagrams across eight docs, tightened
  surrounding prose/tables to reduce duplication, updated
  [monitor-implementation.md] for the renamed bus-ownership heading anchor,
  and updated stale RomWBW `HDSK`/`HDSK0:`/`HDSK1:` references in [romwbw.md],
  [sd-card.md], and [romwbw-port.md].
- **Adjustments caught by Mermaid 12.2.0 parser validation:**
  - `block-beta` in Mermaid 12.2.0 rejects `accTitle:` inside the diagram body;
    moved accessible titles to YAML frontmatter (`title:`) on all seven
    `block-beta` diagrams.
  - [firmware-architecture.md] sequence diagram initially inactivated
    participant `A` inside both `alt`/`else` branches; moved `/BUSRQ` release
    and `deactivate A` once after `end`.
- **Verification (local sandbox):**
  - `mkdocs-sumi` scratch preview built all 26 `<pre class="mermaid">` blocks
    with lazy Mermaid loading enabled (`mermaid` feature detected on all 12
    diagram pages).
  - Node parse validation against the bundled Mermaid `12.2.0` ES module
    passed **13/13** (`0` failed): 1 `packet`, 3 `block`, 4 `stateDiagram`,
    3 `flowchart-v2`, and 2 `sequence`.
- **2026-12-31 — [firmware-architecture.md] top-down reorganization
  (`ba430d3`).** Added *System layers and execution model* (with a `block-beta`
  layer diagram using frontmatter `title:`), *Startup and hardware detection*
  (`main()` order), *Fast run loop vs. software-clocked debugger*, *Build
  configuration and board targets*, and *Where to go next*. Merged the `io.c`
  port table and shared service notes into *Guest I/O dispatch and DMA
  handoff* (fixing `20h–2Eh` to `20h–2Fh`), and added missing host tests and
  modules (`dma_mock_test.c`, `memory16_mock.c`, `mmc.c`, `sn76489.c`,
  `sst39sf0x0.c`, `benchmark.c`, `coleco.c`, `hardware.c`) to *Handlers and
  matching tests*. All three diagrams on the page parsed cleanly in Mermaid
  `12.2.0`.
- **2026-12-31 — [ci-and-releases.md] top-down reorganization (`1768024`).**
  Added *Workflow and script map* (with pinned CI tool versions), *How a push
  or pull request runs* (moving *Check edits* into chronological order and
  documenting `cancel-in-progress: false`, Clang 22 + AVR headers, and
  integration seeds `0`/`42`), *Change selection rules* (adding
  `guest/RomWBW`, `guest/assets/` + `SIMHBOOT.BIN`, `host.py`/`targets.py`, and
  the `z80ops.asm`/`disasm.py` caveat), and *Cross-platform checks*
  (`native.yml` filters, macOS quirks, and `guest` incremental/archive
  checks). Added `schema_version`, required files, `package.py` subcommands,
  and `docs/review.py clients` while preserving the existing `flowchart LR`
  and all incoming anchors.
- **2026-12-31 — [host-integration.md] reorganization and accuracy fixes
  (`f3e69bd`).** Grouped all five suite sections under *What each suite
  checks*, added *Environment variables* and *Harness files* tables, updated
  *Replay a boot* to 22 64 MiB images (removing stale `incompatible`, updating
  `sparse`, and adding `old-rom`, `mounts`, `debug-halt`, `zsdos-clock`,
  `iowait-00-3f`, and `bad-{count,revision}-{22,3}`), noted FAT image locking
  on startup/exit, and updated *Simulated peripherals* to match `build.py`
  feature defines. All ten incoming anchors and the existing `block-beta`
  diagram were preserved.
- **2026-12-31 — [monitor-implementation.md] refocused on `firmware/src/`
  (`1046e80`).** Added a source layout table, the full `cli.c`
  dispatch/HEX/usage-tag pipeline, a 4-loader comparison table (`.PRG`,
  `.COM`/ZSDOS, AltairZ80 floppy, RomWBW
  `identify_rom()`/`stream_rom()`/mount lock), removed the stale RomWBW HDSK
  sentence from *AltairZ80 floppy boot*, and merged file/memory/streaming/
  serial helpers with *ZMODEM transfers* under *Memory, file, and serial
  transfers* while preserving all incoming anchors and the ZMODEM
  `sequenceDiagram`.
- **2026-12-31 — [romwbw-port.md] accuracy updates (`4787f66`, `2cb86ac`).**
  Added `SBC_simh_z80ctrl` to the configuration table, linked `monitor loader`
  and *guest loaders*, renamed `[HDSK handler]` to `[Block disk / HDSK
  handler]`, documented `python3.c` and mtime checks on Windows, listed all
  five atomically staged files (`source.txt`, `license.txt`, `gpl3.txt`) and
  `hd0.img` size check, added `iowait-00-3f`, `old-rom`, `mounts`,
  `debug-halt`, `bad-{count,revision}-{22,3}`, and `docs/review.py clients` to
  *Verify a change*, aligned the `MM_Z80CTRL`/`MM_Z2` `block-beta` diagram
  horizontally with `:2`/`:1` spans and `fill:none,stroke:none` labels, and
  updated all 11 RomWBW GitHub fork links to `860bd9e`.
- **2026-12-31 — [zsdos-runtime.md] polish (`d005f18`, `d2be79d`).** Noted
  `bdos_capture_launch_root()`, `cboot` `iobyte` (`0003h`) and `SYSINFO`
  (`01h`) verification, `selected_valid` setter caching, `host-win`, and the
  BDOS host unit test mocks (`bdos_mock_test.c`, `bdos_files_mock_test.c`),
  then refocused the page on z80ctrl's modifications to ZSDOS 1.1 with links to
  the original ZSDOS manuals and upstream source. Replaced the memory-map
  `block-beta` diagram and separate init table with one combined 64 KiB table
  and removed the kernel-stack `block-beta` diagram and unmodified `CALL 5`
  walkthrough.
- **2026-12-31 — [cpnet.md] diagram dropped on review.** Reverted [cpnet.md]
  to `HEAD`, removing the `flowchart LR` and its framing sentence: it
  introduced unfamiliar syntax before the first step, mixed in the unrelated
  `/ROMWBW/HD0.IMG` → `A:` path, and flowed left-to-right opposite the
  `share`/`NETWORK` syntax. The prose under *Start CP/NET and map the drive*
  already explains the mapping where it is used.
- **2026-12-31 — [bdos-service.md] reviewed and SNIOS frame `packet-beta`
  reverted (`e2689ea`).** Kept the `0003h` IOBYTE `packet-beta`, restored the
  6-row offset table for the CP/NET SNIOS frame (avoiding a misleading
  fixed-width `msg` field and duplicated bullet list), and fixed `50h` client
  scopes, `reset_pending`/wrap error notes, the SNIOS `38`/`39` split,
  dangling `[Direct launch settings]` link, hex notation, and the `snios.asm`
  link.
- **2026-12-31 — [control-interface.md] reviewed and reorganized (`46f82e5`,
  `25aab07`).** Added an opcode-range map, reordered sections by ascending
  opcode, added `Execute --> Idle: 0-reply cmd` to the `stateDiagram-v2`,
  clarified unknown opcodes/bidirectional `88h–BFh`/missed-grant replies,
  replaced all five `packet-beta` diagrams with Markdown tables (only the
  `stateDiagram-v2` remains), fixed native FAT, IOX/SPI, and PRG accuracy
  gaps, and removed the stale `1Bh` and retired-firmware upgrade notes.
- **2026-12-31 — [io-ports.md] reviewed and J4 `block-beta` replaced
  (`4fbaccb`).** Replaced the 4-quadrant `block-beta` and split port tables
  with one unified J4 quadrant/`SW`/`HW` table, refined the `FDh`
  `stateDiagram-v2` (`32x OUT 01h` / `OUT (any)`), added Rev 5/6 J4 autodetect
  and ACIA exit-sync notes, tied the CP/M 3 banking note to SIMH
  `0Bh–0Dh`/`12h`, and removed all legacy port mentions.
- **2026-12-31 — [classic-design.md] reviewed and `block-beta` replaced
  (`51b3d0a`).** Replaced the Rev 6 bus `block-beta` with a schematic-verified
  signal-assignment table (fixing `SPIA0–1`, `U1A`/`U1B` halves, `USER1–6`,
  and `MWAIT`/`D3`), and added the Rev 5/6 `GPA`/`GPB`/`/SDCD`, `J9`, and
  `1 kΩ` `R3–R6` details.
- **2026-12-31 — [disassembler.md] rewritten as a blog post draft
  (`6b7b990`).** Rewritten as *Code Golf with a Z80 disassembler* in
  conversational first-person prose covering all four shipped generations
  plus the unmerged November 2025 `disasm` branch (`0a76a58`–`1b8c2e3`), with
  AVR GCC 7.3.0 linked Flash/SRAM measurements for every round, the current
  4-byte `window[4]`/`fputs` and `ALWAYS_INLINE` code (`7da7427`/`ed6ad48`),
  the `stateDiagram-v2` and `flowchart LR` diagrams, and tables replacing the
  two `packet-beta` and one `block-beta` diagrams.

## Closeout verification

- `python3 -B docs/check_links.py`, `git diff --check`, and
  `python3 -B docs/review.py plan docs/developer/plans/complete/builds-tests-and-documentation/mermaid-diagrams.md`
  passed after archiving.
- All 13 final Mermaid diagrams passed `mermaid.parse()` against Mermaid
  `12.2.0` (`mkdocs-sumi==0.6.1`).
- User reviewed and approved archiving the plan on 2026-12-31.

[assembly illustrations]: ../../hardware-designs/kicad-updates.md#assembly-illustrations
[docs/blog/]: ../../../../blog/README.md
[documentation style guide]: ../../../style-guide.md
[io.c]: ../../../../../firmware/lib/bus/io.c
[bus.h]: ../../../../../firmware/lib/bus/bus.h
[bus_rev56.h]: ../../../../../firmware/lib/bus/bus_rev56.h
[romwbw.py]: ../../../../../firmware/test/integration/romwbw.py
[firmware-architecture.md]: ../../../firmware-architecture.md
[ci-and-releases.md]: ../../../ci-and-releases.md
[host-integration.md]: ../../../host-integration.md
[disassembler.md]: ../../../../drafts/disassembler.md
[romwbw.md]: ../../../../guides/romwbw.md
[sd-card.md]: ../../../../guides/sd-card.md
[romwbw-port.md]: ../../../romwbw-port.md
[zsdos-runtime.md]: ../../../zsdos-runtime.md
[monitor-implementation.md]: ../../../monitor-implementation.md
[control-interface.md]: ../../../../reference/control-interface.md
[bdos-service.md]: ../../../../reference/bdos-service.md
[io-ports.md]: ../../../../reference/io-ports.md
[classic-design.md]: ../../../../hardware/classic-design.md
[cpnet.md]: ../../../../guides/cpnet.md
