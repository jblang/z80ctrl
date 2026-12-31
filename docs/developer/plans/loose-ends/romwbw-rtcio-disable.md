# Disable RomWBW RTCIO writes

**Open · 2026-12-25.** Follow up on [RomWBW #745] so platforms without an
N8VEM-style RTC/misc latch can disable `RTCIO` I/O in system configuration.

Even when `DSRTCENABLE`, `SPKENABLE` and `LEDENABLE` are `FALSE`, RomWBW
writes `OUT (RTCIO),A` unconditionally during startup and in NASCOM BASIC.
On `z80ctrl`, an `SBC`-derived config inherits `RTCIO = $70`, which overlaps
the 512 KiB bank register at `$78` (decoded across `$70-$7F`).

1. Watch [RomWBW #745] for upstream guidance on the preferred mechanism (for
   example, an `RTCIOENABLE` flag or a sentinel such as `RTCIO .SET -1`).
2. If an upstream pull request is needed, write the guards by hand against
   upstream `9cc8c03` (or current `master`) at these locations:
   - `Source/HBIOS/cfg_MASTER.asm:116` (`RTCIO .EQU $70`) and
     `Source/HBIOS/cfg_TEMPLATE.asm:112` if adding a new flag.
   - `Source/HBIOS/hbios.asm:1630-1633` (early startup `OUT (RTCIO),A`).
   - `Source/HBIOS/hbios.asm:2098-2104` (late init `OUT (RTCIO),A`,
     currently guarded only by `#IF (PLATFORM!=PLT_N8PC)`).
   - `Source/HBIOS/hbios.asm:3820-3824` (`CRTACT` config-jumper
     `IN A,(RTCIO)` check).
   - `Source/HBIOS/nascom.asm:4876` (`BEEP` / `SPK_DLYADJ` `OUT (RTCIO),A`).
3. For now, both `SBC_simh_z80ctrl.asm` (`z80ctrl-simh`) and
   `RCZ80_z80ctrl.asm` (`z80ctrl`) work around the issue by setting
   `RTCIO .SET $FC` (unused on `z80ctrl` and adjacent to the SIMH ports
   `$FD`/`$FE`). Once available upstream, replace `RTCIO .SET $FC` in both
   [RomWBW port] configs and re-run the RomWBW boot checks.

[RomWBW #745]: https://github.com/wwarthen/RomWBW/issues/745
[RomWBW port]: ../../romwbw-port.md
