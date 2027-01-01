# KiCad updates and illustrations

**Open · 2026-12-31.** Upgrade all seven KiCad projects under `hardware/` to
the latest KiCad release, clean up legacy libraries and duplicate files, and
add step-by-step assembly illustrations to the classic board guides.

**Priority 3 (Low importance / High effort; desktop KiCad, no boards
required).**

**Next.** Upgrade all seven `hardware/` projects to the latest KiCad on a
machine with KiCad installed, verify zero netlist or copper regressions, then
export the Rev 6 SD breakout illustration first to settle the style.

Supersedes `assembly-illustrations.md`.

## Project audit

Audit performed on 2026-12-31 without modifying `hardware/` (`kicad-cli` is
not installed in this environment):

| Directory | Current format | Issues found |
| --- | --- | --- |
| `rev3` | KiCad 4.0.7 (`ver=4`, `EESchema v2`, `.pro`/`.sch`, `z80ctrl-cache.lib`) | `$(KIPRJMOD)` in `fp-lib-table`; no `sym-lib-table`; 18 `${KISYS3DMOD}` 3D paths; `z80ctrl_bom_REV2.csv` is misnamed `REV2`. |
| `rev4` | KiCad 5.0.1 (`ver=20171130`, `EESchema v4`, `.pro`/`.sch`, `z80ctrl.lib`) | `z80ctrl.sch` references missing `z80ctrl-cache`; `$(KIPRJMOD)` in `fp-lib-table`; no `sym-lib-table`; 20 `${KISYS3DMOD}` 3D paths; `z80ctrl.pdf` and `z80ctrl_bom_REV2.csv` are byte-identical duplicates of `rev3/`. |
| `rev6` | KiCad 6 (`20211014`/`20211123`) | 16 `${KISYS3DMOD}` 3D paths; embedded-only custom symbol `z80ctrl:MCP23S17`. |
| `z80ram` | KiCad 6 (`20211014`/`20211123`) | 13 `${KISYS3DMOD}` 3D paths. |
| `iox` | KiCad 6 (`20211014`/`20211123`) | 11 `${KISYS3DMOD}` 3D paths; embedded-only custom symbols `z80ctrl-iox:DS1306+` and `z80ctrl-iox:MCP23S17`; no BOM CSV. |
| `nextgen` | KiCad 7 (`20221018`/`20230121`, 4-layer) | Hardcoded Windows 3D paths (`C:\Users\jblan\KiCADv6\SamacSys_Parts.3dshapes\JS202011CQN.stp` and `U254-051T-4BH81-S2S.stp`) plus `${KICAD6_3DMODEL_DIR}`; external footprints (`Custom:*`, `SamacSys_Parts:*`) with no local `.pretty` or `fp-lib-table`; `power:GND` missing from embedded `lib_symbols` in both sheets; no BOM CSV. |
| `z80blinken` | KiCad 7 (`20221018`/`20230121`) | Hardcoded Windows 3D path (`JS202011CQN.stp`) plus `${KICAD6_3DMODEL_DIR}`; external footprints (`Custom:*`, `SamacSys_Parts:*`) with no local `.pretty` or `fp-lib-table`; no BOM CSV. |

## KiCad upgrades and library cleanup

1. Work on copies in `scratch/` first (or inspect diffs carefully) and record
   the exact target KiCad version used for the conversion.
2. Upgrade `rev3` and `rev4` from legacy `.pro`/`.sch` to
   `.kicad_pro`/`.kicad_sch`/`.kicad_pcb` (converting `$(KIPRJMOD)` to
   `${KIPRJMOD}` and rescuing any KiCad 4/5 symbols cleanly), then upgrade
   `rev6`, `z80ram`, `iox`, `nextgen` and `z80blinken`.
3. Verify zero electrical or physical regressions on the manufactured boards
   (`rev3`, `rev4`, `rev6`, `z80ram`, `iox`): run ERC and DRC, and compare
   netlists plus Gerber and drill exports before versus after conversion so
   library updates never alter pinouts, copper or drills.
