# SD card software distribution

**Open · 2027-01-01.** Phase 1 is complete (verified on Linux and stock Rev 6
hardware with a disposable SD card). Subsequent commits split guest assembly
sources (`a75d444`), reorganized `/TOOLS/` and `/DEV/` assemblers with 8
`.z8c` build scripts (`3072728`), and added vendored Creative Computing BASIC
Games (`6db5ecd`), added the 5 Infocom games from RomWBW `d_games/u0/`
in `/GAMES/INFOCOM/`, and integrated the `guest/bbcbasic` submodule to build
native `BBCBASIC.PRG` in `/DEV/BBCBASIC/`, bringing the card to 32 Priority 1
packages (152 direct catalog files + 105 archive files from
`guest/assets/ccgames.zip`, 19 ASCII/CRLF `readme.txt` files, plus
`BBCBASIC.PRG` assembled by `guest_build.py`). `native.yml` (Windows/macOS)
confirmation remains after pushing; Phase 2 and Phase 3 follow.

**Next.** Confirm `native.yml` (Windows/macOS) passes after pushing (and
refresh `z80ctrl.zip` size deltas on a full `pio` package build), then choose
Phase 2 items to implement (curated language examples and guides, deferred
compilers, launcher scripts, or native z80ctrl language bindings).

| Phase | Scope | Status |
| --- | --- | --- |
| Phase 1 | RomWBW and in-repo baseline: `/TOOLS/`, `/DEV/`, `/SIMH/`, `/DOCS/`, `romwbw/simh.rom`, `README.TXT` files, staging, tests, docs | Complete (Linux + Rev 6 verified; confirm `native.yml` on push) |
| Phase 2 | Curated examples and user documentation for included Phase 1 tools/toolchains, native language bindings (`HI-TECH C`, `Turbo Pascal`, assemblers), `BBC BASIC` (native `.PRG`), and launcher/tour `.Z8C` scripts | In progress (native C/Pascal/assembler bindings and `BBC BASIC` done; launcher scripts next) |
| Phase 3 | Optional `/GAMES/`, benchmarks, native `.PRG` utilities, modern Z-machine fiction, hardware demos, fenced upstream source patches | In progress (`/GAMES/CCGAMES/` and `/GAMES/INFOCOM/` done; rest optional) |

## Phase 1 — Completed baseline

### What is implemented

| Area | Summary | Key files |
| --- | --- | --- |
| Catalog & licenses | 30 Priority 1 packages (129 direct catalog files + 105 vendored archive files, lowercase 8.3), provenance, licenses, SHA-256 compatibility records, generated `/DOCS/LICENSES.TXT`, generated compatibility table in [sd-card.md] | `firmware/scripts/sd_catalog.json`, `firmware/scripts/sd_catalog.py` |
| Staging & pruning | Wired into [guest_build.py] using `env.fs.File` (avoids SCons `$EXEC.COM` expansion); verified ZIP archive staging (`flatten`/`skip`/`rename`/SHA-256, `6db5ecd`); `prune_inactive()` removes deferred, retired, and legacy uppercase files without touching `romwbw/` or `simh/i.dsk`–`l.dsk`; generates empty 8 MiB `E5h`-filled `i.dsk`–`l.dsk` marked `Precious`; deletes legacy `128SSSD.IMD`, `APPLEIICPM.DSK`, and committed `guest/assets/I.DSK` | [guest_build.py], `firmware/scripts/sd_catalog.py` |
| RomWBW & packaging | Bundles `romwbw/simh.rom` (`SBC_simh_z80ctrl`) alongside `romwbw.rom` and `hd0.img`; moves `ZSDOS/SOURCE/` to `docs/zsdos/` and `SIMHBOOT.TXT` to `simh/simhboot.txt` | `firmware/scripts/romwbw.py`, [package.py] |
| Card READMEs, scripts & docs | 17 plain-ASCII `readme.txt` files (LF in git, CRLF staged, ≤ 78 cols), 8 `.z8c` build scripts (`3072728`), guest source split (`a75d444`), and flattened `/GAMES/CCGAMES/` with `MENU.BAS` (`6db5ecd`); user and developer guides updated | `guest/sd_card/**/readme.txt`, [sd-card.md], [cpm-on-fat guide], [altairz80-disk-images.md], [guest-build.md], [host-integration.md], [zsdos-runtime.md], [ci-and-releases.md] |
| Tests & CI | `test_sd_catalog.py` (14/14), updated [simh.py] (64 MiB image), `sd_dist.py` (covering all 8 `.z8c` scripts and `ccgames` `MENU.BAS`), `simh-rom` in [romwbw.py test image], updated [changes.py] / `test_changes.py` and `test_package.py` | `firmware/test/test_sd_catalog.py`, `firmware/test/integration/sd_dist.py`, [simh.py], [romwbw.py test image], [changes.py] |

### Card layout

