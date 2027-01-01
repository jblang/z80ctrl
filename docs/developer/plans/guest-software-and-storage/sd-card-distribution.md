# SD card software distribution

**Open · 2026-12-31.** Plan agreed; implementation not yet started.

**Next.** Finalize the declarative catalog manifest (RomWBW paths and
SHA-256-pinned external archive URLs) and run a standalone `zsdos.bin`
compatibility check on the core `/TOOLS` binaries in the host emulator before
wiring up [guest_build.py].

## Original plan

Starting from `ad8be7d` (RomWBW pin `860bd9e`), complete the packaged
`sd_card/` distribution in `z80ctrl.zip`.

The prepared card currently contains only monitor examples, automated test
binaries, `zsdos.bin`, minimal SIMH boot/demo disks (including unwanted
`128SSSD.IMD` and `APPLEIICPM.DSK` assets), and the RomWBW combo image. Users
must manually fetch editors, compilers, utilities, and games from external
archives before z80ctrl feels like a usable CP/M workstation.

**Observable result.** A newly prepared SD card boots into a focused,
opinionated CP/M and Z80 environment out of the box—both standalone on FAT
(via `zsdos.bin` and a default `/TOOLS` search path) and under SIMH or
RomWBW—with:

- One best-in-class tool per job, plus exceptions strictly justified by
  compatibility with notable CP/M software or toolchains (`Z80ASM`, `M80`/`L80`,
  DR `MAC`/`RMAC`/`LINK`, `ZSID` + `DDT`, `HI-TECH Z80 C`, `Turbo Pascal`,
  `MBASIC`/`BASCOM`, `BBC BASIC`, `FORTRAN-80`, `PL/I-80`, `DX-Forth`, `SPL`).
- VT100/ANSI-configured `ZDE 1.9` and classic `ED`, monitor-useful CP/M and
  ZSDOS utilities (`PIP`, `ED`, `ASM`, `LOAD`, `DDT`, `ZXD`, `FILEATTR`,
  `ZCAL`, `ZCNFG`, `LBREXT`, plus `COPY.COM` if needed for
  wildcards/timestamps), and one best-in-class tool per job (`LSWEEP`, `QL`,
  `COMPARE`, `FIND`, and one archive tool per format) — dropping utilities
  shadowed by or redundant with monitor built-ins (`STAT`, `DUMP`, `HELP`,
  `TD`, `TESTCLOK`).
