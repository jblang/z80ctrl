# Control interface

**Complete · 2026-12-26.** Replaced the three-port mailbox with CTRL/DATA
(`05h/06h`), shipped Revision 2 native services and the SIMH `FEh` cleanup,
and moved to the 12-slot `A:`–`H:` / `I:`–`L:` disk model with
`mount [drive filename [128|512]]`. Implementation landed in `27db328`
(RomWBW `a415768`, Revision 1), `13febdc` (RomWBW `7b6646a`, `z80ctrl-simh`
`ab0ba93`, Revision 2 & SIMH cleanup), and `ea2cf52` (RomWBW `7204d68`,
12-slot `[128|512]`). Final Rev 6 firmware uses **89,426 B flash / 4,770 B
static SRAM** (`88,076 / 4,511 B` with `FEAT_SIMH_HDSK=0`), with zero stack
spills in `iorq_dispatch()`.

All CPU/RAM Rev 6 checks passed on `REV6 E94E-A264 59f68770a83d`: full smoke
test (`UART0 passed in 283.091 s`, 13/13 checks), `dskbench` in 128-byte
(`47 s`) and 512-byte `--romwbw` (`36 s`) modes, short/wrong-revision marked
ROM rejection, `FEh 20h` `SET_SPEED` stop and software stepping,
`mount [128|512]` validation, and `SBC_simh_z80ctrl` booting from `I:`.
Deferred hardware checks live in [four-window-mapper.md] and
[iox-hardware-validation.md] (stack and signal checks were later dropped).
Release-time checks (`guest-compare`, clean package, upgrade/rollback,
seven-profile Doxygen audit and strict Pages build; `doxygen` and `mkdocs`
were unavailable here) are deferred to the next release per
[verifying-changes.md] and [ci-and-releases.md].

[Revision 2 and SIMH cleanup]: #revision-2-and-simh-cleanup
[12-slot disk model]: #12-slot-disk-model-follow-up

The [full plan] has the longer implementation notes and measurement tables.

## Outcome

Native programs, standalone ZSDOS and RomWBW now share one pair of ports, CTRL
at 05h and DATA at 06h. A program can discover the running configuration,
choose its own buffers and transfer successive records without rebuilding a
request in RAM. RomWBW boots the prepared card as one 49 MiB disk with six
slices. It used to assume two 1 GiB disks.

**Upgrade firmware and guests together.** The ports, PRG header, ZSDOS runtime,
ROM and both CP/NET clients changed. Rebuild third-party PRGs. On an existing
disk, replace the installed clients **and** their library copies, because an
old archive can put an incompatible client back later. Standalone programs now
start at user 0, so remove `cpmuser` from startup scripts. See the
[installation guide] and [existing disk upgrade][RomWBW guide].

### Decisions

| Decision | Why |
| --- | --- |
| Return the whole configuration in one reply | Routes, reserved pins and disk sizes can't change partway through. A program can stop after the part it needs. |
| Remember addresses and lengths, but reread the file control block (FCB) each time | A caller can change the record number or reuse the same FCB address for another file. |
| Copy arguments straight into Z80 RAM | The monitor can reuse its input buffer during a pause, and the AVR avoids a second 256-byte buffer. |
| Copy native files a sector at a time | A 16 KiB read in 512-byte requests took 76 ms on stock and 60 ms with a sector-sized buffer. |
| Keep the 100 Hz interrupt and interpolate milliseconds | It keeps the SD timeout units and avoids a 1 kHz interrupt. Programs can reset their stopwatch without changing RomWBW time. |
| Keep files, settings and replies through a pause | A write may finish before the program reads its result. |
| Lock disk mounts until the session ends | Remounting could change the geometry or swap in a disk of the same size. |
| Refuse file access after a failed disk reset | The guest and AVR may disagree about the current drive, so a write could go to the wrong disk. |

### Cost and performance

