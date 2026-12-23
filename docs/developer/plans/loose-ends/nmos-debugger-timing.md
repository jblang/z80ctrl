# NMOS Z80 debugger timing

**Open · 2026-12-19.** Test the software-clock debugger with a physical NMOS
Z80 on Rev 6, using firmware built with `FEAT_DEBUG_SLOW_CPU=1`. Record the CPU
part number and speed grade, the firmware revision and the results.

Stock firmware is timed for a 10 MHz CMOS Z80. The slow-CPU option gives 2.5–4
MHz NMOS parts more time. The same delays passed Rev 6 runs with the CMOS CPU
in `ed6ad48`. The current build was checked only by disassembly, and no NMOS
Z80 has been tried.

| Setting | Clock high | Settling time | AVR cycles per T-state |
| --- | ---: | ---: | --- |
| Stock | 60 ns | 150 ns | 13 at 20 MHz |
| `FEAT_DEBUG_SLOW_CPU=1` | 200 ns | 250 ns | 17 at 20 MHz, 19 at 24 MHz |

1. Fit the NMOS Z80. Set a safe `clkdiv` before any check with the hardware
   clock.
2. Build and upload the firmware:

   ```sh
   PLATFORMIO_BUILD_FLAGS="-DFEAT_DEBUG_SLOW_CPU=1" pio run -e rev6 -t upload
   ```

3. Run the debugger checks with `firmware/test/run_board.py run`. As an
   alternative, run `step 4096` with the `opfetch`, `memrd` and `miss` cases
   and the 1,024-byte `narrow-memwr` loop from the [debugger trials]. Every /RD
   and /WR edge must be seen, with exact stop addresses and RAM contents.
4. Optionally repeat with stock firmware to see whether the shorter times miss
   edges on this part.
5. Refit the CMOS CPU and restore stock firmware.

See [Select firmware features] for the option and the [debugger optimization]
for the CMOS results.

[debugger optimization]: ../complete/firmware/debugger-optimization.md#outcome
[debugger trials]: ../complete/firmware/debugger-optimization.md#debugger-trials
[Select firmware features]: ../../../guides/custom-firmware.md#select-firmware-features