| Path | Contents |
| --- | --- |
| `/` | `zsdos.bin`, `FONT.BIN`, `SIMHBOOT.BIN`, `README.TXT`, and `AUTOEXEC.Z8C` (`path /TOOLS;/DEV/Z80ASM`). |
| `/TOOLS/` | 9 tools on default `path` + `README.TXT`: `ZDE`/`ZDENST`, `ZSID`, `DDT`, `MBASIC`, and archive extractors (`LBREXT`, `UNCR`, `UNARC`, `UNZIP`). No assemblers. |
| `/DEV/<pkg>/` | Self-contained toolchains, samples, and `README.TXT`: `Z80ASM/` (on default `path`), `M80/` (`M80`/`L80`/`LIB80`/`CREF80` + `HELLO.MAC`), `DRASM/` (`ASM`/`LOAD`/`MAC`/`RMAC`/`LINK`/`LIB`/`XREF`), `HITECHC/`, `TPASCAL/`, `BASCOM/`, and `BBCBASIC/`. |
| `/DOCS/` | `README.TXT`, generated `LICENSES.TXT`, and `DOCS/ZSDOS/` (`ZSDOS.ASM`, `LICENSE.TXT`, `README.TXT`). |
| `/GAMES/CCGAMES/` | 102 Creative Computing BASIC games, `MENU.BAS` page selector, `MENU1.BAS`, `MENU2.BAS`, `CCGAMES.TXT`, and `README.TXT` (`6db5ecd`). |
| `/GAMES/INFOCOM/` | 5 Infocom games from RomWBW `d_games/u0/` (`ZORK1`–`ZORK3`, `PLANET`, `HITCH`, `.COM` + `.DAT`, 524,800 B raw / 366,551 B deflated) and `README.TXT`. |
| `/SIMH/` | `CPM2.DSK`, `CPM3.DSK`, `APP.DSK`, generated empty 8 MiB `I.DSK`–`L.DSK`, `SIMHBOOT.TXT`, and `README.TXT`. |
| `/examples/`, `/tests/`, `/romwbw/` | Existing layout preserved with per-directory `README.TXT`; `/examples/` also holds SLR-ready `.Z80` sources, `Z80CTRL.ASM`, and `PRGMAKE.Z8C`, and `/romwbw/` bundles `romwbw.rom`, `simh.rom`, and `hd0.img`. |

### Shipped software

#### `/TOOLS/` (9 tools on default `path`)

| Category | Program(s) | RomWBW source | Why included |
| --- | --- | --- | --- |
| Full-screen editor | `ZDE.COM` (1.9) + `ZDENST.COM` | `Source/Images/Common/All/u15/` | Best-in-class WordStar-key editor pre-configured for ANSI/VT100; `ZDENST.COM` reconfigures another terminal. |
| Z80 debugger | `ZSID.COM` (1.4) | `Source/Images/d_cpm22/u0/` | Best-in-class Z80 symbolic debugger (RST 6 patched). |
| 8080 debugger | `DDT.COM` (2.2) | `Source/Images/d_cpm22/u0/` | Classic CP/M 2.2 8080 debugger (RST 6 patched). |
| Interactive BASIC | `MBASIC.COM` (5.21) | `Source/Images/d_bascomp/u0/` | Standard CP/M BASIC interpreter; used by [cpm-on-fat guide]. |
| Archive extractors | `LBREXT.COM` (3.6), `UNCR.COM`, `UNARC.COM` (1.1), `UNZIP.COM` (0.4-1) | `Source/Images/Common/Z/u15/` & `All/u15/` | One extractor per format (`.LBR`, `.?Z?`, `.ARC`/`.ARK`, `.ZIP`); `LBREXT 3.6` handles squeezed/crunched/LZH members and restores ZSDOS dates. |

#### `/DEV/` toolchains and `/SIMH/`

| Directory | Package / contents | Source | Notes |
| --- | --- | --- | --- |
| `/DEV/Z80ASM/` | SLR Systems `Z80ASM` 1.32, `SLRNK` 1.31, `SLRIB` 1.30 | RomWBW `d_z80asm/u0/`, `u1/` & `guest/sd_card/dev/z80asm/` | On default `path`; includes `HELLO.Z80`, `TEST.Z80`, and `Z80MAKE.Z8C` (`HELLO.ASM` removed because `Z80ASM` rejects 8080 mnemonics). |
| `/DEV/M80/` | Microsoft `M80`, `L80`, `LIB80`, `CREF80` (3.44) | RomWBW `d_bascomp/u0/` & `guest/sd_card/dev/m80/` | Accepts both 8080 and Z80 mnemonics; includes `HELLO.MAC` and `M80MAKE.Z8C`; `L80` also links `BASCOM`. |
| `/DEV/DRASM/` | Digital Research `ASM` 2.0, `LOAD`, `MAC` 2.0, `RMAC` 1.1, `LINK` 1.31, `LIB`, `XREF` | RomWBW `d_cpm22/u0/`, `Common/CPM22/HELLO.ASM` & `guest/sd_card/dev/drasm/` | Unified CP/M 2.2/3 set with 8080-syntax `HELLO.ASM` and `ASMMAKE`/`MACMAKE`/`RMACMAKE.Z8C` (also used for `ZDE`/`ASM`/`LOAD`). |
| `/DEV/HITECHC/` | HI-TECH Z80 C 3.09-21 | RomWBW `d_hitechc/u0/` & `guest/sd_card/dev/hitechc/` | Standalone unbanked build (`C.COM` + `$EXEC.COM` from `u0/`, not `u1/`) with `CMAKE.Z8C`. Invoke as `C.COM` or `C309` because bare `c` runs monitor `debug`. |
| `/DEV/TPASCAL/` | Borland Turbo Pascal 3.01A | RomWBW `d_tpascal/u0/` & `guest/sd_card/dev/tpascal/clock.pas` | Pre-configured VT100/ANSI in RomWBW; includes `CLOCK.PAS` and RomWBW samples. |
| `/DEV/BASCOM/` | Microsoft BASIC-80 Compiler 5.30a | RomWBW `d_bascomp/u0/` & `guest/sd_card/dev/bascom/` | Pairs with `L80` in `/DEV/M80/`; includes `CLOCK.BAS`, `BASMAKE.Z8C`, and RomWBW samples. |
| `/DEV/BBCBASIC/` | BBC BASIC (Z80) v5.00 (native `.PRG`) | Submodule `guest/bbcbasic` (`bbcbasic-z80ctrl`) & `guest/sd_card/dev/bbcbasic/` | Built to `BBCBASIC.PRG` with SLR `Z80ASM` + `SLRNK` via `zxcc` (`Z8CDIST.Z80` + `Z8COS.Z80` + untouched core): ACIA0 console, native FatFs `30h–4Fh`, 50 Hz timer `10h/14h`, VT100 `CLS`/`TAB`, 9 `.BBC` tests. |
| `/SIMH/` | `CPM2.DSK`, `CPM3.DSK`, `APP.DSK`, empty 8 MiB `I.DSK`–`L.DSK`, `SIMHBOOT.TXT` | `guest/assets/` + generated at staging | Legacy `128SSSD.IMD`, `APPLEIICPM.DSK`, committed `guest/assets/I.DSK`, and redundant `HD.DSK` removed. |