- A tight, curated game set (Creative Computing BASIC games, *Colossal Cave
  Adventure*, *Zork I–III* built from MIT source + `VEZZA`,
  *Nemesis*/*Dungeon Master*, *Sargon*, and *Ladder*).
- Well-crafted, fun, historically interesting, or new-retro compilable examples
  (including games) for each language package directory—especially compilers
  that ship few samples—plus `/DEV/ASM/` for the included assemblers.
- Basic SIMH disks (`CPM2.DSK`, `CPM3.DSK`, `APP.DSK`) plus empty 8 MiB
  `I.DSK`–`L.DSK` hard disk images ready to mount, with `128SSSD.IMD` and
  `APPLEIICPM.DSK` removed.

**Scope.**

- **In scope:** Standalone FAT layout (`/AUTOEXEC.Z8C`, `/TOOLS/`, `/DEV/<pkg>/`,
  `/GAMES/`, `/DOCS/`), `/SIMH/` cleanup and disk updates (remove
  `128SSSD.IMD`, `APPLEIICPM.DSK`, committed `guest/assets/I.DSK`, and
  redundant `HD.DSK`; generate empty `I.DSK`–`L.DSK`), deterministic staging in
  `firmware/scripts/`, CI and packaging integration, host emulator smoke tests,
  user/developer documentation updates, and z80ctrl native language bindings and
  optional native-feature enhancements for source-available tools.
- **Out of scope:**
  - Proprietary Infocom titles beyond MIT-licensed *Zork I–III* (e.g.
    *Hitchhiker's Guide*, *Planetfall*, *Trinity*) as well as Infocom's
    original CP/M interpreters, box art, and manuals.
  - Bulky multi-megabyte PDF manuals in `z80ctrl.zip` (link to online manuals
    in the web documentation instead).
  - Firmware changes to [searchpath.c] (keep the startup path empty in
    firmware and set `/TOOLS` via `/AUTOEXEC.Z8C` so firmware flash/SRAM and
    bare-card tests stay unchanged).
  - Expanding `romwbw/hd0.img` beyond the existing 6-slice `hd1k_combo.img`
    (RomWBW users access the standalone FAT tree via CP/NET `share`,
    preserving upgrade compatibility and the 64 MiB [romwbw.py test image];
    WordStar 4 stays on RomWBW slice 5).

## Agreed design decisions

| Decision | Choice and rationale |
| --- | --- |
| Selection principle | **One best-in-class tool per job.** Avoid overlapping tools in the same category. A second tool earns an exception only if it builds notable CP/M software or pairs with another included toolchain (for example, `M80`/`L80` with Microsoft compilers, DR `MAC`/`RMAC`/`LINK` for CP/M system source, `DDT` alongside `ZSID` for 8080 mnemonics, and `LBREXT` alongside `NULU` to restore ZSDOS timestamps). Include only CP/M and ZSDOS utilities that add real value from the z80ctrl monitor, avoiding tools shadowed by built-ins in `firmware/src/cli_commands.h` (such as `dump`, `help`, `date`) or tools like `STAT` whose output is misleading under `zsdos.bin`'s virtual 8 MiB DPB. |
| Delivery model | Primarily standalone FAT directories runnable directly from the monitor via `zsdos.bin` (and accessible from RomWBW via CP/NET `share`), plus SIMH `CPM2.DSK`, `CPM3.DSK`, `APP.DSK`, and four empty 8 MiB `E5h`-filled hard disk images (`I.DSK`–`L.DSK`), alongside the existing `/romwbw/` ROM and combo image. |
| Default search path | Ship `/AUTOEXEC.Z8C` containing `path /TOOLS`, leaving 3 of the 4 `SEARCHPATH_COUNT` slots in [searchpath.c] free for users. Keep `/TOOLS/` lean and collision-free: everyday editors, core assemblers/linkers/debuggers, `MBASIC`, and core utilities only. Put larger compilers and language suites in `/DEV/<pkg>/` with example code. |
| Licensing policy | Match RomWBW's retro-distribution policy minus high-risk commercial games: include vintage Digital Research, Microsoft, Borland, and public-domain/freeware CP/M software and classic games; omit proprietary Infocom titles (include *Zork I–III* only by building `.Z3` story files from Microsoft/Activision's MIT-licensed `historicalsource/zork{1,2,3}` ZIL repos paired with GPLv2 `VEZZA`). Document provenance and third-party notices (including MIT and GPLv2 notices/source links) in `/DOCS/LICENSES.TXT`. |
| Sourcing & reproducibility | Stage everything already present in the pinned `guest/RomWBW` submodule directly from `guest/RomWBW/Source/Images/` and `guest/RomWBW/Binary/Apps/` (zero Git repo bloat). SPL (`SPL.COM`, `SPLERROR.DAT`, `SPLRTLB.REL`, `SPL.TXT`, and `.SPL` examples) is already present in `guest/assets/APP.DSK`; Peter Schorn's `spl.zip` adds the self-hosting compiler and runtime sources if we want full source on the card or for native runtime work. Build `ZORK1.Z3`–`ZORK3.Z3` reproducibly from pinned commits of `historicalsource/zork{1,2,3}` using `ZILF`/`ZAPF` (rather than copying Infocom's historical binaries from `d_games`/`d_infocom`), paired with a standalone CP/M VT100 `VEZZA` build (not `VEZZA-RW.COM`) from `guest/RomWBW/Source/Images/d_infocom/u15/`. Source external packages not in RomWBW (`QL`, DR `PL/I-80`, `DX-Forth`, `ccgames.zip`, `Ladder`, and optionally `spl.zip`) via SHA-256-pinned downloads cached by the build system following [host_tools.py], with a local cache override for offline builds. |
| Terminal defaults | Pre-configure screen-oriented editors (`ZDE 1.9`), `Turbo Pascal 3.01A` (`TINST`), and terminal games for VT100/ANSI (80×24) so they work cleanly in Minicom, PuTTY, and modern terminals. |
| SIMH disk cleanup | Remove unwanted `128SSSD.IMD` and `APPLEIICPM.DSK`. Generate empty 8 MiB `E5h`-filled `I.DSK`, `J.DSK`, `K.DSK`, and `L.DSK` at staging time (matching `create_hard_disk()` in [guest_build.py], marked `Precious` so local re-staging never clobbers user data). Retire committed 8 MiB `guest/assets/I.DSK` and redundant `HD.DSK`, updating docs and [simh.py] to use `I.DSK`–`L.DSK`. |

## Priority tiers

Ship what users clearly need first, add valuable extras incrementally, and
treat experiments as optional—some may not end up in the distribution.

### Priority 1 — Essential baseline (ships first; required to finish this plan)

- `/SIMH/` cleanup: keep `CPM2.DSK`, `CPM3.DSK`, and `APP.DSK`; generate empty
  8 MiB `I.DSK`–`L.DSK`; remove `128SSSD.IMD`, `APPLEIICPM.DSK`, committed
  `guest/assets/I.DSK`, and redundant `HD.DSK`.
- `/AUTOEXEC.Z8C` (`path /TOOLS`) and core monitor-useful `/TOOLS/`: `ZDE 1.9`
  (VT100/ANSI), `ED`, `Z80ASM`/`SLRNK`/`SLRIB`, `M80`/`L80`/`LIB80`/`CREF80`,
  `MAC`/`RMAC`/`LINK`/`LIB`/`LOAD`/`ASM`/`XREF`, `ZSID`, `DDT`, `MBASIC`,
  `ZXD`, `FILEATTR`, `PIP`, `LSWEEP`, `QL`, `COMPARE`, `FIND`, `NULU`,
  `LBREXT`, `CRUNCH`/`UNCR`, `UNARC`, `UNZIP`, plus `ZCAL`/`ZCNFG` and optional
  `COPY.COM` if justified.
- Core in-repo `/DEV/` toolchains already present in `guest/RomWBW` or
  `APP.DSK` (`HI-TECH Z80 C 3.09`, `Turbo Pascal 3.01A` VT100, `BASCOM`,
  `BBC BASIC`, `FORTRAN-80`, `SPL`, and `/DEV/ASM/`), each with working
  compilable example(s).
- Core `/GAMES/` (`CCGAMES`, *Colossal Cave Adventure*, *Zork I–III* from MIT
  ZIL build + `VEZZA`, *Nemesis*/*Dungeon Master*, *Sargon*, and *Ladder*).
- Deterministic staging pipeline, `/DOCS/README.TXT` and `/DOCS/LICENSES.TXT`,
  automated host smoke tests, documentation updates, and Rev 6 VT100
  spot-checks.

### Priority 2 — High-value incremental additions (after baseline ships)

Each item earns its slot independently and does not block Priority 1:

- External-sourced languages: DR `PL/I-80` (`/DEV/PLI/`) and `DX-Forth`
  (`/DEV/FORTH/`).
- Richer curated games, benchmarks, and historical/new-retro examples for
  sparse compiler directories.