4. Make every project self-contained:
   - Vendor custom symbols (`MCP23S17`, `DS1306+`), custom footprints
     (`Custom:*`, `SamacSys_Parts:*`, `microSD_Breakout_VR_LS`) and
     third-party `.stp` 3D models into a shared `hardware/lib/` referenced via
     `${KIPRJMOD}/../lib/...` from each board's `sym-lib-table` and
     `fp-lib-table`. Use namespaced or separate entries whenever symbol
     pinouts or footprints differ across revisions (for example, keeping
     `rev3`/`rev4` `microSD_Breakout_VR_LS` and legacy symbols isolated from
     `rev6`/`nextgen`) so updating one board cannot conflict with another.
   - Remap `${KISYS3DMOD}` and `${KICAD6_3DMODEL_DIR}` to the target KiCad 3D
     model environment variable.
   - Restore the missing embedded `power:GND` symbol in both `nextgen`
     schematic sheets.
5. Remove duplicate leftovers (`hardware/rev4/z80ctrl.pdf` and
   `hardware/rev4/z80ctrl_bom_REV2.csv`), replace misnamed
   `hardware/rev3/z80ctrl_bom_REV2.csv` with `z80ctrl_bom_REV3.csv` exported
   from the upgraded Rev 3 schematic, generate missing BOM CSVs (`iox`, and
   `nextgen`/`z80blinken` once those designs settle) and normalize schematic
   PDF filenames across all boards. Update `hardware/.gitignore` for KiCad
   lock/backup files and BOM CSV allowlists, and update documentation links
   ([Rev 3 and Rev 4 guide] `.sch` → `.kicad_sch` and the
   [hardware design guide] project table).

## Assembly illustrations

The [Rev 3 and Rev 4 guide] and [Rev 6 guide] each have one photo, of the
finished board. Builders have to find each part's position from the labels on
their own PCB. A picture for a step should show where its parts go and which
way they face.

The [documentation overhaul] proposed these pictures but closed without them.
Original scope covers the classic Rev 3, Rev 4 and Rev 6 boards. The Rev 6 SD
breakout comes first because a mistake there is hard to undo and the breakout
covers `R3` through `R6`, so they have to be fitted before it.

1. Export a top-down view of the [Rev 6 board]. Highlight the two mounting
   rows at `J7` and resistors `R3` through `R6` beneath the breakout. Check
   that the labels are readable at the width of the published guide.
2. Review that picture and settle the style. Record the KiCad version, export
   settings and any editing so the rest can be reproduced.
3. Choose which other steps need a picture. Use each revision's own PCB file.
   Rev 3 and Rev 4 have the Pololu row at `J7` and the Adafruit row at `J8`,
   and differ at `U3`.
4. Where a picture shows a jumper setting, show which two pins the jumper
   covers. Compare it with the [jumper reference].
5. Add the pictures to the guides with alternative text. Check each one
   against the bill of materials and the step it illustrates, then run the
   link check and preview the site.
6. Once the classic board illustration style is settled, extend step-by-step
   assembly illustrations to `z80ram` and `iox`.

Done when a builder can match each illustrated step to their own board
revision without consulting the finished-board photo.

## Renders, automation and repository cleanup

- Export consistent KiCad 3D front/back renders for `rev3`, `rev4`, `rev6`,
  `z80ram` and `iox` (matching `nextgen` and `z80blinken`), and replace the
  pinned-commit raw GitHub URL for the Rev 4 photo in the
  [Rev 3 and Rev 4 guide] with a local asset.
- Add a reproducible `kicad-cli` helper script covering ERC, DRC, PDF
  schematics, BOMs, 3D renders, assembly SVGs and Gerbers/drills.
- Tidy loose `.svg` icon files in `nextgen/` and `z80blinken/` (move to a
  `graphics/` subfolder or document if already baked into silkscreen
  footprints) and add short `README.md` indexes for boards that lack them.

[documentation overhaul]: ../complete/builds-tests-and-documentation/documentation-overhaul.md#remaining-checks
[hardware design guide]: ../../hardware-design.md
[jumper reference]: ../../../reference/classic-jumpers.md
[Rev 3 and Rev 4 guide]: ../../../hardware/classic-assembly-rev34.md
[Rev 6 board]: ../../../../hardware/rev6
[Rev 6 guide]: ../../../hardware/classic-assembly-rev6.md