### Design decisions

| Decision | Choice and rationale |
| --- | --- |
| Selection principle | **Lean, one best-in-class tool per job.** Exclude utilities whose features belong in planned [monitor enhancements], and prefer tiny native `.PRG` utilities (`FIND.PRG`, `COMPARE.PRG`) so the monitor stays tight. Ship one archive extractor per format with no on-board creation (`LBREXT 3.6`, `UNCR`, `UNARC`, `UNZIP`). Exceptions require building notable CP/M software or pairing with an included toolchain (`M80`/`L80`/`LIB80`/`CREF80`, DRI `MAC`/`RMAC`/`LINK`/`LIB`/`XREF`, and `DDT` alongside `ZSID`). |
| Editor choice | Keep `ZDE 1.9` (ANSI/VT100) plus `ZDENST.COM` for other terminals. Drop `ED.COM` and run the edit-assemble-run milestone with `ZDE`. |
| Assembler layout | Keep no assemblers in `/TOOLS/` (`3072728`). Put SLR `Z80ASM`/`SLRNK`/`SLRIB` in `/DEV/Z80ASM/` (on default `path`), Microsoft 3.44 (`M80`/`L80`/`LIB80`/`CREF80`) in `/DEV/M80/` (`HELLO.MAC`), and DRI `ASM`/`LOAD`/`MAC`/`RMAC`/`LINK`/`LIB`/`XREF` in `/DEV/DRASM/` (`HELLO.ASM`). Remove `/DEV/ASM/` so every assembler directory holds only sources its assembler accepts. |
| Delivery model | Standalone FAT directories runnable via `zsdos.bin` (and accessible from RomWBW via CP/NET `share`), plus SIMH disks and `/romwbw/` (`romwbw.rom`, `simh.rom`, `hd0.img`). |
| Default search path | `/AUTOEXEC.Z8C` runs `path /TOOLS;/DEV/Z80ASM`, leaving 2 of 4 `SEARCHPATH_COUNT` slots in [searchpath.c] free. No assemblers live in `/TOOLS/`; Microsoft and DR suites live in `/DEV/M80/` and `/DEV/DRASM/`. |
| Stale-file pruning | `sd_catalog.prune_inactive()` runs exact-case matching during staging and license generation to remove deferred, retired, and legacy uppercase files (and empty dirs) without affecting lowercase files on case-insensitive volumes or touching `romwbw/` and `simh/i.dsk`–`l.dsk`. |
| Filename casing | Lowercase 8.3 names for all staged SD card files/dirs and under `guest/sd_card/`; `guest/assets/` and `guest/RomWBW/` keep their original names; docs and READMEs may show uppercase names. |
| Licensing policy | Match RomWBW's retro-distribution policy. Record provenance and notices in `/DOCS/LICENSES.TXT`. |
| Sourcing & reproducibility | Stage Phase 1 solely from pinned `guest/RomWBW` (`d4f43ac`) and in-repo `guest/sd_card/` (no repo bloat). External archives move to Phase 2 with SHA-256-pinned downloads following [host_tools.py] and an offline cache override. |
| Terminal defaults | Pre-configure screen-oriented tools (`ZDE 1.9`, `Turbo Pascal 3.01A`, and Phase 3 terminal games) for VT100/ANSI (80×24). |
| SIMH disk cleanup | Remove `128SSSD.IMD`, `APPLEIICPM.DSK`, committed `guest/assets/I.DSK`, and redundant `HD.DSK`. Generate empty 8 MiB `E5h`-filled `I.DSK`–`L.DSK` at staging time (marked `Precious` so local re-staging never clobbers user data). |

### Verification and measurements (2027-01-01)

Baseline measured from `a8ca0ac` (RomWBW `d4f43ac`), staging the 27 Phase 1
packages (109 catalog files including all 14 `README.TXT` files),
`DOCS/LICENSES.TXT`, `DOCS/ZSDOS/`, and four empty 8 MiB `E5h`-filled
`SIMH/I.DSK`–`L.DSK` images.

#### Guest payload delta (excluding `romwbw/` binaries)

| Metric | Old guest payload | New guest payload | Delta |
| --- | ---: | ---: | ---: |
| Files | 25 | 135 | +110 |
| Uncompressed bytes | 20,630,919 | 38,042,987 | +17,412,068 |
| Deflated ZIP bytes | 1,145,773 | 1,668,295 | +522,522 |

Full `scratch/sd-dist-pkg/z80ctrl.zip` is **7,693,618 B** (SHA-256
`f60dd02fa526e0b84ac2184ac9a122714e6a88e83625efd6bc121a4723b55f92`), with 144
entries total (141 under `sd_card/`: 90,280,096 raw / 7,471,178 compressed B;
6 `romwbw/` build files are 52,237,109 raw / 5,818,051 compressed B, of which
`simh.rom` adds 393,216 raw / 176,186 compressed B). Includes the reorganized
per-directory `readme.txt` files.

#### `sd_card/` directory breakdown (in `z80ctrl.zip`)

