# Assembly illustrations

**Open · 2026-12-22.** Add step-by-step pictures to the classic board
assembly guides. Work has not started.

**Next.** Export one top-down picture of the Rev 6 SD breakout step and
review it before making the rest.

## Original plan

The [Rev 3 and Rev 4 guide] and [Rev 6 guide] each have one photo, of the
finished board. Builders have to find each part's position from the labels
on their own PCB. A picture for a step should show where its parts go and
which way they face.

The [documentation overhaul] proposed these pictures but closed without
them. This plan starts from `e6184ff`. It covers the classic Rev 3, Rev 4 and
Rev 6 boards. The CPU/RAM/RTC and I/O expander guides are outside its scope.

The Rev 6 SD breakout comes first because a mistake there is hard to undo.
The breakout covers `R3` through `R6`, so they have to be fitted before it.

## Steps

You need a KiCad release that can read each project. Rev 3 and Rev 4 use
[older file formats]. Work on copies in `scratch/` so a newer KiCad doesn't
convert the board files.

1. Export a top-down view of the [Rev 6 board]. Highlight the two mounting
   rows at `J7` and resistors `R3` through `R6` beneath the breakout. Check
   that the labels are readable at the width of the published guide.
2. Review that picture and settle the style. Record the KiCad version, export
   settings and any editing so the rest can be reproduced.
3. Choose which other steps need a picture. Use each revision's own PCB file.
   Rev 3 and Rev 4 have the Pololu row at `J7` and the Adafruit row at `J8`.
4. Where a picture shows a jumper setting, show which two pins the jumper
   covers. Compare it with the [jumper reference].
5. Add the pictures to the guides with alternative text. Check each one
   against the bill of materials and the step it illustrates, then run the
   link check and preview the site.

The work is done when a builder can match each illustrated step to their own
board revision without consulting the finished-board photo.

[Rev 3 and Rev 4 guide]: ../../../hardware/classic-assembly-rev34.md
[Rev 6 guide]: ../../../hardware/classic-assembly-rev6.md
[documentation overhaul]: ../complete/builds-tests-and-documentation/documentation-overhaul.md#remaining-checks
[older file formats]: ../../hardware-design.md
[Rev 6 board]: ../../../../hardware/rev6
[jumper reference]: ../../../reference/classic-jumpers.md
