# Hardware design

The schematics and PCB layouts in `hardware/` are KiCad projects. For
assembly and initial setup, start with [Hardware selection]. The
[classic design] explains the AVR/Z80 bus interface, clock and I/O wait
logic. The design sources and their companion documents are grouped by
board in the repository.

## Find the project

| Directory | Project | Notes |
| --- | --- | --- |
| [rev3] | `z80ctrl.pro` | KiCad 4.0.7 PCB, legacy schematic and local footprint library. |
| [rev4] | `z80ctrl.pro` | KiCad 5.0.1 PCB, legacy schematic and local footprint library. |
| [rev6] | `z80ctrl.kicad_pro` | KiCad 6-era files, recommended classic board. |
| [z80ram] | `z80ram.kicad_pro` | KiCad 6-era files, Rev 2 CPU/RAM/RTC board. |
| [iox] | `z80ctrl-iox.kicad_pro` | KiCad 6-era files, Rev 2 I/O expander. |
| [nextgen] | `z80ctrlng.kicad_pro` | KiCad 7-era files, four-layer next-generation design awaiting hardware validation. |
| [z80blinken] | `z80blinken.kicad_pro` | KiCad 7-era files, front-panel LED board. |

The legacy PCB headers give their original KiCad versions. The modern
projects use the 2021 or 2022 PCB formats and the 2021 or 2023 schematic
formats. Use a KiCad release that can read the project. Open the project
file with the schematic and layout in the same directory, along with any
local symbol and footprint libraries. Opening a project in a newer KiCad
release may convert it when saved. Review any conversion separately and
keep old sources available for existing boards.

See [known hardware issues] for earlier revisions and archived designs.
The [next-generation plan] and [front panel plan] describe work still in
development.

## Change a design

1. Identify the physical board revision and the firmware configuration
   it uses. Trace the affected signals in the schematic, PCB, backplane
   pinout and firmware. For a bus wiring change, start with the
   [firmware architecture] and the board definitions under `firmware/lib/bus`.
2. Update the schematic in the Schematic Editor. Check symbol pin numbers,
   net labels, power rails, voltage levels, component values and footprint
   assignments. Run Electrical Rules Checker (ERC) and examine each item
   affecting the change.
3. Update the PCB from the schematic in the PCB Editor. Preserve the board
   outline and connector positions unless the design calls for a mechanical
   change. Check footprints against the parts' dimensions and pinouts,
   refill copper zones and run Design Rules Checker (DRC). Check unrouted
   nets, clearances, trace widths and the board outline. Include the
   fabricator's capabilities in the design rules before ordering.
4. Regenerate the schematic PDF and bill of materials where the board has
   them. Compare the parts list and assembly guide with the schematic.
   Review the Git diff, including schematic, project settings and PCB.
   Record the KiCad version, ERC and DRC results, and any known exceptions.

The Rev 3, Rev 4, Rev 6 and CPU/RAM/RTC directories contain revision-specific
BOM CSVs. Use the Schematic Editor's BOM export tool to list references,
quantities, values, footprints and available part fields. Transfer those
changes to the existing CSV, preserving the supplier part numbers and
checking them against the physical parts. Export or print a new schematic
PDF from the Schematic Editor with the same sheet sizes and orientation as
the previous PDF. Keep trial exports in `scratch/`.

## Export fabrication files

Use the design for the intended board revision. Export the fabrication
files from the PCB Editor once the board layout is ready.

1. Open **File → Plot** and select Gerber as the format. Choose a new
   output directory under `scratch/` and set the copper, mask, silkscreen
   and board outline (`Edge.Cuts`) layers for the design. Include every
   copper layer listed in Board Setup. For the two-layer classic and
   companion boards these are `F.Cu` and `B.Cu`.
2. Generate the plots and then choose **Generate Drill Files**. Export
   Excellon drills, including plated and non-plated holes, with the same
   coordinate origin as the Gerbers. Use the options required by your
   fabricator.
3. Open the exported files in Gerber Viewer. Check the closed outline,
   layer alignment, connector holes, pad openings, silkscreen and any
   mounting holes. Confirm which side of the board the silk and mask
   layers represent. Check the number of copper layers and board size.
4. ZIP the fabrication files alone for the board house. Check the online
   preview, dimensions, drill locations, layer count and specified board
   thickness before ordering. The project layout gives the thickness.
   If ordering assembly as well, generate component placement and BOM
   files to the assembly house's specification.

Keep the exact fabrication files and source revision used to order a
prototype with its test results. A PDF schematic and BOM alone cannot
reproduce the PCB.

## Verify the hardware

Use the board assembly guide for initial inspection and continuity checks.
After power-up, test each changed function before connecting more
peripherals or installing guest software.

- For firmware changes follow the [firmware and host checks]. The host
  emulates the Z80, memory and device handling, but does not verify PCB
  wiring, electrical levels or signal timing.
- For classic boards with the CPU/RAM/RTC companion, run the
  [Rev 6 smoke test] using a disposable card. Select the checks for the
  affected devices and use an oscilloscope or logic analyzer where signal
  timing or bus ownership is part of the change.
- For the I/O expander, follow the [chip select setup] before connecting
  SPI peripherals. Test GPIO, reserved pins and the clock when fitted.

Record the board revision, components, firmware image hash, clock, test
equipment and measured results. Mark any ERC, DRC or physical checks that
remain outstanding.

[Hardware selection]: ../hardware/getting-started.md
[classic design]: ../hardware/classic-design.md
[rev3]: ../../hardware/rev3
[rev4]: ../../hardware/rev4
[rev6]: ../../hardware/rev6
[z80ram]: ../../hardware/z80ram
[iox]: ../../hardware/iox
[nextgen]: ../../hardware/nextgen
[z80blinken]: ../../hardware/z80blinken
[known hardware issues]: ../hardware/known-issues.md
[next-generation plan]: plans/hardware-designs/nextgen-design.md
[front panel plan]: plans/hardware-designs/front-panel-proposal.md
[firmware architecture]: firmware-architecture.md#source-map
[firmware and host checks]: verifying-changes.md#required-checks
[Rev 6 smoke test]: hardware-validation.md#smoke-test
[chip select setup]: ../hardware/io-expander.md#reserve-populated-spi-headers