| Path | Files | Raw bytes | Compressed bytes |
| --- | ---: | ---: | ---: |
| `autoexec.z8c` | 1 | 12 | 14 |
| `readme.txt` | 1 | 2,078 | 965 |
| `font.bin` | 1 | 2,048 | 937 |
| `simhboot.bin` | 1 | 256 | 193 |
| `zsdos.bin` | 1 | 3,645 | 1,809 |
| `tools/` | 16 | 154,911 | 107,205 |
| `dev/` (`z80asm/` 6, 39,936 B; `drasm/` 7, 65,695 B) | 85 | 866,704 | 458,527 |
| `docs/` (`zsdos/` 3, 85,134 B) | 5 | 93,926 | 24,518 |
| `simh/` | 9 | 36,897,950 | 1,044,596 |
| `examples/` | 7 | 6,911 | 4,909 |
| `tests/` | 7 | 13,007 | 8,672 |
| `romwbw/` (incl. `readme.txt` 1,539 / 782 B) | 7 | 52,238,648 | 5,818,833 |
| **Total** | **141** | **90,280,096** | **7,471,178** |

#### Verification results

| Check | Result | Notes |
| --- | --- | --- |
| `test_sd_catalog.py` | Passed (10/10) | Manifest sources, lowercase 8.3, 13-binary uniqueness, licenses, compat rows, staleness reset, disk preservation, `prune_inactive`, [sd-card.md] sync, SCons `$exec.com`, 14 ASCII/CRLF `readme.txt` files. |
| `.github/ci` unittest | Passed (69/69) | Includes `test_package.py` covering `sd_card/romwbw/simh.rom`. |
| `pio run -e host -t sd-card -t romwbw` | Passed (49.6 s) | Full staging, zero uppercase paths, `dev/hitechc/$exec.com` present, 14 CRLF `readme.txt` files. |
| `pio run -e host -t sd-card` | Passed (0.60 s) | Re-staged all 13 updated `readme.txt` files after the README layout cleanup. |
| `pio run -e host -t check` | Passed (4.4 s) | All C tests, AVR header checks, and 86/86 Python host tool tests. |
| `docs/review.py package scratch/sd-dist-pkg` | Passed | Rebuilt with updated READMEs: `rev6` 0.67 s, `rev4` 0.66 s, `verify_clients` (slices 0 and 3), `integration-all` `all` seed 0 (47.9 s: `simh`, `sd-dist`, `simh-rom`), `romwbw` seed 42 (15.7 s). |
| `docs/check_links.py`, `docs/review.py plan`, `.github/ci/edits.py`, `git diff --check` | Passed | Verified clean after README and plan edits. |
| `Rev 6` disposable-SD spot-checks | Passed | User verified the Phase 1 SD card on stock Rev 6 hardware. |
| Post-Phase-1 host checks (`6db5ecd`) | Passed | `firmware/test` 90/90 (incl. `test_sd_catalog.py` 14/14), `.github/ci` 69/69, `run_integration.py guests --seed 0` (`guests`, `simh`, `sd-dist` with all 8 `.z8c` scripts and `ccgames` `MENU.BAS`). |
| `native.yml` (Windows/macOS) | Pending | Verify after pushing. |

#### Empirical findings (host emulator)

| Area | Finding | Action |
| --- | --- | --- |
| Terminal defaults | `ZDE.COM`, `TURBO.COM`, and `TERM.DEF` are already ANSI/VT100-configured in RomWBW. | Ship as-is. |
| `BBCBASIC.COM` | RomWBW's `Binary/Apps/bbcbasic.com` checks for HBIOS at `0040h` and prints `CP/M w/ HBIOS required` under standalone `zsdos.bin`. | Deferred to Phase 2 (needs generic CP/M build). |
| `MBASIC`, `LSWEEP`, `COPY` | `MBASIC.COM` is Rev. 5.21 (not 5.29); `LSWEEP.COM` is a `.LBR` sweeper; `COPY.COM` (1.73) preserves timestamps and verifies. | Documented; `LSWEEP` and `COPY` trimmed (see rejected utilities). |
| Monitor aliases | Bare `c` invokes monitor `debug`; bare `copy` invokes monitor `copy`. | Invoke HI-TECH C as `C.COM` or `C309` (and ZSDOS COPY as `COPY.COM` if used). |
| `simh.py` image size | 32 MiB disposable FAT image ran out of space with `I.DSK`–`L.DSK` plus boot/app disks. | Enlarged to 64 MiB in [simh.py]. |
| `NEMESIS.COM` | Skips its usage line after `COL-CAVE.COM` in the same session (normal in a fresh session or after `VEZZA`). | Revisit when `/GAMES/` is enabled in Phase 3. |
| `romwbw /romwbw/simh.rom` | Boots CP/M 2.2 (`1.0`) and CP/M 3 (`1.3`) directly; slice enumeration (`S`) reported disk errors on the host emulator. | `romwbw/readme.txt` uses `1.0`/`1.3`; confirm on Rev 6 hardware. |

### Phase 1 closeout

| Check | Acceptance criteria | Status |
| --- | --- | --- |
| Edit-assemble-run milestone | Fresh extracted card in `/DEV/DRASM/`: `ASM HELLO`, `LOAD HELLO`, `HELLO.COM` prints `Hello World from CP/M!`; edit via `ZDE HELLO.ASM` (`Ctrl+Q A`, Find `World`, Change to `z80ctrl`, `Chg? Y`, `Ctrl+K X`), rebuild and run prints `Hello z80ctrl from CP/M!`; tools intact; documented in `guest/sd_card/tools/readme.txt` and [sd-card.md]. | Done (host + Rev 6 board) |
| Interactive VT100 & RomWBW board checks | `ZDE`, `Turbo Pascal`, `ZSID`/`DDT`, `romwbw`, and `romwbw /romwbw/simh.rom` on stock Rev 6 with a disposable SD card. | Done (host + Rev 6 board) |
| Cross-platform CI | `native.yml` (Windows/macOS) staging and package verification pass after pushing (and refresh `z80ctrl.zip` size deltas on a full `pio` package build). | Pending push |

