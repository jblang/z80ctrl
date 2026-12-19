# NMOS Z80 debugger timing

**Open · 2026-12-19.** With a physical NMOS Z80 fitted on Rev 6, verify the
software-clock debugger built with `FEAT_DEBUG_SLOW_CPU=1`. Record the CPU
part number, speed grade, firmware revision and test results.

Stock Rev 6 builds (`FEAT_DEBUG_SLOW_CPU=0`) target a 10 MHz CMOS Z80
(`60 ns` `CLK_HI` / `150 ns` settle, `13` AVR cycles/T-state at 20 MHz) and
passed all [debugger optimization](../complete/firmware/debugger-optimization.md#outcome)
benchmarks and smoke checks on the installed CMOS Z80. Enabling
[`FEAT_DEBUG_SLOW_CPU=1`](../../../guides/firmware-installation.md#select-firmware-features)
widens the margins to `200 ns` `CLK_HI` / `250 ns` settle (`17` cycles/T-state
at 20 MHz, `19` cycles at 24 MHz) for 2.5–4 MHz NMOS Z80 parts. That path
passed disassembly checks and Rev 6 runs on the CMOS CPU (`ed6ad48`), but has
not been tested with an NMOS Z80 installed.

1. Fit the NMOS Z80 on Rev 6, record its part number and speed grade, and set
   a safe `clkdiv` if running hardware-clock checks.
2. Build and upload the slow-CPU image:

   ```sh
   PLATFORMIO_BUILD_FLAGS="-DFEAT_DEBUG_SLOW_CPU=1" pio run -e rev6 -t upload
   ```

3. Run the Rev 6 debugger checks (`Smoke.debugger_modes()` via
   `firmware/test/run_board.py run`, or standalone `step 4096`
   `opfetch`/`memrd`/`miss` plus the 1,024-byte `narrow-memwr` loop from
   [Debugger trials](../complete/firmware/debugger-optimization.md#debugger-trials)).
   Confirm zero missed `/RD` or `/WR` edges, exact stop addresses and exact
   RAM contents.
4. Optionally test stock `FEAT_DEBUG_SLOW_CPU=0` on the same NMOS Z80 to
   record whether the shorter CMOS settling window misses edges on that speed
   grade.
5. Record the results, then restore the CMOS CPU and stock firmware.