- One-word `.Z8C` launcher and tour scripts (`CPM2.Z8C`, `CPM3.Z8C`,
  `TOUR.Z8C` / `README.Z8C`).
- Native z80ctrl language bindings (`Z80CTRL.H`/`LIBZ8C.LIB`, `Z80CTRL.INC`,
  `Z80CTRL.FTH`, `Z80CTRL.SPL`, and `/DEV/ASM/` include files).

### Priority 3 — Optional and experimental ideas (non-mandatory)

Evaluate selectively; defer or drop anything whose value does not justify its
size or maintenance cost:

- Cross-language benchmark mini-suite (shared *Byte* Sieve and/or ASCII
  Mandelbrot timed via `UPTIME_MS` `12h`).
- Tiny native `.PRG` monitor utilities filling real gaps (`DF.PRG` via
  `GETFREE` `3Ah`, `TREE.PRG` via `OPENDIR`/`READDIR`, byte-exact paginated
  `HEXDUMP.PRG` via native FAT).
- Additional legally free modern Z-machine interactive fiction stories (such as
  *Curses*, *Anchorhead*, or *Bronze*). `VEZZA` itself is already bundled with
  *Zork I–III* in Priority 1.
- Optional hardware showcase demos (`/EXAMPLES/HW/`) for TMS9918A video
  (`FONT.BIN`), SN76489 sound (VGM/chiptune), MSX keyboard, and MCP23S17 IOX
  GPIO/SPI.
- Upstream source-available native enhancements (`BBCBASIC`
  `TIME`/`TIME$`/FAT/SN76489 hooks, `ZDE 1.9` native FAT paths or banked-RAM
  buffers, `UPTIME_MS`/`SET_SPEED`-paced games).
- Selective survey of broader Z80, CP/M, and RCBus community / modern-retro
  development efforts—adopt only standout, well-maintained pieces that
  genuinely improve the z80ctrl experience without bloating the card.

## Card directory layout

| Path | Role |
| --- | --- |
| `/` | `zsdos.bin`, `FONT.BIN`, `SIMHBOOT.BIN`, `SIMHBOOT.TXT`, and default `AUTOEXEC.Z8C` (`path /TOOLS`). |
| `/TOOLS/` | On default `path`: everyday editors, core assemblers/linkers/debuggers, `MBASIC`, and one best-in-class utility per job (zero filename conflicts). |
| `/DEV/<pkg>/` | Self-contained compiler and language directories, each with compilable or runnable example source, plus `/DEV/ASM/` for the included assemblers. |
| `/GAMES/` | Tight, curated set (`CCGAMES/DISK1/`, `CCGAMES/DISK2/`, `ADV/`, `ARCADE/`). |
| `/DOCS/` | `README.TXT`, `LICENSES.TXT`, and concise plain-text quick references. |
| `/EXAMPLES/`, `/TESTS/`, `/SIMH/`, `/ROMWBW/`, `/ZSDOS/SOURCE/` | Existing layout preserved (with `/SIMH/` pruned to `CPM2.DSK`, `CPM3.DSK`, `APP.DSK`, and generated `I.DSK`–`L.DSK`). |

## Software catalog

Inspiration comes from the RomWBW image catalog, Peter Schorn's AltairZ80
collection, and TechTinkering's CP/M articles, pruned to one best-in-class
tool per job.

### `/TOOLS/` (everyday tools on default `path`)

| Category | Program(s) | Source | Why included |
| --- | --- | --- | --- |
| Full-screen editor | `ZDE.COM` (1.9) + `ZDENST16.COM` | RomWBW `Binary/Apps/ZDE/zde19.com` | Best-in-class editor: WordStar keys, ANSI arrows/PgUp/PgDn/Home/End, ZSDOS timestamps; pre-configured VT100/ANSI. |
| Line editor | `ED.COM` | RomWBW `Source/Images/d_cpm22/` | Classic 6.5 KB DR line editor (covered on TechTinkering). |
| Z80 assembler/linker | `Z80ASM.COM`, `SLRNK.COM`, `SLRIB.COM` | RomWBW `Source/Images/d_z80asm/` | Best-in-class Z80 macro assembler and linker (SLR Systems). |
| MS asm/link | `M80.COM`, `L80.COM`, `LIB80.COM`, `CREF80.COM` | RomWBW `Source/Images/d_bascomp/` | Exception: required by Microsoft compilers (`BASCOM`, `F80`) and widespread Z80/CP/M source. |
| DR asm/link | `ASM.COM`, `LOAD.COM`, `MAC.COM`, `RMAC.COM`, `LINK.COM`, `LIB.COM`, `XREF.COM` | RomWBW `Source/Images/d_cpm22/` & `d_cpm3/` | Standard CP/M 2.2 and Digital Research toolchain for CP/M and 8080 source. |
| ZSDOS utilities | `FILEATTR.COM` (+ `FA16.CFG`), `ZCAL.COM`, `ZCNFG.COM` (+ `ZCNFG24.CFG`) | RomWBW `Source/Images/d_zsdos/` & `Common/Z/` | Monitor-useful ZSDOS tools: `FILEATTR` sets/clears FAT `R/O`/`SYS`/`ARC` attributes (no monitor equivalent), `ZCAL` renders a month calendar via ZSDOS clock, and `ZCNFG` edits `.CFG`-enabled ZSDOS utilities. Pair with `ZXD` and `LBREXT` below. |
| Z80 debugger | `ZSID.COM` | RomWBW `Source/Images/d_cpm22/` | Best-in-class Z80 symbolic debugger. |
| 8080 debugger | `DDT.COM` | RomWBW `Source/Images/d_cpm22/` | Companion 8080 mnemonic debugger (classic CP/M 2.2 standard). |
| Interactive BASIC | `MBASIC.COM` (5.29) | RomWBW `Source/Images/d_bascomp/` | Standard CP/M BASIC; also used directly by [BASIC games guide][cpm-on-fat guide]. |
| Directory lister | `ZXD.COM` | RomWBW `Source/Images/Common/Z/u15/` | Best-in-class directory listing; displays FAT modification dates via ZSDOS. |
| File & stream copy | `PIP.COM`, optional `COPY.COM` (1.73) | RomWBW `d_cpm22/` & `Common/Z/u15/` | `PIP` provides concatenation, text filters (`[T8]`/`[U]`/`[Z]`), and ACIA device I/O (`RDR:`/`PUN:`/`LST:`) that monitor `copy` lacks. Keep `COPY.COM` only if Phase 1 confirms wildcard CP/M copies/timestamp preservation justify invoking `copy.com` past the monitor built-in. |
| File manager | `LSWEEP.COM` | RomWBW `Source/Images/Common/All/u15/` | Interactive CP/M file sweeper for viewing, tagging, copying, and deleting. |
| Viewer | `QL.COM` | External (SHA-256-pinned) | TechTinkering pick: paging, hex view, and `.LBR`/crunched/squeezed inspection in one tool. |
| File compare | `COMPARE.COM` | RomWBW `Source/Images/Common/All/u15/` | Byte-level file comparison (TechTinkering highlight). |
| Text search | `FIND.COM` | RomWBW `Source/Images/Common/All/u15/` | Fast string search across text files. |
| Archive tools | `NULU.COM` + `LBREXT.COM`, `CRUNCH.COM` + `UNCR.COM`, `UNARC.COM`, `UNZIP.COM` | RomWBW `Source/Images/Common/` | One tool per format (`.LBR`, `.?Z?`, `.ARC`/`.ARK`, `.ZIP`); `LBREXT` exception restores ZSDOS FAT timestamps on extract. |