**Accepted when:** Clean `pio` staging and package checks pass on Linux and
`native.yml` (Windows/macOS), final `z80ctrl.zip` size deltas are recorded,
and Rev 6 spot-checks pass. Phase 1 is closed out on Linux and Rev 6 pending
post-push `native.yml` confirmation.

## Phase 2 — Next: incremental additions

After Phase 1 closes, add high-value items independently. External packages
not in RomWBW will use SHA-256-pinned downloads cached by the build system
following [host_tools.py], with a local cache override for offline builds.

### Examples and documentation for included software

| Directory | Current samples & docs | Phase 2 additions |
| --- | --- | --- |
| `/TOOLS/` | `/TOOLS/README.TXT`, [cpm-on-fat guide] | Expanded walkthroughs in docs/READMEs covering `ZDE` editing and `ZDENST`, `ZSID`/`DDT` debugging sessions, `M80`/`L80`/`LIB80`/`CREF80`, and archive extraction workflows (`LBREXT`, `UNCR`, `UNARC`, `UNZIP`). |
| `/DEV/HITECHC/` | `HELLO.C`, `README.TXT` | Curated C examples (CLI args, file I/O, ANSI output, plus RTC/timer/native FAT once `Z80CTRL.H`/`LIBZ8C.LIB` land) and a HI-TECH C walkthrough in the user guides. |
| `/DEV/TPASCAL/` | `HELLO.PAS`, `CLOCK.PAS`, `SA.PAS` (`ART.TXT`), `README.TXT`, [basic-and-pascal.md] | Additional Pascal examples (file I/O, ANSI interactive/game demo), `CLOCK.PAS` upgraded to `Z80CTRL.INC` native `GET_RTC` with fallback, and expanded guide coverage. |
| `/DEV/BASCOM/` | `HELLO.BAS`, `CLOCK.BAS`, `SAMPLE.BAS`, `README.TXT`, [basic-and-pascal.md] | Richer BASIC-80 examples (usable with `BASCOM` and `/TOOLS/MBASIC`), plus expanded compiling/linking (`BASLIB` vs `BRUN`) documentation. |
| `/DEV/Z80ASM/` | `HELLO.Z80`, `TEST.Z80`, `README.TXT` | Multi-module Z80 example exercising `Z80ASM`, `SLRIB`, and `SLRNK` (plus `Z80CTRL.INC`), with an on-board Z80 assembly walkthrough. |
| `/DEV/DRASM/` | `HELLO.ASM`, `README.TXT` | Macro and multi-module 8080 examples exercising `MAC`, `RMAC`, `LIB`, `LINK`, and `XREF` (plus `Z80CTRL.MAC`/`Z80CTRL.LIB`), with documented build workflows. |

### Additional packages and scripts

| Area | Package / item | Source | Notes |
| --- | --- | --- | --- |
| `/DEV/BBCBASIC/` | BBC BASIC (Z80) | Submodule (`guest/bbcbasic`) | Implemented: native `BBCBASIC.PRG` v5.00 built with SLR `Z80ASM` + `SLRNK` via `zxcc` (ACIA0 console, native FatFs, 50 Hz timer, VT100 `CLS`/`TAB`). |
| Scripts | `CPM2.Z8C`, `CPM3.Z8C`, `TOUR.Z8C` | In-repo | Planned: one-word launcher and card tour scripts. |
| `/TOOLS/` | `QL.COM` (viewer) | External | Deferred/dropped (not selected for Phase 2). |
| `/DEV/FORTRAN/` | Microsoft FORTRAN-80 | RomWBW `d_fortran` | Deferred/dropped (not selected for Phase 2). |
| `/DEV/PLI/` | Digital Research PL/I-80 | External | Deferred/dropped (not selected for Phase 2). |
| `/DEV/FORTH/` | DX-Forth | External | Deferred/dropped (not selected for Phase 2). |
| `/DEV/SPL/` | SPL (Simple Programming Language) | External / `APP.DSK` | Deferred/dropped (not selected for Phase 2). |

### Native z80ctrl language bindings

Every enhanced CP/M `.COM` probes `SYSINFO` (`01h` — `Z8`, control interface
revision 2, and capability bits) via the
[control interface][control-interface.md] (`CTRL`/`DATA` on `05h/06h`) and
falls back cleanly to standard CP/M behavior when a native feature is absent.

| Package | Binding / library | Status & native features exposed |
| --- | --- | --- |
| HI-TECH Z80 C (`/DEV/HITECHC/`) | `Z80CTRL.H`, `Z80CTRL.C`, `LIBZ8C.LIB`, `Z8CLIB.Z8C`, `SYSINFO.C` | Implemented: `SYSINFO` (`01h`), timers (`10h–12h`), RTC (`13h`/`17h`), CPU speed (`04h`/`05h`), native FAT (`30h–4Fh`), IOX GPIO/SPI (`88h–BFh`, `03h`). Build with `cmake sysinfo -lz8c`; rebuild lib with `z8clib`. |
| Turbo Pascal 3.01A (`/DEV/TPASCAL/`) | `Z80CTRL.INC`, `CLOCK.PAS` | Implemented: `Port[$05]`/`Port[$06]` wrappers (`Z8cProbe`, `Z8cRtcGet`/`Set`, `Z8cGetDateTime`/`SetDateTime`, speed, `uptime_ms`, IOX GPIO); `CLOCK.PAS` uses native `13h` `GET_RTC` via `TZ8cDateTime`. |
| Assemblers (`/DEV/Z80ASM/`, `/DEV/M80/`, `/DEV/DRASM/`) | `Z80CTRL.INC`/`CLOCK.Z80`, `Z80CTRL.MAC`/`CLOCK.MAC`, `Z80CTRL.LIB`/`CLOCK.ASM` | Implemented: port, command, feature, and FatFs constants matching [guest/lib/z80ctrl.asm] (6-char symbols for `M80`, `$` identifiers for `MAC`/`RMAC`), each with a `CLOCK` sample using native `13h` `GET_RTC`. |
| DX-Forth (`/DEV/FORTH/`) | `Z80CTRL.FTH` wordset | Deferred with DX-Forth. |
| SPL (`/DEV/SPL/`) | `Z80CTRL.SPL` / runtime module | Deferred with SPL. |