The final Rev 6 build uses 91,010 bytes of flash and 4,654 of static SRAM,
**+3,798 and +84** over stock. See [Firmware size](#firmware-size).

Repeated transfers got shorter guest paths and fewer sector operations. No
repeatable general slowdown was found. An apparent 6.9% `PIP` slowdown
disappeared when both builds ran on the same card. Card latency and disk layout
can still reverse the order of two builds. See [Performance](#performance).

### Follow-ups

1. Equipment checks are tracked in `loose-ends/`:
   [four-window-mapper.md] and [iox-hardware-validation.md] (stack and signal
   checks were later dropped).
2. Release-time checks (`guest-compare`, clean package, upgrade/rollback,
   Doxygen audit and strict Pages build) run at the next release per
   [verifying-changes.md] and [ci-and-releases.md].
3. Leave the [optional optimizations](#optional-optimizations) for a separate
   change. The largest measured saving is 78 bytes.

## Revision 2 and SIMH cleanup

This revision rearranges the control interface into static-count groups, trims
unused control and BDOS hooks, removes SIMH `FEh` features that do not fit
physical hardware, and strips SIMH/HDSK/block wrappers from `guest/z80ctrl.asm`.
Wire compatibility with revision 1 is intentionally broken so firmware and
guests stay minimal and upgrade together.

### Starting revisions and baselines

Baselines were built with Atmel AVR platform 5.3.0 and AVR GCC 7.3.0
(`-Os -flto`) on parent `df37d65` plus the Phase 1 working tree,
`guest/RomWBW` `z80ctrl` at `3500a5f` (with unstaged native drivers), and
clean `scratch/romwbw-simh/RomWBW` `z80ctrl-simh` at `5e43aca`.

| Rev 6 build | Flash (B) | Static SRAM (B) | Delta vs default |
| --- | ---: | ---: | --- |
| Dec 22 `27db328` baseline | 91,010–91,016 | 4,654 | — |
| Current default all-on (`rev6`) | 91,442 | 4,620 | baseline |
| `FEAT_SIMH_HDSK=0` | 90,202 | 4,609 | −1,240 / −11 |
| `FEAT_SIMH_HDSK=0 -DFEAT_SIMH_PSEUDO=0` | 86,460 | 4,303 | −4,982 / −317 |

### Revision 2 wire map and ABI

- Bump `CONTROL_REVISION` from `1` to `2`: `SYSINFO` byte 2 returns `02h`, and
  the ROM marker becomes `Z8CI\x02` in `cpm.c` (using `CONTROL_REVISION`
  instead of literal `1`), `guest/RomWBW` `hbios.asm`, and
  `scratch/romwbw-simh/RomWBW` `hbios.asm`.
- Bump `BDOS_SIGNATURE` to `Z8ZS\x08` in `bdos.h` and `guest/zsdos.asm`.
- Feature bit 3 of `SYSINFO` reports `FEAT_BLOCK_DISK` only.

| Opcode | Name | W / R | Mode | Notes |
| --- | --- | --- | --- | --- |
| `00h` | `CANCEL` | 0 / 0 | sync | Abort pending reply. |
| `01h` | `SYSINFO` | 0 / 16 | sync | Trimmed snapshot; bit 3 = `FEAT_BLOCK_DISK`. |
| `02h` | `DISK_INFO` | 1 / 5 | sync | Unit count and flags. |
| `03h` | `SPI_XFER` | 4 / 1 | DMA | Unchanged. |
| `04h` | `GET_SPEED` | 0 / 2 | sync | CPU frequency in kHz. |
| `05h` | `SET_SPEED` | 2 / 0 | DMA | Shares `timing_speed`, `timing_set_speed`, `clock_mode` moved out of `#if FEAT_SIMH_PSEUDO`. |
| `10h` | `GET_TICKS` | 0 / 5 | sync | Bit 2 = SET, bit 0 = ticks(0)/secs(1). |
| `11h` | `GET_SECS` | 0 / 5 | sync | Drops unused `GET_MS`/`SET_MS` and `offsets[2]` (4 B SRAM). |
| `12h` | `UPTIME_MS` | 0 / 4 | sync | Raw monotonic milliseconds. |
| `13h` | `GET_RTC` | 0 / 7 | sync | Status + 6 BCD ZSDOS bytes. |
| `14h` | `SET_TICKS` | 4 / 0 | sync | Set ticks offset. |
| `15h` | `SET_SECS` | 4 / 0 | sync | Set seconds offset. |
| `16h` | *(reserved)* | — | — | Unused slot keeping bit 2 = SET, bit 0 = ticks/secs. |
| `17h` | `SET_RTC` | 6 / 1 | sync | Write 6 BCD ZSDOS bytes. |
| `20h–27h` | `BLK_READ` | 6 / 1 | DMA | Units 0–7, 512-byte blocks. |
| `28h–2Fh` | `BLK_WRITE` | 6 / 1 | DMA | Units 0–7, 512-byte blocks. |
| `30h–3Fh`, `40h–4Fh` | Native FAT | same | DMA | Fix swapped `CTRL_CMD_FAT_MKDIR` (`3Bh`) / `CTRL_CMD_FAT_UNLINK` (`3Ch`) names in `control.h`; unify `FAT_CMD_*` 1:1 with `CTRL_CMD_FAT_*` to drop remapping in `fat.c`; remove duplicate `directory_request()`/`directory_write_stat()` wrap check. |
| `50h` | `BDOS_CALL` | 3 / 3 | DMA | Fixed `[func, arg_lo, arg_hi]`; deletes 27-case `bdos_control_operands()`. |
| `51h` | `BDOS_FCB` | 2 / 0 | sync | Set FCB address. |
| `52h` | `BDOS_DMA` | 2 / 0 | sync | Set DMA address. |
| `53h` | `BDOS_FLAGS` | 2 / 0 | sync | `[rodsk, error_mode]`; replaces `DRV_SETRO`/`F_ERRMODE` on `50h` and drops `BDOS_PROBE` (`FFh`). |
| `54h–57h` | Record shortcuts | 0 / 3 | DMA | `READ`, `WRITE`, `RREAD`, `RWRITE` (dense, no holes). |
| `88h–BFh` | IOX GPIO | same | sync | Unchanged. |

Also drop `BDOS_CLOCK_READ` (`80h`) and `BDOS_CLOCK_WRITE` (`81h`) from
`bdos.c` and `calls.h`; switch `guest/zsdos.asm` to call synchronous `13h`/`17h`
RTC commands directly.

### Firmware internals

- Merge `operands[6]` and `reply[16]` in `control.c` into one 16-byte buffer
  plus a 1-byte `pending` flag (saves 5 B static SRAM and removes
  `memset`/`memcpy` on every DMA hot-path call).
- Deduplicate the `bdos.c` FCB span check between `bdos_control_execute()` and
  `read_fcb()` (preserving `0x01ff` on span failure) and duplicate
  `launch_standalone()`/`error_mode` checks.
- Move `timing_speed()`, `timing_set_speed()`, and `clock_mode` (`run_start`,
  `run_drain`, `run_stop`) out of `#if FEAT_SIMH_PSEUDO` so native `04h`/`05h`
  stays available when `FEAT_SIMH_PSEUDO=0`.

### SIMH `FEh` cuts

These cuts preserve `CPM2.DSK`, `CPM3.DSK`, `R.COM`, `W.COM`, `HDIR.COM`,
`DATE.COM`, `CPU.COM`, `SPEED.COM`, and `SBC_simh_z80ctrl`.

| Commands | Action | Reason and estimated saving |
| --- | --- | --- |
| `15h–18h`, `21h` (periodic & software IRQs) | Drop (`simh/irq.c`, `simh/irq.h`, `iorq_simh_ack()`, `simh_irq_busy`/`simh_irq_pending()` checks in `z80.c`/`io.c`). Optionally keep `17h`/`18h`/`21h` in `parameters = 2;` to avoid desync. | Hardware cannot emulate SIMH's direct handler jump (`18h`); RomWBW `SBC_simh_z80ctrl` never starts `15h`. Saves ~650–800 B flash and ~48 B SRAM. Update [simh-signals.md] for the removed interrupt scope. |
| `00h`, `01h`, `02h`, `0Fh` (nested debug timers) | Drop (`timer_stack[10]`, `timer_depth`, `timing_start`/`elapsed`/`print`/`reset`, 3 `PROGMEM` strings). | Prints raw text onto the Z80 console UART from inside I/O dispatch. AltairZ80 `TIMER.COM` becomes a clean no-op; RomWBW `TIMER.COM` is unaffected. Saves ~250–350 B flash and 41 B SRAM. |
| `1Eh` (`CMD_URL`) | Drop string consumer. | `SIMH003` already causes `URL.COM` to exit immediately. Saves ~16–24 B flash. |
| `06h` `VERSION` (`SIMH003`) | Keep. | Required probe for `R`, `W`, `HDIR`, `DATE`, `CPU`, and `URL`. |
| `03h–05h`, `10h–11h` (ACIA1 tape) | Keep. | Core `R.COM` / `W.COM` transfer path. |
| `0Eh`, `1Ch`, `1Dh`, `22h` (`RESET`, `SEPARATOR`, `FIND`, `SET_TAIL`) | Keep. | Wildcard expansion and tail path parsing for `R`, `W`, and `HDIR`. |
| `07h–0Ah` (ZSDOS & CP/M 3 RTC) | Keep. | Used by `SBC_simh_z80ctrl` (`simrtc.asm`) and CP/M 3 `DATE.COM`. |
| `19h–1Ah` (stopwatch) | Keep. | Used by `SPEED.COM` (~40–60 B flash, 4 B SRAM). |
| `1Fh–20h` (`GET_SPEED`/`SET_SPEED`) | Keep. | Used by `CPU.COM` and `SPEED.COM`; shares timing code with native `04h`/`05h`. |
| `0Ch` (bank select ignore) | Keep. | 1-byte parameter consume stub for legacy probes. |

### Guest library and test cleanup

- Strip all `Z8C_SIMH_*`, `z8c_simh_*`, `Z8C_HDSK_*`, `z8c_hdsk_*`, and
  `z8c_blk_read`/`z8c_blk_write` wrappers from `guest/z80ctrl.asm` (native
  programs use FAT). Add small `z8c_get_speed`/`z8c_set_speed` (`04h`/`05h`)
  wrappers.
- Make `guest/z8ctest.asm` 100% native `05h/06h` so it runs under J4
  `00h–3Fh`: drop `t_stopwatch` and `FEh FIND`, switch to native `04h`/`05h`
  and `13h`, and keep a small local `20h–27h` helper for `z8ctest block <unit>`.
- Keep local `FDh`/`FEh`/`20h–2Eh` helpers inside `guest/dskbench.asm`.
- Update `guest/ticks.asm`, `guest/clock.asm`, `guest/zsdos.asm`,
  `guest/RomWBW` (`hbios.asm`, `z8ctmr.asm`, `z8crtc.asm`, `z8cdsk.asm`,
  `snios.asm`), and `scratch/romwbw-simh/RomWBW` (`hbios.asm`).

### Hot-path performance guardrails

Disk, BDOS and CP/NET hot paths must not trade speed for code size:

- Mark `control_sel_write()` `NOINLINE` alongside `control_dat_read()` and
  `control_dat_write()`, and verify with `avr-objdump -d` that
  `iorq_dispatch()` has zero stack spills.
- Check hot ranges (`54h–57h`, `20h–2Eh`, `40h–4Fh`) first in
  `control_sel_write()`, and gate `< 0x20` sync commands in `submit()` behind
  one `if (command < CTRL_CMD_BLK_READ)` check.
- Leave `sector.c`, `disk_sync()`, `cache.c`, and `record.c` untouched; keep
  `fat_mailbox_t` internal and `bdos_execute()` test-only.

### Affected files and acceptance checks

Affected areas (excluding `docs/blog/`):

1. **Firmware:** `control.{h,c}`, `bdos/{calls.h,bdos.h,bdos.c}`,
   `fat/{fat.h,fat.c,file.c,path.c,directory.c}`,
   `simh/{timing.c,simh.c,internal.h,hdsk.c}` (removing `irq.{c,h}`),
   `bus/{io.c,z80.c}`, and `src/{cpm.c,benchmark.c}`.
2. **Guests & RomWBW:** `guest/{z80ctrl.asm,ticks.asm,clock.asm,z8ctest.asm,zsdos.asm,dskbench.asm}`,
   `guest/RomWBW/Source/HBIOS/{hbios.asm,z8ctmr.asm,z8crtc.asm,z8cdsk.asm}`,
   `guest/RomWBW/Source/CPNET/z80ctrl/snios.asm`, and
   `scratch/romwbw-simh/RomWBW/Source/HBIOS/hbios.asm`.
3. **Tests & docs:** `control_mock_test.c`, `bdos_mock_test.c`,
   `fat_mock_test.c`, `cpnet_fat_image_test.c`, `cli_mock_test.c`,
   `simh_mock_test.c`, `io_mock_test.c`, `host_cases.py`,
   `integration/{guests.py,romwbw.py}`, `rev6/{checks.py,simh.py}`,
   `test_board.py`, `docs/audit_doxygen.py`,
   `docs/developer/hardware-validation.md`,
   `docs/developer/plans/loose-ends/simh-signals.md`, and the reference docs
   (`control-interface.md`, `guest-assembly.md`, `io-ports.md`,
   `bdos-service.md`, `glossary.md`, `romwbw-port.md`, `zsdos-runtime.md`,
   `native-programming.md`).

### Measured results

Built with Atmel AVR platform 5.3.0 and AVR GCC 7.3.0 (`-Os -flto`) on parent
`df37d65` + working tree (`guest/RomWBW` `3500a5f` + edits,
`scratch/romwbw-simh/RomWBW` `5e43aca` + edits).

| Rev 6 build | Phase 1 (B) | Revision 2 (B) | Delta vs Phase 1 | Delta vs default |
| --- | ---: | ---: | ---: | --- |
| Default all-on (`rev6`) | 91,442 / 4,620 | **89,456 / 4,522** | −1,986 / −98 | baseline |
| `FEAT_SIMH_HDSK=0` | 90,202 / 4,609 | **88,212 / 4,511** | −1,990 / −98 | −1,244 / −11 |
| `FEAT_SIMH_HDSK=0 -DFEAT_SIMH_PSEUDO=0` | 86,460 / 4,303 | **85,982 / 4,296** | −478 / −7 | −3,474 / −226 |

Compared with the Dec 22 `27db328` baseline (91,016 / 4,654), default Rev 2 is
**−1,560 B flash / −132 B static SRAM**.

- **`iorq_dispatch()` disassembly:** `avr-objdump -d` on
  `firmware/.pio/build/rev6/firmware.elf` confirms zero stack spills, zero
  pushes/pops, and no frame pointer setup (`in r28,0x3d` / `sbiw r28` absent).
- **Guests & RomWBW:** All 14 guests assembled cleanly (`zsdos.bin` stayed at
  3,645 B, `iox.prg` 900 B, `z8ctest.prg` 2,418 B, `dskbench.prg` rebuilt with
  local `FDh`/`FEh` and `UPTIME_MS`). `RCZ80_z80ctrl_ram.rom` (393,216 B),
  `RCZ80_z80ctrl.rom` (524,288 B), and `SBC_simh_z80ctrl.rom` (393,216 B) all
  carry `Z8CI\x02` at `FBh–FFh`, and `hd1k_combo.img` includes the rebuilt
  CP/NET clients.
- **Host verification:** 71/71 host C mocks (`host_cases.py`, after removing
  `simh-irq`), full `both` integration suite (with `irq-im0..2`, `nmi-wake`,
  and obsolete `bad-setting` removed and `bad-revision` updated to corrupt
  `SYSINFO` byte 2), and `romwbw --seed 0` (22/22) all passed.
- **Rev 6 runner rehearsal:** Reassembled `CLOCK_COM` (252 B, stopwatch latch,
  ZSDOS & CP/M 3 RTC, reset) and `HDSK_CREATOR` (1,038 B, Revision 2
  `z80ctrl.asm`) in `rev6/simh.py`, removed `IRQ_PROBE`, and accepted
  `Z8CDSK0:` alongside `HDSK0:` in `rev6/checks.py`. `test_board.py` passed
  60/60 (1.430 s) and `run_board.py rehearse` passed in 45.557 s.
- **Physical Rev 6 smoke test (2026-12-26):** Ran on checkout `df37d65` plus
  working tree (RomWBW `7b6646a` / `ab0ba93`, card marker
  `REV6 E94E-A264 7732931c5aa9`, `89,456 B` flash written and verified in
  24.00 s). `UART0 passed in 271.318 s`, all 13 checks (`clock`, `monitor`,
  `files`, `memory`, `debugger`, `guests`, `simh`, `simh_pseudo`, `romwbw`,
  `standalone`, `md0`, `transfer`, `cleanup`) passed:
  - **RTC:** Adjusted from `07:13:56` to `07:21:21`, verified advancing
    (`07:21:24` after 3.1 s).
  - **SIMH `FEh` & `HDSK`:** `READ V-2.26` (`R SIMHTST/DATA.BIN` 5.0385 s,
    3,303 B/s), `WRITE V-1.18` (`W SIMHTST/OUT/DATA.BIN B` 4.3003 s,
    3,870 B/s), `SHLOOP` 2 / 4 / 10 MHz = 3.8683 / 1.9873 / 0.8541 s,
    `CLOCK_COM`, `BANK_PROBE`, and `HDSK_CREATOR` + 4,224 B HDSK round-trip
    passed.
  - **RomWBW `Z8CDSK0:` CP/NET (16,640 B):** slice 0 `K→A` 3.9672 s
    (4,194 B/s), `A→K` 2.999 s (5,549 B/s), repeat 2.7181 s (6,122 B/s) /
    2.2336 s (7,450 B/s); slice 3 `K→A` 2.0143 s (8,261 B/s), `A→K` 1.1662 s
    (14,268 B/s), repeat 1.9888 s (8,367 B/s) / 1.1434 s (14,553 B/s).
  - **Standalone BDOS:** `SEQREAD.COM`, `PIP.COM`, and `ALTCOPY.COM` passed;
    `PIPCOPY.BIN` (16,640 B) FAT timestamp `2026-12-26 07:24:12` matched both
    RTC (`07:24:12`) and PC clock (`07:24:12.74–07:24:13.23`).
  - **`MD0:` RAM disk (464 records, B→B):** slice 0 2.8083 s, slice 3 2.1881 s.
  - **ZMODEM round-trip:** Matching SHA-256 hashes and clean Intel HEX decode.
- **Skipped:** Doxygen audit, `dskbench.prg` hardware run, and remaining
  release and equipment checks.

### 12-slot disk model follow-up

After `13febdc`, disk slots moved to a 12-slot layout with an optional
sector-size override so `A:` is no longer reserved for floppy boot and native
RomWBW gets 8 drives:

- **`A:`–`H:` (slots 0–7):** 137-byte Altair/AltairZ80 floppies or 512-byte
  RomWBW/native block disks (`20h–27h` / `28h–2Fh`, `DISK_INFO` 0–7,
  `Z8CDSK0:`–`Z8CDSK7:`, auto-discovering `/ROMWBW/HD0.IMG`–`HD7.IMG`).
- **`I:`–`L:` (slots 8–11, `FEAT_SIMH_HDSK=1`):** SIMH `FDh` hard disks (units
  0–3). Exact 8 MiB images default to 128-byte AltairZ80 (`HDSK SIMH`) and
  other valid 512-byte multiples default to 512-byte `FDh`.
- **Override:** `mount [drive filename [128|512]]` forces 128-byte (I–L,
  exact 8 MiB only) or 512-byte raw mode (for example, `mount I: HD.IMG 512`
  for an 8 MiB RomWBW image on `SBC_simh_z80ctrl`). Incompatible mounts appear
  as empty drives without warnings.

| Rev 6 build | `13febdc` (B) | 12-slot `[128\|512]` (B) | Delta |
| --- | ---: | ---: | --- |
| Default all-on (`rev6`) | 89,456 / 4,522 | **89,426 / 4,770** | −30 / +248 |
| `FEAT_SIMH_HDSK=0` | 88,212 / 4,511 | **88,076 / 4,511** | −136 / 0 |

- **`iorq_dispatch()` disassembly:** zero stack spills, no pushes/pops, and no
  frame pointer.
- **Host checks:** `pio run -d firmware -e host -t check` (all C mock variants
  and 75/75 host tool tests), `both`, `romwbw --seed 0` (22/22), and
  `test_board.py` (60/60) all passed.
- **Physical Rev 6 smoke test (2026-12-26):** Updated `E94E-A264` over ZMODEM
  (`ROMWBW.ROM`, `Z8CTEST.PRG`, `MARK.TXT`, backup `/BACKUPS/20261226.002`,
  marker `REV6 E94E-A264 59f68770a83d`), uploaded `89,426 B` flash, and passed
  all 13 checks (`UART0 passed in 283.091 s`).
  - **RomWBW `Z8CDSK0:` CP/NET (16,640 B):** slice 0 `K→A` 2.7058 s
    (6,150 B/s), `A→K` 4.0095 s (4,150 B/s), repeat 2.7064 s (6,148 B/s) /
    2.2567 s (7,374 B/s); slice 3 `K→A` 1.9878 s (8,371 B/s), `A→K` 1.1753 s
    (14,158 B/s), repeat 1.9775 s (8,415 B/s) / 1.1643 s (14,292 B/s).
  - **`MD0:` RAM disk (B→B):** slice 0 2.8084 s, slice 3 2.1882 s.
  - **SIMH `FEh`:** `R` 5.1257 s (3,246 B/s), `W` 4.3702 s (3,808 B/s).
- **Additional physical Rev 6 checks (2026-12-26):** Fixed `romwbw_geometry`
  in `guest/dskbench.asm` (`64, 3fffh`) and `image_bytes = RAW_BYTES` in
  `firmware/test/run_disk_bench.py` for exact 8 MiB `mount I:/L: ... 512`,
  rebuilt `dskbench.prg` and passed both local rehearsals before running on
  `E94E-A264`:
  - **`dskbench` 128-byte (47 s, auto-detected 8 MiB on `I:`/`L:`):**
    `seq-read` 927 ms, `seq-write` 3,129 ms, `random-read` 890 ms,
    `random-write` 3,194 ms (all 8 raw checks, read-only and persistence
    passed).
  - **`dskbench` 512-byte `--romwbw` (36 s, `mount I:/L: ... 512`):**
    `seq-read` 239 ms, `seq-write` 534 ms, `random-read` 244 ms,
    `random-write` 519 ms (all 8 raw checks, read-only and persistence
    passed).
  - **Edge cases & `SBC_simh_z80ctrl` (48 s):** short (`512 B`, `Z8CI\x02`)
    and wrong-revision (`Z8CI\x01`) marked ROMs were rejected without
    disturbing `A: BLKTEST.IMG`; 5× `run`/HALT loops on `FEh 20h` stopped
    cleanly at `2.000 MHz (clkdiv=10)`; software-clock debugger stepping
    through `2004`/`2008`/`200c` applied `4.000 MHz (clkdiv=5)` without
    restarting PWM and halted cleanly; `mount [128|512]` validation matched;
    `SBC_simh_z80ctrl` auto-detected 512-byte `I: HD0.IMG` (49 MiB) and
    booted `1.0` (`HDSK0:` slice 0) to `A>` with working `DIR`.
- **Skipped:** Doxygen audit and strict Pages build (`doxygen` and `mkdocs`
  not installed), stack-watermark diagnostic build and external-equipment
  checks (tracked in `loose-ends/`).

## Original plan

Replace the three-port mailbox. Let native programs, ZSDOS and CP/NET choose
where to keep their data, reduce repeated setup and keep sequential speed.
Discover hardware before using it, make monitor stops safe and ship a matched
upgrade. Console traffic stays on the four ACIAs, disk transfers on FDh and
SIMH services on FEh. Guest SPI returns without exposing the onboard expander.

| Acceptance criterion | Result and remaining limit |
| --- | --- |
| Discover once and address the right hardware | Host and CPU/RAM checks passed for boot, gaps between disks, capacity and read-only media. The first fetch on the ROM/RAM board is untested. |
| Reuse settings without stale state or duplicate I/O | Canceled setters, failed resets, missed grants, pause and resume passed. The latest clock change was tested only on the host. |
| Preserve data and sequential speed | Readbacks passed. Small timing differences depend on the workload. |
| Share time and protect peripherals | Timer and mock exchanges passed. Clock drift, signals and external loopbacks are untested. |
| Upgrade and recover without losing files | Staging, installs and readbacks passed. Repeat with a reproducible release and a complete rollback. |

## Release checks

The work started from clean z80ctrl `96d36d3` and RomWBW `bf4ca64` and landed
in `27db328`. The fork went through `b53b26e` (control interface), `1e61ca4`
(read-only disks), `fe343d9` (shorter requester) and `a415768` (reply checks).
The [build register] has the hashes of every tested binary.

1. From a clean checkout, fetch `a415768` and compare the gitlink and
   `SOURCE.TXT` with the [port source links][port].
2. [Build the ROM and disk][build ROM]. Compare `SNIOS.SPR` on slice 0 and
   `NDOS3.COM` on slice 3 with the build and with their copies in
   `CPN12Z8C.LBR` and `CPN3Z8C.LBR` in user 4. A matching ROM hash alone misses
   a changed client. The local build passed this check.
3. Run the [host checks][checks], [assembler comparisons][guest build] and
   [package integration][package] with `Z80CTRL_CARD` set to the extracted
   `sd_card`. Boot both z80ctrl configurations and build generic SIMH. Send a
   real request from each installed and archived client. Check that mismatched
   old and new parts fail before any write.
4. On disposable media, upgrade the matched set, boot both slices, copy both
   ways and compare. Restore the previous set and repeat. Include native PRGs,
   ZSDOS, the ROM, both clients and both archives. Run the [board
   workload][hardware] and the failure cases below. The [disk
   update][RomWBW guide] passed in the host emulator on 2026-12-22, from
   `c58179c` clients to `a415768`. The board run and rollback remain.
5. All seven [Doxygen profiles][audit] pass. Rerun links and Pages after
   archiving this plan.

### Hardware still needed

| Setup | What to check |
| --- | --- |
| CPU/RAM Rev 6 with the latest build | Stop during a pending FEh speed change. The clock output must stay stopped while I/O finishes and during software stepping, then resume. Reject a short or wrong-size marked ROM before running it. |
| ROM/RAM board | Capture the four window selections, reset and first /M1 for a PRG in noncontiguous pages. Boot the 512 KiB ROM. Launches must not depend on the monitor's `base`. |
| Stack use with interrupts | Repeat RomWBW boot and `PIP`, the deepest file and debugger paths and a 256-byte SPI transfer. The earlier measurements predate the ROM loader change. |
| Oscilloscope and calibrated clock | Capture /WAIT and the bus handoff around stops. Compare uptime with HBIOS ticks under sustained disk load and across a wrap. |
| UART loopback and external expander | Run ACIATEST and [IOX validation], including A0–A1, reserved pins and a warm reset. |
| MCP3008 and logic analyzer | With U2 at address 1 on SPI1, send `01 80 00` slowly. Expect one select for 24 clocks and readings near 0 and 1023 at ground and reference. Recheck GPIO, SD and RTC afterward. |

### Optional optimizations

These trials used the 91,108-byte build before the final size pass and
measured linked size only. Repeat them on the current build, time sequential
transfers and reject any change in data, status or errors.

| Candidate | Saving and what to check |
| --- | --- |
| Combine the FCB range checks in `read_fcb` and `bdos_control_execute` in [bdos.c] | 78 bytes. Check the full 33- or 36-byte range. FFDFh and FFDCh are the last legal addresses. Keep the `FF 01 00` error and measure sequential speed. |
| Remove the redundant `ld a,b` before `ld a,50h` at `select_state_done` in [ZSDOS] | Compare occupied bytes before padding, because the file size is fixed. |
| Retire the old `bdos_execute` adapter | The linker already discards it. Move its callers in `bdos_mock_test.c` and `export_bdos.h` to CTRL and DATA first. |
| Replace the four-byte record opcode table | Arithmetic saved 4 bytes each of flash and SRAM. Moving it to flash saved 4 of SRAM for 8 of flash. Not worth it without a timing comparison. |
| Narrow the DMA range checks | BDOS 8 bytes, FAT 4 and SPI 8. Keep zero-length FAT and 256-byte SPI transfers valid. Merging the BDOS reset checks cost 18. |
| Release the PRG loader's stack before launch | Keeping `dma_load_prg` separate cost 156 bytes. The `launch` frame is 859 bytes. Measure headroom first. |

Consider combined address and transfer commands or automatic increments only
if a real program with moving buffers still pays a noticeable cost. Define
partial transfers, wrapping, cancellation and resuming before a trial.

## Implementation notes

The [wire reference], [guest calling conventions] and [ZSDOS runtime] define
the interface. These notes explain choices and cases that a similar-looking
change could break.

### Transactions

- The final operand submits the request once. For commands without operands,
  the CTRL write does. A new command discards unread results but can't undo a
  finished write.
- Failure status is set before requesting the bus, so a missed grant reads as
  FFh, or `FF 01 00` for BDOS. Never retry an uncertain write.
- FDh is different. It commits a staged write when the guest reads its status.
- Only the low port byte is decoded, so INIR and OTIR work as B changes. Don't
  sweep selectors on a live system. Some commands change data.
- One resident client owns the BDOS settings. Native FAT settings are separate.
  A setter invalidates its own field until the high byte arrives.

### Launch and native files

- The loader applies the [PRG header][PRG]'s bank byte independently of `base`.
  It rejects entries 1 and 2, empty images and ranges that wrap. It allows for
  both windows selecting the same page.
- Arguments go in after the program and the count goes last, so the argument
  area may lie inside the image.
- The FAT handle is part of the opcode, so a copier can alternate files without
  selecting one. Validate the handle first. A full transfer takes eight port
  accesses with setup, five after changing one setting and two when reusing
  both.
- CLOSE_ALL tries every close and keeps the first failure.
- Monitor memory commands can remap a paused guest. Restore its mapping before
  resuming.
- The [loader][The loader] requires a `Z8CI` revision 1 marker at FBh–FFh and
  the exact ROM length, 384 KiB for CPU/RAM or 512 KiB for ROM/RAM. The file
  must load and close successfully before it runs.

### BDOS and clients

| Area | Rule to preserve |
| --- | --- |
| Discovery | Require a count of 53, `5A 38 01`, the service bit and BDOS revision 1 through 50h / FFh. SNIOS probes before sending settings and caches a mask or error mode only after a successful reply to function 28 or 45. |
| Replies | Read status first and the reason after FFh. Check the error class before using it as an index, even for `FF FF`. Keep the third byte for directory lengths. |
| Users | ZSDOS handles users 0–31. SNIOS checks users 0–15 and explicit drives 1–8. All users share each exported directory. |
| Reset | Function 13 restores the drive and address defaults, including DMA 0080h. Function 37 keeps them. Both keep the user and error mode. Send the full temporary mask after a reset. |
| Other calls | Keep function 40 on the general path and 53h reserved. Function 44 doesn't make a transfer multi-record. |
| Runtime | `Z8ZS` header, revision 7. Bootstrap at F0FDh, identification F100h, CALL 5 target F106h and BIOS vectors FF00h–FF32h. Reject a `.COM` that overlaps them. |

### Disks, time and peripherals

- **Units keep their physical numbers.** Units 0–6 are slots B–H, including
  gaps. A is only for floppy boot.
- **FDh command 04h describes a default disk even when none is mounted.** Keep
  this for AltairZ80 and report incompatible geometry in [SYSINFO].
- **Trust the file size as well as the partition.** The packaged partition
  claims 1,048,576 blocks at LBA 2,048, but the file has 100,352 sectors. Only
  six slices fit. Check the whole block address before narrowing it.
- **HBIOS reads the disk list straight into its tables.** It takes the 18
  SYSINFO header bytes at PREINIT, then seven five-byte INIRs to offset 12 of
  successive 17-byte device records. The flags reuse byte 16, and the driver
  uses FDh as a constant. Check that no bytes remain, and cancel the rest when
  HDSK is disabled. DIOMEDIA, resets and slice scans reuse this list.
- **ACIA input and output can have different routes.** HBIOS reports FFFFh for
  a baud rate when the route is split or unknown.
- **SIMH support doesn't mean there is an RTC.** Check feature bit 5, SIMH003
  and a valid clock reading.
- **HBIOS ticks must not drift.** It subtracts uptime modulo 2³², divides by 20
  and carries the remainder. Poll at least every 49.7 days.
- **Clock reads and writes take effect at one point.** A read is latched on the
  command OUT. SET_MS changes the stopwatch on its fourth byte.
- **Try a 1 kHz interrupt only if calibrated measurements justify it.** Service
  the SD timeouts every tenth tick. Compare missed ticks, UART overruns and
  throughput.
- **Finish reading guest RAM before selecting an SPI device.** RAM access uses
  SPI itself. Chip 0 is private, and GPIO writes can't change reserved pins.

## Regression cases

Repeat these when changing the corresponding service.

| Area | Cases that tell failures apart |
| --- | --- |
| [Decoder][parser tests] | Reserved and disabled commands, wrong directions, partial setters and J4 coverage. Expect no bus grant for a setter and one for a record. Drop a grant after success. |
| [Native files][file tests] | A 129-byte file with 128-byte requests, then seek and reuse the length. A short read of 256 bytes, partial writes (562 of 1,024 bytes), exhausted handles and several failed closes. |
| Launch | A 255-character command line, truncated and overlapping images, arguments at the top of RAM, and one cleanup per load. |
| Clock | Polls of 19 + 1 ms, 1,000 polls of 1 ms, a 32-bit wrap, and setting ticks and seconds separately. The FEh stopwatch wraps after 65.536 s. |
| SPI transfers | 1, 255 and 256 bytes at both rates, invalid selections, unreserved headers and wrapping buffers |
| [Shared files][BDOS mocks] | GETCWD, FAT and SYSINFO between CALL 5 requests. DMA at FF80h accepted and FF81h rejected. Users 0 and 31, extended errors and an all-user search. |
| Disk reset, in the [guest tests][Guest regressions] | Pause, rename A's launch directory and reset with function 13 or 37. Expect 01FFh, and a default-drive create must change neither disk. File calls stay blocked until a reset and setup succeed. Accept 00FFh for a submit file. |
| Pause during I/O | Send Ctrl+] before and after dispatch on both clocks. Testing only at opcode fetches misses the gap between /WAIT and dispatch. SYSINFO must still return `5A 38`. A reset before FDh status must discard the staged write. |
| [Clock stop][stop] | Finish a waiting cycle once before taking the bus. `simh_run_drain` in the [SIMH clock state] must stop FEh command 20h from restarting the clock. |
| Session end | Open `TEST.BIN` with 30h and flags 06h, HALT and delete it. Both `debug 0` and `run 0` must release it. Breakpoints and Ctrl+] must not. |
| [Packaged guests][RomWBW replay] | A boot and file request on each slice, gaps and incompatible mounts, the mount lock and malformed discovery. The wrong client must stop before setup. |
| Embedded probes | Keep `FAT_STAT_STUB`, CHMOD and HDSK_CREATOR in the Rev 6 tests and disk benchmark in step with the guests. |

## Firmware size

Rev 6 at 20 MHz, Atmel AVR platform 5.3.0 and AVR GCC 7.3.0, with the same
features and flags. Static SRAM excludes the stack and heap.

| Build | Flash (change) | Static SRAM (change) |
| --- | ---: | ---: |
| Stock `96d36d3` with RomWBW `bf4ca64` | 87,212 | 4,570 |
| Review build on Rev 6 | 90,778 (+3,566) | 4,654 (+84) |
| Clock and loader fixes | 91,108 (+3,896) | 4,654 (+84) |
| Final build | 91,010 (+3,798) | 4,654 (+84) |

The final size pass saved 98 bytes. Fixed 22-byte FAT stat checks saved 62, a
16-bit argument cursor 40 and a single ROM marker check 20. A separate ROM
streaming buffer cost 22 but cut the `cli_romwbw` stack frame from 575 to 63
bytes. Earlier, splitting the loader saved 36 bytes but added a stack frame.
Forced BDOS inlining saved nothing, and separate dispatch added 10.

HBIOS grew by 456 bytes in both z80ctrl ROMs. Generic SIMH didn't change.

| Client | Resident SNIOS | SPR / NDOS3.COM | CP/M 2.2 program space ends at |
| --- | ---: | ---: | ---: |
| Stock card | — | 1,664 / 4,864 | C700h |
| `baseline` | 1,647 | 2,176 / 5,376 | C500h |
| `trial2` (shorter requester) | 1,533 | 2,048 / 5,248 | C600h |

### Flash breakdown

This accounts for the 3,896 bytes added before the size pass.

| Code and data | Change | Main contributors |
| --- | ---: | --- |
| Native FAT | +742 | Commands, handles and replies. The transfer loop grew by 2 bytes. |
| PRG launch and banking | +742 | Launch +582, bank mapping +80, messages +80 |
| ROM and binary loading | +595 | `cli_romwbw` +418, messages and markers +169, generic loader +8 |
| BDOS | +509 | Request path 1,738 bytes against 1,252, other handlers +23 |
| Stop, reset and cleanup | +495 | Code +428, messages +67 |
| SYSINFO | +472 | Snapshot +388, baud encoding +84 |
| CTRL, DATA and shared dispatch | +455 | New decoding +665, old dispatcher −210 |
| GPIO | −10 | |
| Removing `cpmuser` | −179 | |
| Other | +75 | |

[flash.csv] has the symbols and inclusive byte ranges. Link-time optimization
moved FAT and BDOS code into `control.c`, so its apparent growth of 3,981 bytes
includes work from other files. The breakdown splits the 2,764-byte `execute`
by its branches in `avr-objdump -d`: 1,738 for BDOS, 898 for FAT and 128 for
shared dispatch and SPI checks. Removing a feature changes inlining, so measure
a build before predicting a saving.

### Stack measurements

Diagnostic builds added 22 static bytes. The heap didn't move and the stack
never reached it. Accept a reading only if the copy finished.

| Rev 6 workload | Peak stack | Smallest gap |
| --- | ---: | ---: |
| 512-byte copy, 128-byte buffer | 1,875 | 9,834 |
| 512-byte copy, 512-byte buffer | 2,209 | 9,500 |
| CP/M 2.2 boot and both `PIP` directions | 1,767 | 9,942 |
| CP/M 3 boot and both `PIP` directions | 1,765 | 9,944 |

## Performance

Rev 6 ran a 10 MHz Z80 with waits on all I/O. Times are medians unless noted.
Compare only within a batch. Disk layout, client placement and the first
allocation after a boot all affect the result.

### Discovery and setters

- For 4,096 SYSINFO probes, a faster baud encoder cut count-only reads from 924
  to 247 ms and full reads from 2,658 to 1,981 ms. See [probes.csv].
- Committing a setter on its final operand saved about 7 µs per BDOS operand
  and 10 µs per native one. Moving both addresses for a batch of records fell
  from 1,315 to 1,257.5 ms for reads and 1,276 to 1,219 for writes. Fixed
  addresses didn't change. See [setters.csv].
- Repeated ZSDOS reads and writes fell from 1,015 and 1,029 to 803 T-states
  each. SNIOS sends fell from 2,526 and 2,573 to 1,956 and 1,939. These counts
  predate the review fixes. See [guest-cycles.csv].

### Native copies

These copies used 16,384 bytes with a unique number in each record. Times are
in ms and exclude open and close.

| Build / request size | Runs | Fixed read | Moving read | New copy | Overwrite |
| --- | ---: | ---: | ---: | ---: | ---: |
| Stock / 128 | 3 | 98 | 99 | 999 | 1,034 |
| Stock / 512 | 3 | 76 | 77 | 252 | 277 |
| 128-byte buffer / 512 | 5 | 74 | 75 | 281 | 283 |
| 512-byte buffer / 512 | 5 | 60 | 60 | 267 | 217 |
| Restored stock / 512 | 2 | 79.5 | 80.5 | 358 | 500.5 |

The larger request accounted for most of the copy gain. On the host, requests
of 512 bytes or more cut sector reads and writes from 66 and 67 to 35 and 37.
[native-copies.csv] and [host-copies.csv] have every sample, including the slow
first run of the restored stock build.

### Why some writes got slower

Writing 130 records to a new file took 148 ms on stock (146–180) and 159 with
the 512-byte buffer (159–190). **That 11 ms increase is unexplained.** The host
did fewer operations with the larger buffer, and the instrumented runs below
didn't reproduce it.

Two later builds timed the SD ready poll. In those, the new build was faster on
a new file but slower on recreated and overwritten files. Times are medians in
ms.

| Stock → 512-byte buffer | Runs each | Transfer | Waiting for the card | Everything else |
| --- | ---: | ---: | ---: | ---: |
| New file | 3 | 178 → 148 | 94.92 → 74.69 | 83.04 → 73.31 |
| Recreated file | 2 | 144 → 160.5 | 61.93 → 87.95 | 82.07 → 72.55 |
| Overwrite | 3 | 212 → 220 | 93.39 → 111.18 | 118.61 → 108.77 |

The new build saved about 10 ms outside the card in all three cases. Longer
card waits made the recreated and overwritten files slower overall. Two more
overwrites per build, in the `-reuse` rows, went the other way, from 221.5 to
210.5 ms. None of this shows which waits occurred in the uninstrumented runs.
Subtract the waits **for each run** before taking medians. Adding a guest delay
would use up that saving. See [records.csv] and [sd-waits.csv].

### PIP and the first copy

[pip.csv] has three batches. `initial` varied too much to show a speedup.
`followup` compares the shorter requester and firmware. All 48 of its outputs
matched. `review` compares the build before and after the review fixes.

- Warm copies in `followup` got faster. K: to A: and back went from 2.768 and
  2.308 s to 2.646 and 2.212 on slice 0, and from 2.024 and 1.226 to 1.972 and
  1.134 on slice 3. The first 1,025-record copy to A: on slice 0 got slower,
  9.386 to 10.872 s. Replacing the archives also moved files on the disk, so
  don't credit or blame the requester alone.
- In `review`, K: to A: on slice 0 rose from 2.722 to 2.910 s. With both builds
  on the same card and requester, the ranges overlapped: 2.808–2.925 against
  2.792–2.935 s, and 2.322–2.344 against 2.319–2.351 back.
- **The first copy after a boot scans the FAT.** On every host build the first
  A: to K: copy read 197 more sectors than the second. The first free cluster
  was in FAT sector 198, past the combo image, and FatFs searched up to it. Get
  a sector trace before assuming the same on a physical card. See
  [host-pip.csv].
- CP/M 2.2 `PIP` adds a zero record to an exact 1,024-record local file. Use
  1,025 records to avoid the ambiguity.

## Verification

| Target | Evidence and limits |
| --- | --- |
| Host and guests | `check`, `guest`, `guest-compare` and `integration-all` passed on the final build. Tests covered reduced features, all 256 opcodes, gaps between disks, incompatible media, the mount lock and resuming. |
| Package | Fresh and incremental staging, the extracted package and a RomWBW replay passed. The old probe and old ROM were rejected. |
| Final board smoke test | All 13 checks passed in 289.506 s on the 91,010-byte image. [smoke-final.csv] has the times and readback hashes. It ran no new failure tests. |
| Tools | Links, strict Pages, 51 CI helper tests and seven Doxygen 1.18.0 profiles passed. Clang wasn't available for the AVR header checks, and the sanitizer runtimes weren't installed. |

**On the CPU/RAM board:**

- Both slices booted and `S` listed six labels. The monitor refused to unmount
  during a pause, and `run` resumed at the same prompt.
- A read-only 32-block disk in unit 6, with units 1–5 empty, appeared as disk
  2. Block 31 could be read, block 32 couldn't, and a write to 31 was rejected.
- PRGs ran across windows with bank bytes 93h and 27h, at entry zero and with
  `base 20000`.
- GREET, ARGS, CAT, TICKS, CLOCK, BDOSTEST, CPNTEST and Z8CTEST passed.
  ACIATEST skipped the loopback.
- All four failed-reset cases, HALT cleanup and SYSINFO during a pause passed
  on the review build, before the final fixes.

### Measurement revisions

The [build register] maps each measurement label to files, hashes and sizes. A
pair of commits gives the nearest ones before and after a local build. Neither
necessarily reproduces it.

- **December 22.** Everything falls between `96d36d3` and `27db328`. Rebuilding
  each reproduced the stock image and the final installed HEX.
- **Clients.** `baseline` matches the SNIOS source at `b53b26e` and `1e61ca4`.
  `trial2` differs from `fe343d9` only by a comment. The final clients match
  `a415768`. The source of the clients saved from the stock card is unknown.
- **December 21.** The [DMA trials](#completed-dma-trials) fall between
  `5d40b1b` and `20cb6dd` with RomWBW `0cc665f`.

### Reading the data files

Each CSV keeps every sample, including slow runs. An empty cell means the
measurement didn't apply or wasn't taken.

| File | Labels and units |
| --- | --- |
| [probes.csv] | `STK` is the stock wrappers, `PRE` the stock mailbox prepared once and `NEW` revision 1 before the faster baud encoder. `new` came after it, and `post` is stock restored. |
| [setters.csv] | `nosd-` rows have no SD activity. |
| [records.csv] | `candidate` is the control. `final` is the 512-byte buffer benchmark, `scratch512` in the build register, **not** the final build. |
| [native-copies.csv] | `new128` and `new512` give the buffer size. `stock-post` is stock restored. |
| [sd-waits.csv] | Multiply ticks by 0.0128 for ms (Timer1 at 20 MHz / 256). Compare only instrumented builds. `final` has the 512-byte buffer, `-post` is stock repeated afterward and `-reuse` kept the allocation. |
| [pip.csv] | `initial`: `OLD` is stock. `NEW` and `hot` are revision 1. `followup`: `candidate` is the control, and `optimized` has the shorter requester and firmware. Run `first` follows a boot or size change. `review`: `old` and `new` are before and after installing. `control-old` and `control-new` share a card and requester. |
| [host-pip.csv] | `baseline` is the control and `trial2` the shorter requester. `stock` used the original clients with ROM `115b67c`. `addrhi` counts high-address writes, and `selections` lists setter codes in hex with decimal addresses. |
| [trials.csv] | `A`, `B` and `C` are the mailbox-free trials. `minus_case` names the control in the same run. Port times include the Z80's own cycles and /WAIT. |
| [hybrid-trials.csv] | Compare `status_lite` with `packed_seq`, the equally efficient guest. |
| [images.csv][build register] | Compare `loader-` rows with `scratch128`, `dispatch-` rows with `scratch512` and `review-` rows with `six-byte`. Rows without a hash keep sizes from build logs. |

### Backups and local files

The test card keeps displaced files in four directories. Don't reuse the
one-time update scripts on it without rehearsing. The card had no
prepared-card marker and different firmware installed, so the saved stock build
was flashed before any comparison.

| Backup | Contents |
| --- | --- |
| `/CIBACK` | Original distribution. The original clients and archives are also in user 0 on both slices. |
| `/CI2BACK` | The `baseline` clients, `CF22OLD.SPR` and `CF3OLD.COM`, and their archives from user 4, `CF12OLD.LBR` and `CF3OLD.LBR`. The ROM didn't change. |
| `/PRGBACK` | Eleven files replaced when the PRG header changed |
| `/CIFBACK` | ZSDOS source and binary, both clients and both archives from before the review fixes. All six matched the earlier build. |

Logs and builds are under `scratch/` in the original checkout. Git ignores
them.

| Directory | Useful files |
| --- | --- |
| `control-interface-implementation/` | Stock `firmware.hex`, `new.hex`, `new-optimized.hex` and `physical-probes/` |
| `control-interface-followup/` | `guestperf/`, `copy-counts-*.csv`, the `trace*-results/` directories, `board-135629/`, `deploy-140525/` and `sdtrace-142700/` |
| `native-prg-abi/` | `board-144715/` and the package from the PRG header change |
| `control-interface-review/` | Failure scripts `repro.py`, `edge.py` and `pwmEdge.py`, `physical-151215/`, `final-package/`, and the final size trials and logs in `precommit-sizes/` and `precommit-final/` |
| `dma-hybrid/` | Scripts for the [DMA trials](#completed-dma-trials) |

## Completed DMA trials

**Complete · 2026-12-21.** An earlier study at `5d40b1b` compared ways to
shorten the old mailbox on port 07h and kept the stock protocol. Its port
numbers and sizes apply only to those trials. The full procedures are in this
plan at Git revision `96d36d3`. The restored stock HEX has SHA-256
`35448d57d3b314d6afb1772bb9b4786c9511cd0de9f10fd8b1f4a48fa0c03063`.

Most of the time wasn't in the mailbox. Reading it and writing the reply took
43.9 µs per record, or 5.7 ms over a 130-record copy. An empty request took
22.7 µs, and sending nine operands with their status took 53.5. Adding these
separate times overstates a saving, because the reply leaves its page selected
for the next access. See [trials.csv] and [dma-prototypes.csv].

The study didn't check full packet equivalence, peak stack or release
packaging. Stock writes ranged from 302 to 2,077 ms.

### Lessons for future transfer changes

- **Time changing addresses.** Fixed reads stayed at 230–232 ms, but moving
  reads went from 245 to 251–264. Alternate buffers and include one that
  crosses a page.
- **Test calls from two callers.** Matching all 36 FCB bytes on 5,469 separate
  calls missed corruption between callers. Put GETCWD between CALL 5 reads.
- **Compare with an equally efficient guest.** Saving 10 µs per call came to 1
  ms over 260 reads. It cost 154 more bytes of flash, 4 of static SRAM, 52 in
  ZSDOS and 75 in each requester. See [hybrid-trials.csv] and
  [hybrid-sizes.csv].
- **Preparing a request once helps reads.** 260 reads fell from 194 to 181 ms.
  Writes stayed at 305.
- **Check the count and the next file position after a short transfer.** A
  failure after 178 of 260 bytes must leave the position at 178.
- **File size can hide growth.** Every ZSDOS file stayed at 3,645 bytes while
  its code grew by 134–221.

### Why address placement matters

In the largest `PIP` trace, 2,042 of 2,047 successive requests had identical
inputs, but none had identical FCB contents. This is why the interface keeps
addresses and rereads the FCB. See [workloads.csv].

On Rev 6, a new high address byte needs an extra [expander] transfer. Dropping
the mailbox reply for 130 reads cut transfers from 1,302 to 1,172 but doubled
the high-address writes, from 260 to 519. Count transfers after moving a
client. Counting memory calls misses this.

[audit]: ../../../build-docs.md#audit-conditional-code
[BDOS mocks]: ../../../../../firmware/test/bdos_mock_test.c
[bdos.c]: ../../../../../firmware/lib/emulation/bdos/bdos.c
[build register]: control-interface/images.csv
[build ROM]: ../../../romwbw-port.md#build-the-rom-and-disk-image
[checks]: ../../../firmware-build.md#run-the-host-tests
[ci-and-releases.md]: ../../../ci-and-releases.md
[dma-prototypes.csv]: control-interface/dma-prototypes.csv
[expander]: ../../../../../firmware/lib/iox/mcp23s17.c
[file tests]: ../../../../../firmware/test/fat_mock_test.c
[flash.csv]: control-interface/flash.csv
[four-window-mapper.md]: ../../builds-tests-and-documentation/alternate-hardware-checks.md#four-window-mapper
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/firmware-features/control-interface.md
[guest build]: ../../../guest-build.md#assemble-the-programs
[guest calling conventions]: ../../../../reference/guest-assembly.md
[Guest regressions]: ../../../../../firmware/test/integration/guests.py
[guest-cycles.csv]: control-interface/guest-cycles.csv
[hardware]: ../../../hardware-validation.md
[host-copies.csv]: control-interface/host-copies.csv
[host-pip.csv]: control-interface/host-pip.csv
[hybrid-sizes.csv]: control-interface/hybrid-sizes.csv
[hybrid-trials.csv]: control-interface/hybrid-trials.csv
[installation guide]: ../../../../guides/firmware-installation.md
[IOX validation]: ../../builds-tests-and-documentation/alternate-hardware-checks.md#io-expander-and-peripherals
[iox-hardware-validation.md]: ../../builds-tests-and-documentation/alternate-hardware-checks.md#io-expander-and-peripherals
[native-copies.csv]: control-interface/native-copies.csv
[package]: ../../../host-integration.md#test-a-package-before-copying-it-to-a-card
[parser tests]: ../../../../../firmware/test/control_mock_test.c
[pip.csv]: control-interface/pip.csv
[port]: ../../../romwbw-port.md
[PRG]: ../../../../reference/control-interface.md#native-prg-abi
[probes.csv]: control-interface/probes.csv
[records.csv]: control-interface/records.csv
[RomWBW guide]: ../../../../guides/sd-card.md#upgrade-a-romwbw-disk
[RomWBW replay]: ../../../../../firmware/test/integration/romwbw.py
[sd-waits.csv]: control-interface/sd-waits.csv
[setters.csv]: control-interface/setters.csv
[SIMH clock state]: ../../../../../firmware/lib/emulation/simh/simh.c
[smoke-final.csv]: control-interface/smoke-final.csv
[stop]: ../../../../../firmware/lib/bus/z80.c
[SYSINFO]: ../../../../reference/control-interface.md#sysinfo-01h
[The loader]: ../../../../../firmware/src/cpm.c
[trials.csv]: control-interface/trials.csv
[verifying-changes.md]: ../../../verifying-changes.md
[wire reference]: ../../../../reference/control-interface.md
[workloads.csv]: control-interface/workloads.csv
[ZSDOS]: ../../../../../guest/zsdos.asm
[ZSDOS runtime]: ../../../zsdos-runtime.md
