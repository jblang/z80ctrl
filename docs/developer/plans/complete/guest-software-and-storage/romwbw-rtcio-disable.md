# Disable RomWBW RTCIO writes

**Complete · 2026-12-31.** Upstream RomWBW `f42b20f` (2026-12-30, [RomWBW
#745]) added `RTCIOENABLE` and guarded HBIOS startup `RTCIO` writes.
`guest/RomWBW` was rebased onto `f42b20f` and pinned at `860bd9e` in z80ctrl
`53c66fc`. Both z80ctrl configurations now set `RTCIOENABLE .SET FALSE` and
dropped the local `RTCIO .SET $FC` workaround.

## Outcome

- `Source/HBIOS/Config/RCZ80_z80ctrl.asm:13` (inherited by
  `RCZ80_z80ctrl_ram.asm`) sets `RTCIOENABLE .SET FALSE`.
- `Source/HBIOS/Config/SBC_simh_std.asm:52` (included by
  `SBC_simh_z80ctrl.asm`) sets `RTCIOENABLE .SET FALSE`.
- Neither z80ctrl config overrides `RTCIO` to `$FC`.
- Verified in `RCZ80_z80ctrl_ram.hbios_app.lst`: HBIOS startup and late-init
  `OUT (RTCIO),A` blocks (`hbios.asm:1643-1646`, `hbios.asm:2120-2125`) and
  `RTCDEF` / `RTCDEFVAL` are compiled out under `#IF (RTCIOENABLE)`.

### Remaining caveats

- `hbios.asm:3850` (`IN A,(RTCIO)` config-jumper check) stays inside
  `#IF CRTACT`; it is inactive because both `cfg_RCZ80.asm` and `cfg_SBC.asm`
  set `CRTACT .SET FALSE`.
- `nascom.asm:4876` (BASIC `PLAY` / `SPK_DLYADJ` `OUT (RTCIO),A`) remains
  unguarded upstream. In `RCZ80_z80ctrl_ram.nascom.lst`, `RTCIO` is `$C0`
  (inherited from `cfg_RCZ80.asm:86`), so `PLAY` writes port `$C0` only if
  invoked. On `SBC_simh_z80ctrl`, `RTCIO` is `$70` (inherited from
  `cfg_SBC.asm:83`), which overlaps the bank register decoded at `$70-$7F` if
  `PLAY` is run there.

## Original plan

Follow up on [RomWBW #745] so platforms without an N8VEM-style RTC/misc latch
can disable `RTCIO` I/O in system configuration.

Even when `DSRTCENABLE`, `SPKENABLE` and `LEDENABLE` are `FALSE`, RomWBW
wrote `OUT (RTCIO),A` unconditionally during startup and in NASCOM BASIC. On
`z80ctrl`, an `SBC`-derived config inherits `RTCIO = $70`, which overlaps the
512 KiB bank register at `$78` (decoded across `$70-$7F`).

1. Watch [RomWBW #745] for upstream guidance on the preferred mechanism (for
   example, an `RTCIOENABLE` flag or a sentinel such as `RTCIO .SET -1`).
2. Guard the listed accesses upstream (`cfg_MASTER.asm`, `cfg_TEMPLATE.asm`,
   `hbios.asm`, and `nascom.asm`).
3. Replace `RTCIO .SET $FC` in both [RomWBW port] configs and re-run the
   RomWBW boot checks.

[RomWBW #745]: https://github.com/wwarthen/RomWBW/issues/745
[RomWBW port]: ../../../romwbw-port.md