**Accepted when:** Each adopted Phase 2 item builds reproducibly, passes host
integration smoke tests on the staged card, and preserves `SYSINFO` fallback
where native features are used.

## Phase 3 — Optional and experimental

Non-mandatory ideas that may be prototyped, split into follow-up plans, or
dropped without blocking completion.

### Games

| Directory | Game(s) | Source | Notes |
| --- | --- | --- | --- |
| `/GAMES/CCGAMES/` | Creative Computing BASIC games (102 games + `MENU.BAS` / `MENU1.BAS` / `MENU2.BAS`) | Vendored (`guest/assets/ccgames.zip`) | Implemented: DEFLATE repack of `ccgames.zip` (upstream SHA-256 `864a981d...`, vendored SHA-256 `cbead9f1...`, 171,953 B) flattened into `/GAMES/CCGAMES/` with `MENU.BAS` page selector; matches walkthrough in [cpm-on-fat guide]. |
| `/GAMES/INFOCOM/` | *Zork I–III*, *Planetfall*, *Hitchhiker's Guide to the Galaxy* (original CP/M `.COM` + `.DAT`) | RomWBW `d_games/u0/` | Implemented: 5 games (524,800 B raw / 366,551 B deflated in ZIP) plus `README.TXT`; verified launch and clean exit under standalone `zsdos.bin`. |
| `/GAMES/ADV/` | *Colossal Cave*, standalone VT100 `VEZZA.COM` | RomWBW `d_games` + `d_infocom/u15` | Optional; generic CP/M VT100 `VEZZA` (not `VEZZA-RW.COM`); GPLv2. |
| `/GAMES/ARCADE/` | *Nemesis*/*DM*, *Sargon*, *Ladder* | RomWBW `d_games` + external (`Ladder`) | Configure VT100/ANSI 80×24; resolve `COL-CAVE` session quirk. |

### Candidate additions

| Category | Idea(s) | Notes |
| --- | --- | --- |
| Benchmarks | Shared *Byte* Sieve and/or ASCII Mandelbrot | Timed via `UPTIME_MS` (`12h`) across languages. |
| Native `.PRG` utilities | `TREE.PRG` (`OPENDIR`/`READDIR`), paginated `HEXDUMP.PRG`, `FIND.PRG`, `COMPARE.PRG` | Keeps the monitor command set tight in AVR flash. |
| Modern Z-machine IF | *Curses*, *Anchorhead*, *Bronze* | Free stories paired with `VEZZA`. |
| Hardware demos | `/EXAMPLES/HW/` for TMS9918A (`FONT.BIN`), SN76489, MSX keyboard, MCP23S17 IOX | Optional showcase programs. |
| Community survey | Standout Z80, CP/M, and RCBus modern-retro projects | Adopt only well-maintained, high-value pieces. |

### Upstream source-available patches

Enclose local patches to upstream sources in paired `BEGIN z80ctrl` /
`END z80ctrl` adaptation fences (matching `guest/zsdos.asm`) so upstream
updates stay mergeable. See [I/O ports][io-ports.md].

| Application | Upstream source | Candidate native enhancements |
| --- | --- | --- |
| BBC BASIC (Z80) | `guest/RomWBW/Source/Apps/BBCBASIC/` (`cmos.z80`, `hook.z80`) | `TIME` (`10h`/`12h`), `TIME$` (`13h`/`17h`), `*` OSCLI native FAT (`30h–4Fh`), optional SN76489 (`FFh`) and TMS9918A (`BEh–BFh`). |
| ZDE 1.9 | `guest/RomWBW/Source/Apps/ZDE/zde19.z80` | Native FAT subdirectory browsing (`30h–4Fh`); optional 512 KiB banked-RAM edit buffers (`78h` / `MM_Z80CTRL`). |
| File/viewer utilities | Source-available CP/M utilities | Native FAT (`30h–4Fh`) subdirectory traversal and exact byte-length operations without 128-byte padding. |
| Games | Source-available games | `UPTIME_MS` (`12h`) pacing or `GET_SPEED`/`SET_SPEED` (`04h`/`05h`) with automatic restore on exit. |

## Technical constraints and pitfalls

| Constraint | Impact and handling |
| --- | --- |
| No CCP in standalone `zsdos.bin` | Multi-pass tools using `$$$.SUB` or warm-boot CCP chaining need explicit testing (see [zsdos-runtime.md]); use `.Z8C` scripts or note RomWBW/SIMH-only tools. |
| Read-only search-path files | Files opened via `path` open read-only under `zsdos.bin`; overlays/libs work read-only, while self-modifying tools must run from their own directory. |
| Lowercase 8.3 & command shadowing | Keep staged names lowercase 8.3 on disk; check `firmware/src/cli_commands.h` and `.COM`/`.Z8C` order in `cli.c` so monitor built-ins do not silently shadow `/TOOLS/` items. |
| External archive reliability | Pin SHA-256 digests, support a local cache override matching [host_tools.py], and decide on a mirror policy before CI depends on external downloads. |
| Package size & CI limits | Measure compressed and uncompressed `z80ctrl.zip` deltas as packages are added; link online PDF manuals instead of bundling them. |
| Upgrade safety | [sd-card.md] warns upgraders not to overwrite `/AUTOEXEC.Z8C`, `/SIMH/I.DSK`–`L.DSK`, or `/ROMWBW/HD0.IMG`. |

## Rejected utilities and excluded alternatives

### Rejected utilities (for possible revisit)

Trimmed during Phase 1 curation to keep `/TOOLS/` focused. Entries remain in
`firmware/scripts/sd_catalog.json` (inactive) or `RETIRED_FILES` in
`sd_catalog.py` so they can be re-enabled or inspected later.

| Utility | RomWBW source | Role | Why rejected / revisit path |
| --- | --- | --- | --- |
| `ED.COM` | `Source/Images/d_cpm22/u0/ED.COM` | CP/M 2.2 line editor | Superseded by `ZDE 1.9` + `ZDENST` (ANSI/VT100). Revisit only if a minimal line editor is wanted for non-ANSI terminals. |
| `ZXD.COM` + `ZXD.CFG` | `Source/Images/Common/Z/u15/ZXD.COM`, `u14/ZXD.CFG` | Directory lister with FAT timestamps | Excluded due to planned [monitor enhancements]. |
| `FILEATTR.COM` + `FA16.CFG` | `Source/Images/d_zsdos/u0/FILEATTR.COM`, `FA16.CFG` | CP/M and FAT file attribute tool | Excluded due to planned [monitor enhancements]. |
| `ZCAL.COM` | `Source/Images/d_zsdos/u0/ZCAL.COM` | Month calendar using ZSDOS clock | Unlikely to be used from the monitor; omitted rather than included for completeness. |
| `ZCNFG.COM` + `ZCNFG24.CFG` | `Source/Images/Common/Z/u15/ZCNFG.COM`, `u14/ZCNFG24.CFG` | Editor for Z-System `.CFG` files | Unneeded once `.CFG`-driven ZSDOS utilities were trimmed from `/TOOLS/`. |
| `PIP.COM` | `Source/Images/d_cpm22/u0/PIP.COM` | Peripheral Interchange Program | Monitor handles routine file copy; revisit only if CP/M text filters (`[T8]`/`[U]`/`[Z]`) or `RDR:`/`PUN:`/`LST:` pipelines are needed. |
| `COPY.COM` + `COPY.CFG` | `Source/Images/Common/Z/u15/COPY.COM`, `u14/COPY.CFG` | ZSDOS file copy (1.73) with verify/timestamps | Shadowed by monitor `copy`; excluded due to planned [monitor enhancements]. |
| `LSWEEP.COM` | `Source/Images/Common/All/u15/LSWEEP.COM` | Interactive `.LBR` library sweeper | Redundant with `LBREXT 3.6` for extracting `.LBR` members. |
| `COMPARE.COM` | `Source/Images/Common/All/u15/COMPARE.COM` | Binary file comparison | Better implemented as a native `.PRG` utility (`COMPARE.PRG`) so the monitor command set stays tight. |
| `FIND.COM` | `Source/Images/Common/All/u15/FIND.COM` | Text/file search | Better implemented as a native `.PRG` utility (`FIND.PRG`) so the monitor command set stays tight. |
| `NULU.COM` | `Source/Images/Common/All/u15/NULU.COM` | `.LBR` library manager (1.52) | Does not extract crunched (`.?Z?`) or LZH (`.?Y?`) members or restore ZSDOS dates; `LBREXT 3.6` covers all three. |
| `CRUNCH.COM` + `CRUNCH28.CFG` | `Source/Images/Common/All/u15/CRUNCH.COM`, `u14/CRUNCH28.CFG` | `.?Z?` file compressor (2.8) | Extraction-only baseline keeps `UNCR.COM`; revisit if on-board crunching is needed. |
| `LBREXT36.CFG`, `UNARCU11.CFG` | `Source/Images/Common/Z/u14/` | Z-System `.CFG` files for `LBREXT`/`UNARC` | Dropped alongside `ZCNFG`; both extractors run cleanly with defaults. |

### Excluded alternatives

| Item(s) | Why excluded |
| --- | --- |
| `BDS C`, `Aztec C` | `HI-TECH Z80 C 3.09` is the single C compiler. |
| `DDTZ`, `SID` | `ZSID` covers Z80 debugging and `DDT` covers 8080 mnemonics. |
| `TE64`, standalone `WordStar 4` | `ZDE 1.9` covers standalone editing; WordStar 4 remains on RomWBW slice 5. |
| `COBOL-80`, `Cowgol`, `Mouse`, `CBASIC` | Outside the opinionated core language set. |
| `PEEP`, `LS`, `LDIR`, `PMARC`/`PMEXT` | Superseded by monitor commands, `LBREXT`, `UNCR`, `UNARC`, and `UNZIP` (and `QL` in Phase 2). |
| `STAT.COM`, `DUMP.COM`, `HELP.COM`/`HELP.HLP`, `TD.COM`, `TESTCLOK.COM` | `STAT` reports fake 8 MiB free space under `zsdos.bin` and transient `IOBYTE`; `DUMP`/`HELP`/`TD`/`TESTCLOK` are shadowed by monitor built-ins. |
| `SUBMIT`, `XSUB`, `SYSGEN`, `MOVCPM`, and CP/M 3 utilities (`DATE`, `DEVICE`, `DIR`, `ERASE`, `GENCOM`, `GET`, `INITDIR`, `PATCH`, `PUT`, `RENAME`, `SAVE`, `SET`, `SETDEF`, `SHOW`, `TYPE`) | Incompatible with standalone `zsdos.bin` (no CCP for `$$$.SUB`, no boot tracks, BDOS `0022h`). CP/M 3 utilities remain on `CPM3.DSK` and RomWBW slice 3. |
| Incompatible ZSDOS utilities (`FILEDATE`, `DATSWEEP`, `INITDIR`, `LDDS`, `PUTDS`, `LDP2D`, `LDNZT`, `DSCONFIG`, `ZSVSTAMP`, `ZSCONFIG`, `SETUPZST`, `PUTBG`, `ZPATH`, `RELOG`, `SETTERM`) | Require DateStamper `!!!TIME&.DAT`, resident on-disk patching, or ZSDOS features disabled in standalone [zsdos-runtime.md]. |
| Full RomWBW `d_infocom` disk & `VEZZA` | `/GAMES/INFOCOM/` includes only the 5 original CP/M `.COM` + `.DAT` games from `d_games/u0/` (`ZORK1`–`ZORK3`, `PLANET`, `HITCH`); the 35-game `d_infocom` disk and `VEZZA` builds remain excluded. |
| `128SSSD.IMD`, `APPLEIICPM.DSK` | Unwanted legacy assets; removed from `guest/assets/`, [guest_build.py], [simh.py], and [ci-and-releases.md]. |
| `Write Hand Man`, `XCCP`, `EPEX` | Require a full CP/M 3 / disk OS rather than standalone `zsdos.bin`; defer for optional SIMH/RomWBW disk evaluation. |

## Original plan

Starting from `ad8be7d` (RomWBW pin `860bd9e`), complete the packaged
`sd_card/` distribution in `z80ctrl.zip`. Previously the prepared card held
only monitor examples, test binaries, `zsdos.bin`, minimal SIMH disks
(including unwanted `128SSSD.IMD` and `APPLEIICPM.DSK`), and RomWBW.

**Observable result.** A newly prepared SD card boots into a focused CP/M and
Z80 workstation—standalone via `zsdos.bin` and `/TOOLS` on `path`, and under
SIMH or RomWBW—with one best-in-class tool per job, ANSI/VT100 defaults,
curated examples and games, clean SIMH disks (`CPM2.DSK`, `CPM3.DSK`,
`APP.DSK`, empty 8 MiB `I.DSK`–`L.DSK`), and a generated compatibility table in
[sd-card.md] (resetting to `untested` whenever a binary's SHA-256 changes).
This proceeds independently of the [first board-tested release].

- **In scope:** Standalone FAT layout, `/SIMH/` cleanup, deterministic staging
  in `firmware/scripts/`, CI/packaging integration, host smoke tests, user and
  developer docs, native language bindings, and optional fenced upstream
  enhancements.
- **Out of scope:** The full 35-game `d_infocom` disk and `VEZZA` builds,
  bulky PDF manuals in `z80ctrl.zip`, firmware changes to [searchpath.c], and
  expanding `romwbw/hd0.img` beyond the 6-slice `hd1k_combo.img`.

## Finished when

Phase 1 is complete (Linux and Rev 6 verified); this plan reaches **Complete**
once `native.yml` passes after pushing and any chosen Phase 2 items pass
verification, with any unpursued Phase 2, rejected, or Phase 3 items recorded
as deferred or dropped.

- Declarative manifest covers every staged package with verified provenance
  and notices in `/DOCS/LICENSES.TXT`.
- Legacy `128SSSD.IMD` and `APPLEIICPM.DSK` are removed; empty 8 MiB
  `I.DSK`–`L.DSK` are generated at staging time.
- Clean `sd-card` staging and CI packaging succeed across Linux and
  `native.yml` (Windows/macOS), with `z80ctrl.zip` size deltas recorded.
- Every Phase 1 `/TOOLS/` utility and `/DEV/<pkg>/` example runs under
  standalone `zsdos.bin` (alias notes documented where needed).
- Interactive VT100 spot-checks pass on stock Rev 6 with a disposable SD card.
- Guides reflect the layout and safe upgrade path (preserve `/AUTOEXEC.Z8C`,
  `I.DSK`–`L.DSK`, and `HD0.IMG`).
- All automated checks (`docs/review.py check`, `docs/review.py package`,
  `docs/check_links.py`) pass.

## Related work

- [monitor enhancements] — tracks monitor equivalents for utilities excluded
  from `/TOOLS/`.
- [CP/M FAT directory enhancements] — established standalone `zsdos.bin`, the
  monitor search path, and FAT modification timestamps.
- [RomWBW port] — defines the combo disk, CP/NET `share`, and HBIOS drivers.
- [CI and release packaging][ci-and-releases.md] — describes `z80ctrl.zip`,
  `manifest.json`, and component caching.

[monitor enhancements]: ../complete/firmware/monitor-enhancements.md
[first board-tested release]: ../builds-tests-and-documentation/repository-review.md#publishing-a-board-tested-release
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
[guest-build.md]: ../../guest-build.md
[host-integration.md]: ../../host-integration.md
[zsdos-runtime.md]: ../../zsdos-runtime.md
[RomWBW port]: ../../romwbw-port.md
[ci-and-releases.md]: ../../ci-and-releases.md
[CP/M FAT directory enhancements]: ../complete/guest-software-and-storage/zsdos-cpnet-fat.md
[control-interface.md]: ../../../reference/control-interface.md
[io-ports.md]: ../../../reference/io-ports.md
[guest/lib/z80ctrl.asm]: ../../../../guest/lib/z80ctrl.asm