### `/DEV/<pkg>/` (self-contained language packages with examples)

| Directory | Package | Source | Examples & notes |
| --- | --- | --- | --- |
| `/DEV/HITECHC/` | HI-TECH Z80 C 3.09 | RomWBW `d_hitechc` | Best-in-class C compiler; `HELLO.C` + verified standalone `.Z8C` build script if `C.COM`/`$EXEC.COM` needs CCP chaining. Add compilable classic/new-retro examples: *Byte* Sieve (`SIEVE.C`), VT100 Conway's Game of Life (`LIFE.C`), and a small VT100 game (*Wumpus*, *Snake*, or *2048*). |
| `/DEV/TPASCAL/` | Borland Turbo Pascal 3.01A | RomWBW `d_tpascal` | Pre-configured VT100/ANSI via `TINST`; `HELLO.PAS`, `SA.PAS`, `CLOCK.PAS`, plus classic/fun examples (Borland's `CALC.PAS` MicroCalc if cleanly available, `HANOI.PAS`, and a VT100 game such as *Snake*, *Maze*, or *Life*). |
| `/DEV/BASCOM/` | Microsoft BASIC-80 Compiler 5.30a | RomWBW `d_bascomp` | Pairs with `M80`/`L80`; `HELLO.BAS`, `SAMPLE.BAS`, `CLOCK.BAS`, plus a compute-heavy game/benchmark (e.g. ASCII Mandelbrot or *Star Trek*) to show compiled vs interpreted speed against `MBASIC`. |
| `/DEV/BBCBASIC/` | BBC BASIC (Z80) | RomWBW `Binary/Apps/` | `bbcbasic.com`, `bbcbasic.txt`, plus fun `.BBC`/`.BAS` demos (ASCII Mandelbrot, *Lunar Lander*/*Life*, and an inline Z80 assembler `[ ... ]` example calling z80ctrl's `05h/06h` RTC/timer). |
| `/DEV/FORTRAN/` | Microsoft FORTRAN-80 | RomWBW `d_fortran` | Pairs with `M80`/`L80`; builds classic scientific/mainframe CP/M code; `HELLO.FOR`, plus iconic classics such as *Lunar Lander* (`LANDER.FOR`) or *Hunt the Wumpus* and a numerical demo (ASCII Mandelbrot or `SIEVE.FOR`). |
| `/DEV/PLI/` | Digital Research PL/I-80 *(Priority 2)* | External (SHA-256-pinned) | Notable exception: used by DR to build CP/M 3 utilities; sample `.PLI`, plus a small game (*Mastermind*, *Nim*, or *Blackjack*) and a clean CP/M file utility illustrating DR's toolchain. |
| `/DEV/FORTH/` | DX-Forth *(Priority 2)* | External (SHA-256-pinned) | Best-in-class CP/M Forth; sample `.FTH`/`.SCR` (CamelForth remains in RomWBW ROM), plus VT100 Conway's Game of Life, Sieve, and a timer-paced VT100 game using `Z80CTRL.FTH`. |
| `/DEV/SPL/` | SPL (Simple Programming Language) | `guest/assets/APP.DSK` (or external `spl.zip` for full compiler/runtime source) | Notable exception: self-hosting structured language used to build Peter Schorn's SIMH utilities (`R`, `W`, `HDIR`, `SPEED`, `BOOTGEN`) and `PROLOGZ`. Emits Microsoft-compatible `.REL` files (verify linking with `L80` from `/TOOLS/` vs `LINKMT`); includes `SPL.TXT`, `FAC.SPL`, `SIEVE.SPL`, `WC.SPL`. |
| `/DEV/ASM/` | Assembly examples | Repo-authored / RomWBW samples | Ready-to-build interesting sources for `Z80ASM`, `M80`/`L80`, and `MAC`/`RMAC` invoking tools from `/TOOLS/` (VT100 Life or banner, Z80 Sieve benchmark, and a native `CTRL`/`DATA` RTC/timer demo). |

### `/GAMES/` and `/SIMH/`

| Area | Contents | Source | Notes |
| --- | --- | --- | --- |
| `/GAMES/CCGAMES/DISK1/`, `DISK2/` | Creative Computing BASIC games (*Bagels*, *Super Star Trek*, *Hamurabi*, *Wumpus*, *Oregon*, etc.) | External (`ccgames.zip`) | Matches existing walkthrough in [cpm-on-fat guide]. |
| `/GAMES/ADV/` | *Colossal Cave Adventure* (`COL-CAVE.COM` + `ADV*.DAT`), *Zork I–III* (`ZORK1.Z3`–`ZORK3.Z3` built from MIT `historicalsource/zork{1,2,3}` ZIL repos), and standalone CP/M VT100 `VEZZA.COM` | RomWBW `d_games` + `d_infocom/u15` + MIT ZIL builds | Use a generic CP/M VT100 `VEZZA` build (do **not** use RomWBW-specific `VEZZA-RW.COM`); GPLv2. Users can also drop any other `.Z3`/`.Z5` story file alongside `VEZZA.COM`. |
| `/GAMES/ARCADE/` | *Nemesis*/*Dungeon Master* (roguelike), *Sargon* (chess), *Ladder* (VT100 terminal arcade) | RomWBW `d_games` + external (`Ladder`) | One standout title per genre; configure screen games for VT100/ANSI 80×24. |
| `/SIMH/` | `CPM2.DSK`, `CPM3.DSK`, `APP.DSK`, plus empty 8 MiB `I.DSK`, `J.DSK`, `K.DSK`, `L.DSK` | `guest/assets/` + generated at staging | Optional convenience `.Z8C` scripts (`CPM2.Z8C`, `CPM3.Z8C`). |

### Excluded / dropped alternatives

| Item(s) | Why excluded |
| --- | --- |
| `BDS C`, `Aztec C` | `HI-TECH Z80 C 3.09` is the single C compiler. |
| `DDTZ`, `SID` | `ZSID` covers Z80 debugging and `DDT` covers 8080 mnemonics. |
| `TE64`, standalone `WordStar 4` | `ZDE 1.9` + `ED` cover standalone editing; WordStar 4 remains on RomWBW slice 5. |
| `COBOL-80`, `Cowgol`, `Mouse`, `CBASIC` | Outside the opinionated core language set. |
| `PEEP`, `LS`, `LDIR`, `PMARC`/`PMEXT` | Superseded by `QL`, `ZXD`, `NULU`, `CRUNCH`/`UNCR`, `UNARC`, and `UNZIP`. |
| Monitor-redundant / shadowed CP/M & ZSDOS utilities (`STAT.COM`, `DUMP.COM`, `HELP.COM`/`HELP.HLP`, `TD.COM`, `TESTCLOK.COM`) | `STAT` reports fake fixed 8 MiB free space under `zsdos.bin` and transient `IOBYTE` (`ZXD` + `FILEATTR` cover the accurate parts); `DUMP` is shadowed by monitor `dump` (`QL.COM` covers file hex view); `HELP` is shadowed by monitor `help`; `TD`/`TESTCLOK` are redundant with monitor `date`. |
| `SUBMIT`, `XSUB`, `SYSGEN`, `MOVCPM`, and CP/M 3 utilities (`DATE`, `DEVICE`, `DIR`, `ERASE`, `GENCOM`, `GET`, `INITDIR`, `PATCH`, `PUT`, `RENAME`, `SAVE`, `SET`, `SETDEF`, `SHOW`, `TYPE`) | Incompatible with standalone `zsdos.bin` (no CCP for `$$$.SUB`, no disk-image boot tracks, and `zsdos.bin` reports BDOS 2.2 `0022h`). CP/M 3 utilities remain on `CPM3.DSK` and RomWBW slice 3. |
| Incompatible ZSDOS utilities (`FILEDATE`, `DATSWEEP`, `INITDIR`, `LDDS`, `PUTDS`, `LDP2D`, `LDNZT`, `DSCONFIG`, `ZSVSTAMP`, `ZSCONFIG`, `SETUPZST`, `PUTBG`, `ZPATH`, `RELOG`, `SETTERM`) | Require DateStamper `!!!TIME&.DAT` databases (`getstv` returns `FFh`), resident on-disk ZSDOS patching, or ZSDOS internal path/relog/TCAP features disabled in standalone [zsdos-runtime.md]. |
| Proprietary Infocom titles & original interpreters | Only *Zork I–III* ZIL sources were MIT-licensed; other Infocom stories (*Hitchhiker's Guide*, *Planetfall*, *Trinity*, etc.) and Infocom's 1980s CP/M `ZORK*.COM` interpreters remain excluded. |
| `128SSSD.IMD`, `APPLEIICPM.DSK` | Unwanted legacy assets; remove from `guest/assets/`, [guest_build.py], [simh.py], and [ci-and-releases.md]. |
| `Write Hand Man`, `XCCP`, `EPEX` | Require a full CP/M 3 / disk OS rather than standalone `zsdos.bin`; defer for optional SIMH/RomWBW disk evaluation. |

### Files to update when removing legacy SIMH disks

- Delete `guest/assets/128SSSD.IMD`, `guest/assets/APPLEIICPM.DSK`, and
  (once generated identically at staging) `guest/assets/I.DSK`.
- Update [guest_build.py], [simh.py], [ci-and-releases.md],
  [host-integration.md], [altairz80-disk-images.md], and [sd-card.md] to drop
  `128SSSD.IMD`, `APPLEIICPM.DSK`, and redundant `HD.DSK`, and to stage empty
  8 MiB `I.DSK`–`L.DSK`.

## Native z80ctrl enhancements (Priority 2 bindings / Priority 3 patches)

Tools and languages shipped with source can optionally use z80ctrl's native
[control interface][control-interface.md] (`CTRL`/`DATA` on `05h/06h`) and
hardware [I/O ports][io-ports.md]. Neither tier blocks the Priority 1 baseline.

**Compatibility rule.** Every enhanced CP/M `.COM` must probe `SYSINFO`
(`01h` — `Z8`, control interface revision 2, and capability bits) at startup
and fall back cleanly to standard CP/M behavior whenever a native feature is
absent.

### Language bindings and runtime libraries *(Priority 2)*

| Package | Binding / library | Native features exposed |
| --- | --- | --- |
| HI-TECH Z80 C (`/DEV/HITECHC/`) | `Z80CTRL.H` + `LIBZ8C.LIB` | `SYSINFO` (`01h`), timers (`10h–12h`), RTC (`13h`/`17h`), CPU speed (`04h`/`05h`), native FAT (`30h–4Fh` for subdirectories and byte-exact I/O without 128-byte padding), and IOX GPIO/SPI (`88h–BFh`, `03h`). |
| DX-Forth (`/DEV/FORTH/`) | `Z80CTRL.FTH` wordset | `SYSINFO`, millisecond `MS`/`UPTIME-MS` (`12h`), `RTC@`/`RTC!`, `SPEED@`/`SPEED!`, native FAT file/directory words, and IOX GPIO/SPI words. |
| SPL (`/DEV/SPL/`) | `Z80CTRL.SPL` / runtime module (with compiler/runtime source from `spl.zip`) | `CTRL`/`DATA` (`05h/06h`) wrappers for `SYSINFO`, RTC, timers, CPU speed (`04h`/`05h`), native FAT (`30h–4Fh`), and IOX GPIO/SPI — also enabling native `05h/06h` ports of SIMH utilities such as `SPEED` or `HDIR` that work even when `FEh` is disabled under J4 `00h–3Fh`. |
| Turbo Pascal 3.01A (`/DEV/TPASCAL/`) | `Z80CTRL.INC` | `CTRL`/`DATA` (`05h/06h`) wrappers via `Port[$05]`/`Port[$06]` (upgrading `CLOCK.PAS` from raw SIMH `FEh` pokes to native `13h` `GET_RTC`, plus timer, speed, and GPIO helpers). |
| Assemblers (`/DEV/ASM/`) | `Z80CTRL.INC` / `Z80CTRL.MAC` / `Z80CTRL.LIB` | Port and command constants matching [guest/z80ctrl.asm] for on-board `Z80ASM`, `M80`, and `MAC`/`RMAC` development. |

### Upstream source-available application enhancements *(Priority 3 — experimental)*

Enclose local patches to upstream sources in paired `BEGIN z80ctrl` /
`END z80ctrl` adaptation fences (matching `guest/zsdos.asm`) so future
upstream updates stay mergeable.

| Application | Upstream source | Candidate native enhancements |
| --- | --- | --- |
| BBC BASIC (Z80) | `guest/RomWBW/Source/Apps/BBCBASIC/` (`cmos.z80`, `hook.z80`) | Back `TIME` with `10h`/`12h`, `TIME$` with `13h`/`17h` RTC, `*` OSCLI directory/file commands with native FAT (`30h–4Fh`) for subdirectories and exact byte sizes, and optionally `SOUND` with SN76489 (`FFh`) / video hooks with TMS9918A (`BEh–BFh`) when present. |
| ZDE 1.9 | `guest/RomWBW/Source/Apps/ZDE/zde19.z80` | Evaluate native FAT path browsing and file open (`30h–4Fh`) across subdirectories, plus optional 512 KiB banked-RAM edit buffers (`78h` / `MM_Z80CTRL`) for files larger than the 64 KiB TPA. |
| File/viewer utilities | Source-available CP/M utilities | Evaluate native FAT (`30h–4Fh`) modes for subdirectory traversal and exact byte-length copy, view, and compare without CP/M 128-byte record padding. |
| Games | Source-available games | Use `UPTIME_MS` (`12h`) for clock-independent pacing or `GET_SPEED`/`SET_SPEED` (`04h`/`05h`) so games tuned for 2–4 MHz play at the right speed on a 10 MHz Rev 6 board (and automatically restore speed on exit). |

## Technical pitfalls to verify early

- **No CCP in standalone `zsdos.bin`.** Multi-pass tools that chain via
  `$$$.SUB` or warm-boot CCP commands (for example `SUBMIT` or HI-TECH
  `C.COM`/`$EXEC.COM`) need explicit testing. Provide `.Z8C` build scripts
  where chaining fails, or document RomWBW/SIMH-only tools clearly. See
  [zsdos-runtime.md].
- **Read-only search-path support files.** Files opened through `path` open
  read-only under `zsdos.bin`. Overlays and libraries (`TURBO.MSG`/`.OVR`,
  headers, `.REL`/`.LIB`) work read-only, while programs that rewrite config or
  overlay files in place must run from their own directory or a writable copy.
- **8.3 FAT filenames and command resolution.** Keep all staged names valid
  8.3 uppercase. Check `firmware/src/cli_commands.h` and `.COM` vs `.Z8C`
  resolution order in `cli.c` so `/TOOLS/` utilities and launcher scripts do
  not silently get shadowed by monitor built-ins (`copy`, `date`, `dir`,
  `dump`, `help`, `ls`, `type`, `ren`, `del`, `era`, `mkdir`, `cd`, etc.).
- **External archive reliability and CI caching.** Pin SHA-256 digests, support
  a local cache override matching [host_tools.py], and avoid brittle
  unversioned URLs. Decide on a mirror/fallback policy before CI relies on
  external downloads.
- **Package size and CI limits.** Measure compressed and uncompressed
  `z80ctrl.zip` deltas as packages are added. Keep PDF manuals out of the ZIP.
- **Upgrade safety.** Update [sd-card.md] to warn upgraders not to overwrite
  their own `/AUTOEXEC.Z8C`, `/SIMH/I.DSK`–`L.DSK`, or `/ROMWBW/HD0.IMG`.

## Milestones and acceptance checks

### Phase 1 (Priority 1 — baseline): Manifest, sourcing, and standalone compatibility spike

- Define a declarative package manifest mapping each entry to its source
  (RomWBW submodule path or SHA-256-pinned external archive), target SD path,
  license/provenance metadata, and terminal patch step.
- Fetch and stage candidate packages into a directory under `scratch/`.
- Run every candidate binary under standalone `zsdos.bin` in
  `pio run -e host -t interactive` (explicitly checking `FILEATTR`, `ZCAL`,
  `ZCNFG`, `PIP`, `ZXD`, `LBREXT`, whether `COPY.COM` adds enough over
  monitor `copy` to earn its slot, and standalone CP/M VT100 `VEZZA` with
  MIT-built `ZORK1.Z3`–`ZORK3.Z3`), checking clean exit to the monitor, file
  I/O, and VT100 output. Drop, wrap with `.Z8C`, or document as
  RomWBW/SIMH-only any tool that needs CCP or HBIOS.

**Accepted when:** Every entry in the manifest has a verified source, license
note, and recorded standalone/VT100 status.

### Phase 2 (Priority 1 — baseline): Staging pipeline, `/AUTOEXEC.Z8C`, and SIMH disk cleanup

- Extend [guest_build.py] (or a companion module imported by `targets.py`) to
  stage curated RomWBW files and verified cached external archives into
  `guest/build/sd-card/`.
- Add SHA-256-verified archive download and caching helpers following
  [host_tools.py], with an offline cache directory override.
- Stage `/AUTOEXEC.Z8C` (`path /TOOLS`), remove `128SSSD.IMD` and
  `APPLEIICPM.DSK`, retire committed `guest/assets/I.DSK` and redundant
  `HD.DSK`, and generate empty 8 MiB `E5h`-filled `I.DSK`–`L.DSK` marked
  `Precious`.
- Update [changes.py], [package.py], `.github/workflows/ci.yml`, and
  `.github/workflows/native.yml` so Linux, Windows, and macOS staging and CI
  artifact caching track the new inputs.

**Accepted when:** A clean `pio run -e host -t sd-card` produces the complete
card tree deterministically on Linux (and `host-win`/macOS via `native.yml`),
corrupted archives fail SHA-256 checks, `128SSSD.IMD` and `APPLEIICPM.DSK` are
absent, and re-staging preserves existing `I.DSK`–`L.DSK` images.

### Phase 3 (Priority 1 — baseline): Pre-configured VT100 binaries, example programs, and `/DOCS/`

- Apply reproducible VT100/ANSI (80×24) configurations for `ZDE 1.9`,
  `Turbo Pascal 3.01A`, and screen-based games (`Nemesis`/`DM`, `Ladder`).
- Populate `/DEV/ASM/` and every Priority 1 `/DEV/<pkg>/` directory with at
  least one verified runnable example (including `CLOCK.BAS`/`CLOCK.PAS` from
  [basic-and-pascal.md] and `FAC.SPL`/`SIEVE.SPL`), verifying end-to-end builds
  for `Z80ASM`+`SLRNK`, `M80`+`L80`, `MAC`/`RMAC`+`LINK`, `HI-TECH C`,
  `Turbo Pascal`, `BASCOM`, `BBC BASIC`, `FORTRAN-80`, and `SPL`. (Richer
  curated games, benchmarks, `PL/I-80`, and `DX-Forth` follow in Phase 6.)
- Write `/DOCS/README.TXT` (directory map, quick-start commands, keystroke
  summaries) and `/DOCS/LICENSES.TXT` (attributions and license notices for
  every bundled package).

**Accepted when:** Every `/DEV/<pkg>/` and `/DEV/ASM/` example builds and runs
from its own directory, VT100 configs are scripted/reproducible, and `/DOCS/`
accounts for every staged package.

### Phase 4 (Priority 1 — baseline): Automated host integration tests and package verification

- Update [simh.py] to drop `128SSSD.IMD`, `APPLEIICPM.DSK`, and `HD.DSK`, and
  verify empty `/SIMH/I.DSK`–`L.DSK` mounts.
- Add lightweight host integration smoke tests covering `/AUTOEXEC.Z8C`
  (`path /TOOLS`), core `/TOOLS` utilities (`MBASIC`, `Z80ASM`/`SLRNK`,
  `M80`/`L80`, `MAC`/`LOAD`, `FILEATTR`, `PIP`, `ZXD`, `QL`, and `COPY.COM`
  if kept), and representative `/DEV/` compilers.
- Run `python3 -B docs/review.py check` and
  `python3 -B docs/review.py package scratch/<run>`.
- Record compressed and uncompressed `z80ctrl.zip` size and staging/CI build
  time deltas.

**Accepted when:** All unit, integration, and package checks pass against the
extracted ZIP and the final package size/build-time measurements are recorded
in this plan.

### Phase 5 (Priority 1 — baseline): Documentation updates and Rev 6 hardware spot-check

- Update [sd-card.md] (new directory layout, `/SIMH/` disk list, and safe
  upgrade rules for `/AUTOEXEC.Z8C` and `I.DSK`–`L.DSK`), [cpm-on-fat guide]
  (use bundled `MBASIC` and `CCGAMES` directly instead of external downloads),
  [basic-and-pascal.md], [altairz80-disk-images.md], [romwbw.md],
  [host-integration.md], [guest-build.md], and [ci-and-releases.md].
- Spot-check interactive VT100 sessions (`ZDE`, `Turbo Pascal`, `ZSID`/`DDT`,
  `QL`, `MBASIC` with `BAGELS.BAS`, `VEZZA` with `ZORK1.Z3`, and `Ladder`) on
  stock Rev 6 hardware with a real serial terminal and disposable SD card.

**Accepted when:** `docs/check_links.py` and the Pages build pass, and the Rev
6 hardware spot-check results are recorded in this plan.

### Phase 6 (Priority 2 — incremental additions): External languages, richer examples, launchers, and native bindings

Phases 1–5 ship the lean Priority 1 baseline first. Phase 6 adds high-value
items incrementally, each independently adoptable:

- Stage and verify external-sourced languages: DR `PL/I-80` (`/DEV/PLI/`) and
  `DX-Forth` (`/DEV/FORTH/`) with runnable examples.
- Expand sparse compiler directories with richer curated games, benchmarks, and
  historical/new-retro examples.
- Add one-word `.Z8C` launcher and tour scripts (`CPM2.Z8C`, `CPM3.Z8C`,
  `TOUR.Z8C` / `README.Z8C`).
- Ship and test `Z80CTRL.H`/`LIBZ8C.LIB`, `Z80CTRL.FTH`, `Z80CTRL.SPL`,
  `Z80CTRL.INC` (Turbo Pascal), and `/DEV/ASM/` include files with runnable
  example programs exercising `SYSINFO`, RTC, millisecond timer, and native
  FAT, verifying graceful fallback when native features are disabled.

**Accepted when:** Each adopted Priority 2 item builds reproducibly, passes host
integration smoke tests on the staged card, and preserves `SYSINFO` fallback
where native features are used.

### Optional exploration (Priority 3 — non-mandatory)

The experimental ideas listed under [Priority tiers](#priority-tiers) (the
cross-language benchmark mini-suite, tiny native `.PRG` utilities, free
`VEZZA` Z-machine fiction, `/EXAMPLES/HW/` peripheral demos, fenced upstream
source enhancements, and selective community/modern-retro additions) are
intentionally non-mandatory. Any of them may be prototyped, moved to follow-up
plans, or dropped without blocking completion of this distribution plan.

## Finished when

This plan reaches **Complete** once Priority 1 (Phases 1–5) and any chosen
Priority 2 items pass verification, with any unpursued Priority 2 or Priority 3
items explicitly recorded as deferred or dropped in the outcome.

- Declarative manifest covers every staged package with verified provenance,
  SHA-256 checksums for external archives, and third-party license entries in
  `/DOCS/LICENSES.TXT`.
- `128SSSD.IMD` and `APPLEIICPM.DSK` are removed from the repo, staging,
  tests, and documentation; empty 8 MiB `I.DSK`–`L.DSK` are generated at
  staging time.
- Clean `sd-card` staging and CI packaging succeed across Linux and
  `native.yml` (Windows/macOS), with `z80ctrl.zip` size deltas recorded.
- Every Priority 1 `/TOOLS/` utility, `/DEV/ASM/` example, and `/DEV/<pkg>/`
  example builds and runs under standalone `zsdos.bin` (or is explicitly
  wrapped/documented if CCP/HBIOS is required).
- Interactive VT100 spot-checks pass on stock Rev 6 hardware with a disposable
  SD card.
- User and developer guides reflect the new layout and safe upgrade path (no
  clobbering `/AUTOEXEC.Z8C`, `I.DSK`–`L.DSK`, or `HD0.IMG`).
- All automated checks (`docs/review.py check`, `docs/review.py package`,
  `docs/check_links.py`) pass.

## Related work

- [CP/M FAT directory enhancements] — established standalone `zsdos.bin`, the
  monitor search path, and FAT modification timestamps used by `ZXD`, `COPY`,
  and `LBREXT`.
- [RomWBW port] — defines the combo disk, CP/NET `share`, and HBIOS drivers.
- [CI and release packaging][ci-and-releases.md] — describes `z80ctrl.zip`,
  `manifest.json`, and component caching.

[guest_build.py]: ../../../../firmware/scripts/guest_build.py
[host_tools.py]: ../../../../firmware/scripts/host_tools.py
[romwbw.py test image]: ../../../../firmware/test/integration/romwbw.py
[searchpath.c]: ../../../../firmware/lib/util/searchpath.c
[simh.py]: ../../../../firmware/test/integration/simh.py
[changes.py]: ../../../../.github/ci/changes.py
[package.py]: ../../../../.github/ci/package.py
[sd-card.md]: ../../../guides/sd-card.md
[cpm-on-fat guide]: ../../../guides/cpm-on-fat.md
[basic-and-pascal.md]: ../../../guides/basic-and-pascal.md
[altairz80-disk-images.md]: ../../../guides/altairz80-disk-images.md
[romwbw.md]: ../../../guides/romwbw.md
[guest-build.md]: ../../guest-build.md
[host-integration.md]: ../../host-integration.md
[zsdos-runtime.md]: ../../zsdos-runtime.md
[RomWBW port]: ../../romwbw-port.md
[ci-and-releases.md]: ../../ci-and-releases.md
[CP/M FAT directory enhancements]: ../complete/guest-software-and-storage/zsdos-cpnet-fat.md
[control-interface.md]: ../../../reference/control-interface.md
[io-ports.md]: ../../../reference/io-ports.md
[guest/z80ctrl.asm]: ../../../../guest/z80ctrl.asm
