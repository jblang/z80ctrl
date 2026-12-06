# RomWBW Platform Drivers, Block-Disk DMA & CP/NET FAT Server Implementation Plan

## 1. Goal & Scope

This plan covers an incremental, native **RomWBW** port for `z80ctrl` (CP/M 2.2, ZSDOS, and CP/M 3), structured in six progressive phases so each milestone boots and can be verified on hardware before moving on:

1. **Phase 1 — Bare Minimum to Boot RomWBW**: ACIA Master Reset + FIFO-aware `TDRE`, shared `diskimg.c` + dedicated block-disk DMA `hdisk.c` (port `0x07`), `MM_Z80CTRL` ROMless memory manager + `MM_Z2` 512K ROM/RAM config, and thin `z8cdsk.asm` HBIOS driver booting standard 512-byte RomWBW `.img` disks (`INTMODE = 0`).
2. **Phase 2 — Additional Hardware Support (Polled Baseline, `INTMODE = 0`)**: Chip-independent BCD RTC + battery-backed NVRAM (`z8crtc.asm` → enables `DATE`, ZSDOS timestamps, and persistent `NVSW` boot switches on both DS1302 & DS1306), CPU clock speed calibration/control (`CB_CPUKHZ` / `BF_SYSGET_CPUSPD` / `BF_SYSSET_CPUSPD`), runtime `UART1` baud control (`z8cser.asm`), optional `TMS9918A`/`SN76489` config toggles, plus AVR-side `SCTIM` (`0x0F`) and `/INT` (`z80_sync_irq()`) groundwork (kept disabled in RomWBW configs until Phase 5).
3. **Phase 3 — CP/NET Support**: Extract shared `cpmfs.c` (maintaining `bdos.bin` compatibility), add AVR CP/NET 1.2 & 3.0 server (`cpnet.c`, User 0, multi-drive FAT mounts), expose DRI serial transport on polled virtual ACIA1 (`0x0D`/`0x0E`, CIO Unit 1) for unmodified `CPN12SER.LBR`/`CPN3SER.LBR` while preserving both physical UARTs, plus optional fast DMA SNIOS on port `0x0C` (Stage 3D).
4. **Phase 4 — SIMH / Altair `.dsk` Disk Support**: 137-byte `.dsk` de-skewing & framing codec inside `diskimg.c` (reusing the shared raw-137B layer with `disk.c`), paired with `MID_SIMH1M` & `MID_ALT315` DPBs in RomWBW `CBIOS` and `CPM3`.
5. **Phase 5 — Hardware `/INT`, `INTMODE = 1` & `SCTIM` Bring-Up (Optional Post-CP/NET)**: Isolate and resolve the Rev 6 `/INT` + `INTMODE = 1` zero-output startup hang, verify open-drain MCP23S17 `/INT` + `/M1`-ungated `/WAIT` INTA behavior in isolation, and decouple serial I/O from IM 1 via multi-port polled `z8cser.asm` so only the 50 Hz `SCTIM` tick (not per-byte UART RX) incurs SPI `/INT` overhead.
6. **Phase 6 — Cleanup & Codebase Review**: Remove the unused `filedma` interface (`lib/emulation/filedma.{c,h}`, port `0x0B`), evaluate now-unblocked `FF_USE_FASTSEEK 1` in `diskimg.c`, and audit `z80ctrl` + `RomWBW` diffs for dead code, SRAM/Flash savings, and documentation updates.

---

## 2. System Architecture & Port Map

```mermaid
flowchart TB
    subgraph Z80["Z80 Guest (RomWBW: Ph 1-4 INTMODE=0 -> Ph 5 Optional INTMODE=1)"]
        OS["CP/M 2.2 / ZSDOS / CP/M 3"]
        CPNET_CLI["Phase 3: RomWBW CP/NET Client<br/>CPN12SER (1.2) / CPN3SER (3.0)"]
        CBIOS["RomWBW CBIOS / CP/M 3 BIOS<br/>(Phase 4: + MID_SIMH1M / MID_ALT315)"]
        HBIOS["RomWBW HBIOS<br/>(Phase 1: MM_Z2 / MM_Z80CTRL<br/>Phase 2: CPUKHZ / CPUSPD)"]
        ACIA0["Phase 1/2: Polled ACIA0 (CIO Unit 0)<br/>0x80/0x81 (Ph 5: Polled Z8CSER0)"]
        ACIA1["Phase 3: Polled ACIA1 (CIO Unit 1)<br/>0x0D/0x0E (CP/NET Serial)"]
        Z8CSER["Phase 1 sser -> Phase 2 z8cser<br/>0x40/0x41 (UART1 + Baud)"]
        Z8CDSK["Phase 1: z8cdsk.asm (DIO)<br/>Port 0x07 (z80ctrl DMA 0x00-0x03)"]
        Z8CRTC["Phase 2: z8crtc.asm (RTC+NVRAM)<br/>Port 0x07 (z80ctrl DMA 0x20-0x23)"]
        SCTIM_Z["Phase 5: Stock sctim.asm (50 Hz)<br/>Port 0x0F (IM 1 /INT)"]
        EXT_CARDS["Phase 2 Optional: tms.asm (0xBE)<br/>& sn.asm (0xFF)"]
        DMA_SNIOS["Phase 3D Optional: DMA SNIOS<br/>Port 0x0C (CPNET_DMA)"]

        OS --> CPNET_CLI
        OS --> CBIOS
        CBIOS --> HBIOS
        HBIOS --> ACIA0
        HBIOS --> ACIA1
        HBIOS --> Z8CSER
        HBIOS --> Z8CDSK
        HBIOS --> Z8CRTC
        HBIOS -.-> SCTIM_Z
        HBIOS -.-> EXT_CARDS
        CPNET_CLI -->|"Stock CPN12SER / CPN3SER<br/>CIO Unit 1 FastPath"| ACIA1
        CPNET_CLI -.->|"Optional Fast Path"| DMA_SNIOS
    end

    subgraph AVR["z80ctrl AVR Firmware (ATmega1284P / AVR128DB64)"]
        IORQ["iorq_dispatch() + z80_sync_irq()"]
        SIO["Phase 1/2: sio.c (UART0/UART1<br/>Reset, FIFO TDRE, RTS-Gated RX)"]
        Z8CSYS["Phase 2: z8csys.c (via 0x07 & 0x0F)<br/>Clock, UART Baud, BCD RTC+NVRAM, SCTIM"]
        CPNET_SER["Phase 3: cpnet_ser (0x0D/0x0E<br/>DRI Serial Framing, Polled Safe)"]
        CPNET_DMA["Phase 3D Optional: cpnet_dma (0x0C)"]
        CPNET_CORE["Phase 3: cpnet.c + cpmfs.c + fcb.c<br/>CP/NET 1.2 & 3.0 Engine"]
        HDISK["Phase 1/2: hdisk.c (Port 0x07)<br/>Unified z80ctrl DMA (Disk + Sys + RTC)"]
        DSK88["disk.c (0x08-0x0A)<br/>Altair 88-DISK Controller"]
        DISKIMG["Phase 1/4: diskimg.c (Shared 8-Slot Table)<br/>Raw 512B + Phase 4 SIMH/Altair 137B Codec"]
        HW["AVR HW: UART0/1, PWM CLK,<br/>DS1302/DS1306 RTC, 100Hz Timer, IOX /INT"]
        FATFS["FatFs R0.15 (FF_FS_TINY=1)<br/>SD Card"]

        ACIA0 <--> IORQ
        ACIA1 <--> IORQ
        Z8CSER <--> IORQ
        Z8CDSK <--> IORQ
        Z8CRTC <--> IORQ
        SCTIM_Z <--> IORQ
        DMA_SNIOS <-.-> IORQ

        IORQ --> SIO
        IORQ --> Z8CSYS
        IORQ --> CPNET_SER
        IORQ -.-> CPNET_DMA
        IORQ --> HDISK
        IORQ --> DSK88

        SIO --> HW
        Z8CSYS --> HW
        CPNET_SER --> CPNET_CORE
        CPNET_DMA -.-> CPNET_CORE
        CPNET_CORE --> FATFS
        HDISK --> DISKIMG
        DSK88 --> DISKIMG
        DISKIMG --> FATFS
    end
```

### Complete Conflict-Free Z80 I/O Port Map

| Port(s) | `z80ctrl` Device | Phase | RomWBW / Guest Role |
| --- | --- | --- | --- |
| `0x00–0x03` | `z8cdev`/`z8creg`/`z8cdlo`/`z8cdhi` | Existing (unchanged) | `0x00`=raw RTC (legacy), `0x01–0x07`=MCP23S17 GPIO (legacy) |
| **`0x07`** | `z80ctrl` (`Z80CTRL_DMA`, `hdisk.c`) | **Ph 1 + Ph 2** | Unified RomWBW DMA mailbox (`0x00–0x03` Disk, `0x10–0x12` Sys/Clock/Baud, `0x20–0x23` RTC+NVRAM), keeping `0x0F` free for stock `SCTIMIO` |
| `0x08–0x0A` | `dskstat`/`dskctrl`/`dskdata` | Existing (**Ph 1** refactor) | Altair 88-DISK (`disk.c`, backed by shared `diskimg.c`) |
| `0x0B` | `fatfs` (`Z80CTRL_FATFS_DMA`) | Removed in **Ph 6** | Legacy `filedma.c` removed during Phase 6 cleanup (frees port `0x0B`) |
| `0x0C` | `bdos` | Existing (+ **Ph 3D** opt) | Legacy `bdos.bin` DMA adapter / optional Phase 3D DMA SNIOS |
| **`0x0D–0x0E`** | `cpnets`/`cpnetd` | **Ph 3** | Virtual ACIA1 for CP/NET serial (`ACIA1`, CIO Unit 1, polled `INTMODE = 0`) |
| **`0x0F`** | `sctim` (`Z80CTRL_SCTIM`) | **Ph 2** AVR / **Ph 5** ROM | Emulated SC737 50 Hz Timer (`sctim.asm`, `SCTIMIO = $0F`; enabled in Phase 5) |
| `0x10–0x13` | `uart0`/`uart1` | Existing | Legacy Altair SIO aliases |
| `0x40–0x41` | `uart1s`/`uart1d` | Existing (**Ph 2** baud) | Physical `UART1` (Ph 1: stock `sser.asm` → Ph 2: `z8cser.asm` → Ph 3: CIO Unit 2) |
| `0x78–0x7C` | `wbwbank` | Existing (**Ph 1** `MM_Z80CTRL`) | 512K ROM/RAM (`MM_Z2`) or ROMless 512K RAM (`MM_Z80CTRL` @ `0x78`) |
| `0x80–0x81` | `uart0s`/`uart0d` | Existing (**Ph 1/2/5**) | Physical `UART0` console (Ph 1–4 polled `ACIA0` → Ph 5 polled `Z8CSER0` w/ baud) |
| `0xA9–0xAA` | `msxcol`/`msxrow` | Existing | MSX keyboard (unused by RomWBW) |
| `0xBE–0xBF` | `tmsram`/`tmsreg` | Existing (**Ph 2** opt) | External `TMS9918A` video (optional `TMSMODE_COLECO` via stock `tms.asm`) |
| `0xFF` | `sn76489` | Existing (**Ph 2** opt) | External `SN76489` sound (optional `SNMODE_RC` via stock `sn.asm`) |

### Key Architectural Findings Verified Against Both Codebases

1. **RomWBW HBIOS handles banking and multi-sector I/O automatically (`Source/HBIOS/hbios.asm:4880-5145`)**:
   - Inside `z8cdsk.asm`'s single-sector callback, `HL` and the 12-byte `hdisk_mailbox_t` are always in the Z80's currently mapped 64 KiB address space, so unbanked `mem_read()`/`mem_write()` in `hdisk.c` works identically on both `MM_Z2` and `MM_Z80CTRL`.
2. **RomWBW's bundled serial CP/NET binaries work unmodified for *both* CP/M 2.2 and CP/M 3**:
   - Direct inspection of `RomWBW/Source/CPNET/serial/cpnet12/snios.spr` (1,664 B) and `cpnet3/ndos3.com` (4,864 B) confirms identical `BF_SYSGET_CIOFN` binding to **CIO Unit 1** (`E=1`), DRI serial framing, and `FNC=0xFF`/`0xFE`.
3. **Concrete gotchas caught during codebase audit**:
   - **6850 ACIA auto-detect (`acia.asm:629-643`)**: `ACIA_DETECT2` writes `$03` (Master Reset) and requires reading back `0x00`, then writes `$02` and requires `(status & 0x0E) == 0x02`.
   - **6850 ACIA `INTMODE=1` RTS flow control (`acia.asm:52-58, 224-261`)**: Under `INTMODE=1`, `acia.asm` uses a 32-byte RX ring buffer (`ACIA_BUFSZ=32`) and writes `ACIA_RTSOFF` (`%01000000`, bit 6) when half-full, discarding overflow past 32 bytes. Gating RX-ready/IRQ on RTS in `sio.c` and `cpnet_ser` prevents ring-buffer drops on pasted console bursts and 170–260 byte CP/NET replies.
   - **Open-drain `/INT` SPI cost & `/WAIT` INTA interaction (`bus.h:166-175`, `bus_rev56.h`, `mcp23s17.c`, `io.c:287-333`, `z80.c:112-170`)**: On Classic boards, `/INT` sits on MCP23S17 `U4` (`GPA2` on Rev 5/6, `GPB3` on Rev 3/4) behind 5 MHz SPI (`3` bytes / ~6–8 µs per `iox0_write`), and Rev 6's `U1B`/`J4`/`U3C`/`D3` `/WAIT` circuit is not gated with `/M1`, so Z80 INTA cycles (`/M1=0, /IORQ=0, /RD=1, /WR=1`) also trap `iorq_dispatch()` whenever `A7:A6` (`PC`) hits a jumpered `J4` quadrant. Meanwhile `avr_uart.c` already buffers serial RX in a 128-byte AVR ISR FIFO, and CP/NET (`cpnet_ser`) delivers packet bytes synchronously from AVR RAM on Z80 `IN` — so `INTMODE = 0` (polled `ACIA0`/`Z8CSER`/`ACIA1`) runs reliably and losslessly without touching `/INT`, while Phase 5 isolates and enables `INTMODE = 1` + 50 Hz `SCTIM` cleanly.
   - **RomWBW LBA addressing, `MAKDPH` `CSV` allocation, and CHS floppy seek (`cbios.asm:1401,1625-1663,3195-3273`, `CPM3/diskio.z80:493-615`, `hbios.asm:7677`)**:
     - For non-floppy (`DIODEVICE bit 7 = 0`) LBA devices, `CBIOS` and `CPM3` hardcode 16 physical 512-byte sectors/track (`SPT=64`) and `CBIOS` `MAKDPH` allocates `CKS_HD = 0` (0-byte `CSV`!). Therefore `DPB_SIMH1M` and `DPB_ALT315` MUST use **`SPT = 64, OFF = 3`** (`3 × 64 = 192` reserved sectors = `6 × 32` SIMH boot tracks) and **`CKS = 0`** (`8000h` in CP/M 3) with `DIODEVICE` attr `$00`.
     - Standard 512-byte RomWBW floppies (`MID_FD*`) report `DIODEVICE` attr `$80` (CHS floppy, `CKS_FD=64`/`ALS_FD=128`), and `Z8CDSK_SEEK` converts CHS `(cyl, head, sec)` → LBA using the unit's `spt` (`9`/`15`/`18`, 2 heads) in ~10 Z80 instructions (bypassing `HB_CHS2LBA`, which hardcodes 16×16) and sets bit 31 so `HB_DSKINCLBA` works for multi-sector floppy reads too.
   - **RomWBW LBA bit 7 (`hbios.asm:5271`)**: `hdisk.c` masks bit 31 (`lba &= 0x7FFFFFFFUL`) and bounds-checks `< img->blocks` and `< 0x00800000` (FatFs 4 GiB 32-bit `FSIZE_t` ceiling).
4. **AVR Resource Budget (`test/README:27-31`)**:
   - Baseline: **72,432 / 131,072 B Flash (55.3%)**, **3,084 / 16,384 B Static RAM (18.8%)**.
   - Peak static RAM across Phases 1–4: **~4.5 KiB / 16 KiB (~28%)** (`diskimg` reuses `disk.c`'s 8 `FIL` slots for only ~70–90 B net SRAM; `avr_uart` +128 B; `z8csys` ~20 B; `cpmfs`+`cpnet` ~600–700 B).
   - Phase 6 `filedma` removal reclaims **~2.5–3 KiB Flash** and **~150+ B static SRAM** (`cli_buf[128]` + `dma_state` + pattern buffer).

---

## 3. Working Rules & Compatibility Constraints

- Preserve existing CLI command names (`mount`, `unmount`, `boot`, `date`, `baud`, `clkdiv`, etc.), legacy I/O ports (`0x00–0x03`, `0x08–0x0A`, `0x0C`, `0x10–0x13`, `0x40/0x41`, `0x80/0x81`), and `bdos.bin` (`cli_runcom`) compatibility.
- Keep `z80ctrl` firmware compiling cleanly with `-Wall -Werror=return-type -Werror=uninitialized -Werror=maybe-uninitialized -Werror=incompatible-pointer-types` for `ATmega1284P` (`rev6`) and passing `AVR128DB64` peripheral checks.
- Keep RomWBW modifications self-contained inside the gitignored `RomWBW/` tree following RomWBW's module, `DDB`, and cascading `Config/` conventions so they can be exported as a clean patch/PR.
- Every firmware subsystem must have host-side AddressSanitizer + UndefinedBehaviorSanitizer tests wired into `test/run_host_tests.py` compiling and executing production code directly.
- Do not modify bundled FatFs (`lib/fatfs/`) during Phases 1–5; evaluate optional `FF_USE_FASTSEEK 1` only in Phase 6 after `filedma` is removed.

---

## 4. Incremental Implementation Plan

### Phase 0: Build & Verification Baseline

- Build RomWBW's native Unix tools in `RomWBW/Tools/unix/` (`uz80as`, `zxcc`, `cpmtools`, `lzsa`, `compress`) via `make -C RomWBW/Tools`.
- Confirm `srec_cat` availability (`srecord` package, used by `RomWBW/Source/HBIOS/Makefile` for bank checksums).
- Run `python3 test/run_host_tests.py` and `pio run -e rev6` to record baseline Flash/SRAM sizes and verify zero pre-existing failures.

**Milestone**: Unmodified `RCZ80_std` builds; `z80ctrl` baseline host tests and `rev6` build pass.

---

### Phase 1: Bare Minimum to Boot RomWBW

**Goal**: Get RomWBW booting CP/M 2.2, ZSDOS, and CP/M 3 from standard 512-byte `.img` disk images on `z80ctrl` with the smallest possible surface area (`INTMODE = 0`, polled console + DMA block disk).

#### Stage 1A — Minimal `z80ctrl` Serial Fix + Shared `diskimg.c` + Block-Disk DMA (`hdisk.c`, Port `0x07`)

**Files (`z80ctrl`)**:
- `lib/avr/avr_uart.h`, `lib/avr/avr_uart.c`
- `lib/emulation/sio.h`, `lib/emulation/sio.c`
- `lib/emulation/diskimg.h`, `lib/emulation/diskimg.c` (new — extracted from `lib/emulation/disk.c`)
- `lib/emulation/disk.h`, `lib/emulation/disk.c` (refactored to thin 88-DISK controller over `diskimg`)
- `lib/emulation/hdisk.h`, `lib/emulation/hdisk.c` (new — port `0x07`)
- `lib/bus/io_devices.h`, `lib/bus/io.c`
- `test/sio_mock_test.c` (new), `test/hdisk_mock_test.c` (new), `test/avr_uart_mock_test.c`, `test/io_mock_test.c`, `test/run_host_tests.py`

**Changes**:
1. **UART FIFO & ACIA detection (`avr_uart.c`, `sio.c`)**:
   - Split `UART_BUFF` into `UART_RX_BUFF 128` (+128 B SRAM) and `UART_TX_BUFF 64`; add `uart_txfree(uint8_t uart)`.
   - Track per-port `ctrl` byte (initialized `0x00` for legacy compatibility); add `sio0_control`/`sio1_control` write handlers in `io_devices.h`.
   - Master Reset `(ctrl & 0x03) == 0x03` → `sio_status()` returns `0x00` (passes `ACIA_DETECT2`); report `TDRE=1` whenever `uart_txfree() > 0`.
2. **Shared disk image layer (`diskimg.{c,h}`) + thinned `disk.c`**:
   - Extract the 8-slot `FIL` table (`DISKIMG_NUM_DRIVES = 8`) out of `disk.c` into `diskimg.c` with format/geometry metadata (`format`, `media_id`, `dev_attr`, `spt`, `readonly`, `from_cfg`, `blocks`, `bootstart`, `bootend`) and a dirty-cache flush hook (`diskimg_set_flush_hook`) registered by `disk.c`.
   - Phase 1 format detection covers raw 512-byte RomWBW HD (`MID_HD = 4`, `dev_attr = $20` if `>16640` blocks else `$00`, `spt = 16`) and standard 512-byte RomWBW floppy sizes (`360K`/`720K`/`1.11M`/`1.2M`/`1.44M` → `MID_FD*`, `dev_attr = $80`, `spt = 9/15/18`), plus preserving raw 137-byte passthrough (`diskimg_read_raw137`/`diskimg_write_raw137`) and `FA_OPEN_ALWAYS` semantics for `disk.c`'s existing `drive_mount`/`drive_bootload`/`test/disk_mock_test.c`.
   - Implement `diskimg_read_block()` / `diskimg_write_block()` for `DISKIMG_RAW_512` (512-byte aligned FatFs transfer + `f_sync` on write). *(Phase 4 will plug 137-byte SIMH/Altair block translation straight into these two functions with zero changes to `hdisk.c` or `z8cdsk.asm`.)*
3. **Unified RomWBW DMA device (`hdisk.{c,h}`, port `0x07`, Phase 1 `"hdisk"` -> Phase 2 `"z80ctrl"`)**:
   - `IN A, ($07)` resets `dma_state` and returns magic **`0x5A`**; 3 writes (`mb_lo`, `mb_hi`, `cmd`) execute synchronously.
   - 12-byte `hdisk_mailbox_t`: `unit (+0)`, `status (+1: 0=OK,1=IO,2=RANGE,3=RO,4=NOMEDIA)`, `bufaddr (+2)`, `lba (+4)`, `media_id (+8)`, `dev_attr (+9)`, `spt (+10)`, `flags (+11)`.
   - `HDISK_CMD_INIT (0)`, `HDISK_CMD_INFO (1)`, `HDISK_CMD_READ (2)`, `HDISK_CMD_WRITE (3)`: `/ROMWBW/DISKS.CFG` or `HD0..HD3.IMG`, 512 B DMA transfers with bit-31 LBA masking and `f_sync`.
4. **`romwbw` CLI shortcut (`src/cpm.c`, `src/cli_commands.h`)**: `romwbw [filename]` loads `/romwbw/romwbw.rom` (or the specified file) via `mem_loadbin(mem_write_banked, ...)` and runs from `0`.

#### Stage 1B — Minimal RomWBW Port (`MM_Z80CTRL`, `z8cdsk.asm`, & `RCZ80_z80ctrl*` Configs)

**Files (`RomWBW/`)**:
- `Source/HBIOS/std.asm` (`MM_Z80CTRL .EQU 13`)
- `Source/HBIOS/hbios.inc` (`DIODEV_Z8CDSK .EQU $13`)
- `Source/HBIOS/cfg_MASTER.asm` (`Z8CDSKENABLE`, `Z8CDSKTRACE`, `Z8CDSKBASE .EQU $07`, `Z8CDSKCNT .EQU 8`)
- `Source/HBIOS/hbios.asm` (`MM_Z80CTRL` init `LD A,$F0; OUT ($78),A` & 4-instruction `HBX_BNKSEL_INT`, include `z8cdsk.asm`)
- `Source/HBIOS/z8cdsk.asm` (new, ~220 lines, modeled on `hdsk.asm`)
- `Source/CBIOS/cbios.asm` (`DEV19 .DB "Z8CDSK$"` in `DEVTBL`)
- `Source/Apps/devlist/devlist.asm` (`PS_DDZ8CDSK .TEXT "Z8CDSK$"`)
- `Source/HBIOS/Config/RCZ80_z80ctrl.asm` (new — `MM_Z2` 512K ROM/RAM)
- `Source/HBIOS/Config/RCZ80_z80ctrl_ram.asm` (new — ROMless `MM_Z80CTRL` 512K RAM on `BANK_PORT=0x78`)

**Details**:
- `z8cdsk.asm`: 3-instruction detect (`IN A,($07); CP $5A`), 20-byte `DDB` × up to 8 units (160 B HBIOS RAM), `Z8CDSK_SEEK` supporting both LBA (`BIT 7,D`) and CHS floppy (`MID_FD*`, 10-instruction `MULT8` conversion storing LBA with bit 31 set for `HB_DSKINCLBA`), 1-DMA-call `Z8CDSK_RWSEC`.
- Initial `RCZ80_z80ctrl*.asm` configs: `INTMODE .SET 0`, `ACIAENABLE .SET TRUE` (`ACIACNT .SET 1`, `ACIA0BASE .SET $80`), `SSERENABLE .SET TRUE` (`$40/$41` for `UART1` temporarily until Phase 2's `z8cser.asm`), `Z8CDSKENABLE .SET TRUE`, unused drivers disabled.

**Phase 1 Milestone**: All host tests (`sio_mock_test`, `hdisk_mock_test`, unchanged `disk_mock_test`) pass; both `RCZ80_z80ctrl` and `RCZ80_z80ctrl_ram` build cleanly; RomWBW boots on `z80ctrl`, prints banner on `ACIA0`, detects `Z8CDSK0..n`, and boots CP/M 2.2 / ZSDOS / CP/M 3 from standard RomWBW `.img` files with persistent reads/writes.

---

### Phase 2: Additional Hardware Support

**Goal**: Expose `z80ctrl`'s onboard RTC + NVRAM, 50 Hz IM 1 tick interrupts + RTS-gated ACIA RX interrupts, programmable CPU clock speed, dynamic `UART1` baud switching, and optional TMS9918A/SN76489 card configs.

#### Stage 2A — `z80ctrl` Firmware (`z8csys.c`, Unified Port `0x07` DMA, RTC NVRAM, `SCTIM`, Open-Drain `/INT`, ACIA RTS/RXIE)

**Files (`z80ctrl`)**:
- `lib/peripherals/rtc.h`, `lib/peripherals/rtc_ds1302.c`, `lib/peripherals/rtc_ds1306.c`
- `lib/peripherals/mmc.c` (hook 50 Hz divider onto existing 100 Hz timer callback)
- `lib/emulation/z8csys.h`, `lib/emulation/z8csys.c` (new — system, RTC/NVRAM, and `SCTIM` logic)
- `lib/emulation/hdisk.h`, `lib/emulation/hdisk.c` (extend port `0x07` DMA dispatcher with commands `0x10..0x23`)
- `lib/emulation/sio.h`, `lib/emulation/sio.c` (RTS flow-control gating + `sio0_irq_pending()`)
- `lib/bus/z80.c`, `lib/bus/io_devices.h`, `lib/bus/io.c`
- `test/z8csys_mock_test.c` (new), `test/hdisk_mock_test.c`, `test/sio_mock_test.c`, `test/io_mock_test.c`, `test/run_host_tests.py`

**Changes**:
1. **RTC NVRAM helpers**: Add `rtc_nvram_size()` (`31` on DS1302, `96` on DS1306), `rtc_nvram_read(idx)`, and `rtc_nvram_write(idx, val)` (clearing write-protect on DS1302/DS1306 as needed).
2. **Unified Port `0x07` (`"z80ctrl"`, `Z80CTRL_DMA`) system & RTC DMA commands (`hdisk.c` + `z8csys.c`)**:
   - `Z8C_CMD_SYS_INFO (0x10)` / `Z8C_CMD_SYS_SET_CLKDIV (0x11)`: 10-byte `z8c_sys_mailbox_t` (`status`, `features`, `clkdiv`, `base_clkdiv` captured at `z80_run()` entry, 16-bit `CPUKHZ = (F_CPU/1000)/clkdiv`, `uart_baud[2]` 5-bit `SER_BAUD*` codes, `nvram_size`). `SET_CLKDIV` validates `>= 2` and calls `set_clkdiv()` + `clk_run()`.
   - `Z8C_CMD_SYS_SET_BAUD (0x12)`: 4-byte `z8c_baud_mailbox_t` (`status`, `uart`, `baud_code`, `reserved`) — looks up baud via 32-entry `PROGMEM` table and calls `uart_flush()` + `uart_init()`.
   - `Z8C_CMD_RTC_GET_TIME (0x20)` / `Z8C_CMD_RTC_SET_TIME (0x21)`: 9-byte `z8c_rtc_mailbox_t` (`status`, 7 BCD bytes `YY MM DD HH MM SS WW`, `nvram_size`), calling `rtc_get_date()` / `rtc_set_date()` atomically (gated by `USE_RTC`).
   - `Z8C_CMD_RTC_NVRAM_READ (0x22)` / `Z8C_CMD_RTC_NVRAM_WRITE (0x23)`: 4-byte `z8c_nvram_mailbox_t` (`status`, `index`, `value`, `size`) backed by `rtc_nvram_read()` / `rtc_nvram_write()`.
3. **`SCTIM` 50 Hz Timer (`Z80CTRL_SCTIM` / `"sctim"` on stock RomWBW port `0x0F`)**:
   - Ticked at 50 Hz from `mmc.c`'s 100 Hz callback (`volatile uint8_t sctim_tick`, `sctim_pending`).
   - Read: `(sctim_pending ? 0x00 : 0x80) | (sctim_tick & 0x03)` (bit 7 active-low `INT REQ ACT`); Write: bit 7 enables/disables & clears `sctim_pending`.
4. **RTS-gated ACIA RX IRQ (`sio.c`) & Open-Drain `/INT` (`z80.c`)**:
   - In `sio.c`: pause RX-ready/IRQ when `(ctrl & 0x60) == 0x40` (`ACIA_RTSOFF`); `sio0_irq_pending()` returns true when `(ctrl & 0x80)` (`RXIE`) && RTS asserted && `uart_testrx() > 0` (also setting status bit 7 `IRQ`).
   - In `z80_run()` loop and `iorq_dispatch()` (`irq_sync_function` called before `BUSRQ_LO`/`bus_release()`): sync open-drain `INT_OUTPUT`/`INT_INPUT` only when `(sctim_irq_pending() || sio0_irq_pending() || cpnet_irq_pending())` changes state; always disable `sctim` and release `INT_INPUT` on exit.

#### Stage 2B — RomWBW Hardware Drivers (`INTMODE = 0` Verified Baseline)

**Files (`RomWBW/`)**:
- `Source/HBIOS/std.asm`, `hbios.inc` (`CIODEV_Z8CSER`, `RTCDEV_Z8C`, `SPD_Z80CTRL`), `cfg_MASTER.asm`
- `Source/HBIOS/hbios.asm` (shared atomic `Z8C_DMA_EXEC` on `Z8CDSKBASE`, `CB_CPUKHZ` read via `SYS_INFO`, `SYS_GETCPUSPD`/`SYS_SETCPUSPD`, include `z8crtc.asm` & `z8cser.asm`), `z8cdsk.asm` (call `Z8C_DMA_EXEC`)
- `Source/HBIOS/z8crtc.asm` (new — BCD time + NVRAM via port `$07` `$20..$23`, unlocking RomWBW `NVSW` persistent boot switches)
- `Source/HBIOS/z8cser.asm` (new — replaces `sser.asm` on `UART1` `$40/$41` with `BF_CIOINIT` dynamic baud via port `$07` `$12`)
- `Source/Apps/devlist/devlist.asm` (`PS_SDZ8CSER`)
- `Source/HBIOS/Config/RCZ80_z80ctrl.asm` & `RCZ80_z80ctrl_ram.asm`:
  - Keep `INTMODE .SET 0` and `SCTIMENABLE .SET FALSE` (`BOOT_TIMEOUT .SET -1`) so console `ACIA0` and `Z8CSER` stay polled (`INTMODE = 1` + `SCTIM` moved to Phase 5 after `INTMODE = 1` hung at startup with zero output on Rev 6).
  - Enable `Z8CSYSENABLE`, `Z8CRTCENABLE`, `Z8CSERENABLE`, `CPUSPDCAP = SPD_Z80CTRL`.
  - Document ready-to-enable optional toggles: `TMSENABLE .SET FALSE` (`TMSMODE_COLECO` @ `$BE/$BF`) and `SNENABLE .SET FALSE` (`SNMODE_RC` @ `$FF`).

**Phase 2 Milestone (Verified Booting)**: Boot banner shows calibrated MHz matching `z80ctrl` `clkdiv`; `Z8CRTC` shows live date/time and persists RomWBW `NVSW` autoboot config across power cycles; polled `ACIA0` works reliably backed by AVR's 128 B RX FIFO; `MODE` switches `UART1` baud and `CPUSPD` (`SYS_SETCPUSPD`) toggles Z80 clock speed; optional TMS/SN cards work when enabled.

---

### Phase 3: CP/NET Support

**Goal**: Expose live host FAT directories on the SD card as CP/NET 1.2 & 3.0 network drives (`A:`–`P:`, User 0) accessible from RomWBW's unmodified `CPN12SER.LBR` and `CPN3SER.LBR` clients while keeping both physical UARTs and legacy `bdos.bin` working.

#### Stage 3A — Shared CP/M-on-FatFs Engine (`cpmfs.c` + Thin Legacy `bdos.c`)

**Files (`z80ctrl`)**:
- `lib/emulation/cpmfs.h`, `lib/emulation/cpmfs.c` (new — extracted & generalized from `lib/emulation/bdos.c`)
- `lib/emulation/bdos.c` (thinned to legacy `bdos_mailbox_t` adapter; costs only ~7–19 B SRAM / ~1.5–2.5 KiB Flash)
- `lib/emulation/fcb.h`, `lib/emulation/fcb.c` (reused; add CP/M 3 date/time helper)

**Changes**:
- Parameterize FatFs operations by mount slot (`CPMFS_MAX_DRIVES` = 8 or 16, normalized root path prefixes, stack-built `"<root>/<fatname>"`, never calling `f_chdir()`), user 0 only.
- Safety guard: reject opening any file whose starting cluster (`obj.sclust`) matches a mounted `diskimg` slot.
- Parameterize geometry via `cpmfs_geom_t` (2 KiB blocks / 512 B ALV for legacy `bdos.bin` vs. 4 KiB or 8 KiB blocks / ≤256 B ALV for CP/NET's 8-bit `SIZ`).
- Add CP/M 3 helpers: `cpmfs_truncate()` (BDOS 99), `cpmfs_free_space()` (BDOS 46), `cpmfs_sync()` (BDOS 48), `cpmfs_file_datetime()` (BDOS 102).
- Verify legacy `test/bdos_mock_test.c` and `test/cli_mock_test.c` pass unchanged.

#### Stage 3B — CP/NET 1.2 & 3.0 Protocol Engine + CLI (`cpnet.c`)

**Files (`z80ctrl`)**:
- `lib/emulation/cpnet.h`, `lib/emulation/cpnet.c` (new)
- `src/cpm.c`, `src/cli_commands.h`, `include/z80ctrl.h` (`netmount`, `netunmount`, `netdbg`)
- `test/cpnet_mock_test.c` (new)

**Packet Buffer** (single static 261-byte half-duplex buffer):
```c
typedef struct __attribute__((packed)) {
    uint8_t fmt;        // 0x00 = request, 0x01 = response
    uint8_t did;        // destination node ID (server = 0x00, client = 0xFE)
    uint8_t sid;        // source node ID
    uint8_t fnc;        // BDOS / CP/NET function number
    uint8_t siz;        // payload length minus 1 (0..255 -> 1..256 bytes)
    uint8_t msg[256];   // payload bytes
} cpnet_msg_t;
```

**Supported `cpnet_dispatch()` Functions** (cross-checked against `RomWBW/Source/CPNET/serial/cpnet12/ndos.spr` & `cpnet3/ndos3.com` before coding):
- Session/Network: `0xFF` (`NTWKIN` probe → returns assigned client ID in `did`), `0xFE` (`NTWKDN` shutdown), `64` (`N_LOGIN`), `65` (`N_LOGOFF`).
- Drive/Meta: `13` (`DRV_ALLRESET`), `14` (`DRV_SET`), `24` (`DRV_LOGINVEC`), `27` (`DRV_ALLOCVEC` ≤256 B via 4K/8K blocks), `28` (`DRV_SETRO`), `29` (`DRV_ROVEC`), `31` (`DRV_DPB`), `37` (`DRV_RESET`), `46` (`DRV_SPACE`), `48` (`F_FLUSH`), `98` (`F_FREEBLK`), `101` (`F_DIRLBL`), `105` (`S_GETTIME` backed by `USE_RTC`).
- File I/O: `15` (`F_OPEN`), `16` (`F_CLOSE`), `17` (`F_SFIRST`), `18` (`F_SNEXT`), `19` (`F_DELETE`), `20` (`F_READ`), `21` (`F_WRITE`), `22` (`F_MAKE`), `23` (`F_RENAME`), `30` (`F_ATTRIB`), `33` (`F_READRAND`), `34` (`F_WRITERAND`), `35` (`F_SIZE`), `36` (`F_RANDREC`), `40` (`F_WRITEZF`), `99` (`F_TRUNC`), `102` (`F_TIMEDATE`).
- CLI: `netmount [drive] [path]` (default `A:` = `"."`), `netunmount <drive>`, `netdbg [on|off]`.

#### Stage 3C — DRI Serial Transport on Virtual ACIA1 (`0x0D`/`0x0E`, CIO Unit 1)

**Files (`z80ctrl` & `RomWBW/`)**:
- `lib/emulation/cpnet_ser.c` (or integrated in `cpnet.c`), `lib/bus/io_devices.h`, `lib/bus/io.c`, `lib/bus/z80.c`
- `RomWBW/Source/HBIOS/Config/RCZ80_z80ctrl.asm` & `RCZ80_z80ctrl_ram.asm` (`ACIACNT .SET 2`, `ACIA1BASE .SET $0D` → CIO Unit 1 under `INTMODE = 0`; `z8cser.asm` `UART1` shifts automatically to CIO Unit 2)
- `test/cpnet_mock_test.c` (full framed byte-stream round-trips, RTS pause/resume, `NAK` recovery, Master Reset recovery)

**Details**:
- Implements DRI CP/NET serial framing (`ENQ`/`ACK`/`SOH` + 5B hdr + `HCS` → `ACK` → `STX` + `MSG` + `ETX` + `DCS` + `EOT` → `ACK`), calling `cpnet_dispatch(&pkt)` synchronously on valid `EOT`.
- Exposes 6850-compatible `cpnets` (`0x0D`) / `cpnetd` (`0x0E`) with Master Reset (`0x03`) and **polled operation under `INTMODE = 0`**: because the AVR holds the entire 261-byte `cpnet_msg_t` response in RAM and serves one byte only when the Z80 executes `IN A, ($0E)` on `/WAIT`, there is no external serial clock to overrun `ACIA_IN` and no need for IM 1 RX interrupts or RTS-gated IRQs. (RTS gating is still respected cleanly if enabled later under Phase 5.)

#### Stage 3D (Optional Fast Path) — DMA CP/NET Transport (`Port 0x0C`) & Custom `CPN12Z8C.LBR` SNIOS

- Add ~40-line `cpnet_dma` adapter on port `0x0C` sharing `cpnet_dispatch()` + ~100-line custom DMA `snios.asm` (`RomWBW/Source/CPNET/z80ctrl/` → `CPN12Z8C.LBR`) transferring packets in 2 DMA bursts instead of ~170+ serial IORQ traps per record.
- Optional diskless CP/NOS boot (`CPNBOOT`) test from server drive `A:`.

**Phase 3 Milestone**: Stock `CPN12SER.LBR` (CP/M 2.2/ZSDOS: `CPNETLDR`, `NETWORK K:=A:[0]`, `DIR`, `STAT`, `PIP`, `ZDE`, `NETDOWN`) and `CPN3SER.LBR` (CP/M 3: `NDOS3`, `NETWORK K:=A:[0]`, `DIR [FULL]`, `SHOW`, `RDATE`, `RSXRM`) work reliably alongside local `.img` drives and both physical UARTs.

---

### Phase 4: SIMH / Altair `.dsk` Disk Support

**Goal**: Mount 137-byte SIMH/Altair `.dsk` images directly through the fast `hdisk` DMA interface (`0x07`), reusing `diskimg.c`'s raw-137B layer with zero changes to `hdisk.c` or `z8cdsk.asm`.

#### Stage 4A — `z80ctrl` `diskimg.c` 137-Byte `.dsk` Translation Codec

**Files (`z80ctrl`)**:
- `lib/emulation/diskimg.h`, `lib/emulation/diskimg.c`
- `lib/emulation/hdisk.c` (recognize optional `simh` / `altair` / `hd` / `ro` format overrides in `/ROMWBW/DISKS.CFG`)
- `test/hdisk_mock_test.c` (expand with SIMH/Altair `.dsk` codec & cross-interface flush tests)

**Changes**:
1. **Format auto-detection in `diskimg_mount()`**:
   - `size == 254*32*137` (`1,113,536` B), or `(size % 4384 == 0 && size > 77*4384)`, or header `0xE5,0xE5,0xE5` → `DISKIMG_SIMH_137`, `MID_SIMH1M` (`11`), `dev_attr = $00`, `spt = 16`, `blocks = tracks*32/4` (`2032`).
   - `size == 77*32*137` (`337,568` B) → probe track 6 sector 0 (`offset = 6*4384`): if `b[0]==0x86 && b[135]==0xFF` → `DISKIMG_ALTAIR_137`, else `DISKIMG_SIMH_137`; `MID_ALT315` (`12`), `dev_attr = $00`, `spt = 16`, `blocks = 616`.
2. **4 × 128B ↔ 512B block translation in `diskimg_read_block()` / `diskimg_write_block()`** (built on `diskimg_read_raw137` / `diskimg_write_raw137`):
   - Maps `lsec = lba * 4 + i` → `track = lsec >> 5`, `sec_in_trk = lsec & 31`.
   - **Skew**: tracks `< 6` unskewed; tracks `>= 6` apply SIMH 17:1 skew (`phys_sec = (sec_in_trk * 17) & 31`, matching `libdsk:type simh` / `cpmtools -f simh`). *(Verify exact 32-byte `PROGMEM` skew table if targeting real DeRamp/Burcon 77-track images.)*
   - **Framing (`DISKIMG_SIMH_137` or `track < 6`)**: payload at `raw137[3..130]`; on write, populate header `0..2`, stop `0xFF`, and checksum (verify exact bytes `0..2` and `131..136` against a real SIMH `cpm2.dsk` image before finalizing so RomWBW writes stay 100% compatible with SIMH `altairz80` and `z80ctrl`'s `boot`).
   - **Framing (`DISKIMG_ALTAIR_137`, `track >= 6`)**: payload at `raw137[7..134]`; on write, populate `raw137[0] = track | 0x80`, `raw137[1] = phys_sec`, `raw137[4] = sum8(2..3, 5..134)`, `raw137[135] = 0xFF`, `raw137[136] = 0x00`.

#### Stage 4B — RomWBW `MID_SIMH1M` & `MID_ALT315` DPBs

**Files (`RomWBW/`)**:
- `Source/HBIOS/hbios.inc` (`MID_SIMH1M .EQU 11`, `MID_ALT315 .EQU 12`)
- `Source/CBIOS/cbios.asm` (`DPBMAP` entries 11 & 12):
  - `DPB_SIMH1M`: `.DW CKS_HD, ALS_HD`, `.DB 16` → `SPT=64, BSH=4, BLM=15, EXM=0, DSM=495, DRM=255, AL0=$F0, AL1=$00, CKS=0, OFF=3` (`3 × 64 = 192` reserved sectors = `6 × 32` SIMH boot tracks).
  - `DPB_ALT315`: `.DW CKS_HD, ALS_HD`, `.DB 16` → `SPT=64, BSH=4, BLM=15, EXM=1, DSM=141, DRM=63, AL0=$80, AL1=$00, CKS=0, OFF=3`.
- `Source/CPM3/diskio.z80` & `Source/CPM3/biosldr.z80` (`dpb$simh1m` & `dpb$alt315` after `dpb$hdnew`, with `cks = 8000h, psh = 2, phm = 3`).
- *(Optional)* `Source/BPBIOS/dpb-ww.lib` (keep in sync if BPBIOS/ZPM3 is built).

**Phase 4 Milestone**: Mount SIMH `cpm2.dsk` via CLI `mount` or `DISKS.CFG`, read/write files natively under RomWBW CP/M 2.2 / ZSDOS / CP/M 3, and verify the modified `.dsk` still boots via standalone `boot cpm2.dsk` (88-DISK) and passes `cpmtools -f simh -T simh`.

---

### Phase 5: Hardware `/INT`, `INTMODE = 1` & `SCTIM` Bring-Up (Optional Post-CP/NET)

**Goal**: Diagnose and fix the Phase 2 `INTMODE = 1` + `SCTIMENABLE = TRUE` startup hang on Rev 6, verify the previously untested Z80 `/INT` signal path in isolation, and enable 50 Hz `SCTIM` interrupts cleanly without paying SPI `/INT` overhead on every serial RX byte.

#### Architecture & Hang Analysis (Verified Against Codebase & Hardware Schematics)

1. **Why RomWBW Works Fine Without Interrupts (`INTMODE = 0`)**:
   - **Serial buffering is already interrupt-driven on the AVR**: `lib/avr/avr_uart.c` already buffers `UART0`/`UART1` RX in a 128-byte ISR FIFO (`UART_RX_BUFF 128`) and TX in a 64-byte ISR FIFO (`UART_TX_BUFF 64`). Polled Z80 drivers (`ACIA0`, `Z8CSER`, and Phase 3 `ACIA1` CP/NET) drain AVR buffers synchronously with zero byte loss.
   - **DMA devices are synchronous**: `Z8CDSK`, `Z8CSYS`, and `Z8CRTC` (plus optional Phase 3D DMA SNIOS) execute inside `BUSRQ`/`BUSACK` before Z80 execution resumes.
   - **Only 50 Hz `SCTIM` is deferred**: `SCTIM` (`hbios.asm` `HB_TICKS`/`HB_SECS`) is only needed for boot-menu timeouts (`BOOT_TIMEOUT >= 0`) and software expecting periodic 50 Hz interrupts (`BF_SYSGET_TIMER`), whereas calendar/filesystem timestamps come from `Z8CRTC` over DMA (`0x07`).

2. **Hardware `/INT` Cost & INTA/`/WAIT` Behavior (`z80ctrl_schematic_REV6.pdf`, `bus_rev56.h`, `bus_rev34.h`, `mcp23s17.c`, `avr_spi.c`, `io.c`, `z80.c`)**:
   - **MCP23S17 SPI overhead**: On Classic boards, `/INT` is emulated open-drain on `U4` (`MCP23S17` `GPA2` on Rev 5/6, `GPB3` on Rev 3/4) behind 5 MHz SPI (`20 MHz / 4`, `SPI_FAST`). Each `iox0_write()` sends 3 SPI bytes (~6–8 µs including CS/call overhead). Current `z80_sync_irq()` in `lib/bus/z80.c:112-124` calls both `CTRLX_CLEAR(INTERRUPT)` and `INT_OUTPUT` on assertion plus `INT_INPUT` on deassertion (**9 SPI bytes / ~18–24 µs per IRQ cycle**). Moving `CTRLX_CLEAR(INTERRUPT)` to a one-time init in `z80_run()` halves assertion to 1 SPI transaction (**3 bytes**).
   - **Why serial RX IRQs should remain disabled on Classic `z80ctrl`**: Enabling `INTMODE = 1` in RomWBW makes stock `acia.asm` switch `ACIA_IST`/`ACIA_IN` strictly to an interrupt-filled 32-byte ring buffer (`ACIA_BUFSZ = 32`), forcing every incoming serial byte through SPI `/INT` assert → Z80 INTA trap → `HBX_INT` bank switch → `IN ($80)`/`IN ($81)` `/WAIT` traps → SPI `/INT` deassert → `RETI`. At 50 Hz (`SCTIM`), that SPI + INTA cost is ~50×/sec (~0.1% AVR/Z80 time, negligible); at 115200 baud serial bursts, it adds heavy SPI/trap churn solely to copy from AVR's 128 B FIFO into HBIOS's 32 B FIFO.
   - **`/M1`-ungated `/WAIT` during Z80 INTA cycles**: When the Z80 acknowledges `/INT`, it asserts `/M1 = 0` and `/IORQ = 0` with `/RD = 1` and `/WR = 1`, placing the **current `PC`** (not a port number) on `A15:A0`.
     - On Rev 5/6 (`z80ctrl_schematic_REV6.pdf`), `U1B` (`74HCT139`) decodes `A7:A6` + `/IORQ` through `J4` (`IOADDR`) into `U3B`/`U3C`/`D3` without gating `/M1`; on Rev 3/4 (`bus_rev34.h`), `GET_WAIT` traps every `/IORQ` directly; on `z80ctrl NG` (`hardware/nextgen/LUTS.md`), CCL `LUT 5` intentionally encodes `M1=0, WR=1, IOWAIT=0` (`INTACK`) to assert `/WAIT`.
     - Inside `iorq_dispatch()` (`lib/bus/io.c:287-333`), both `!GET_RD` and `!GET_WR` are false during INTA, so AVR leaves `DATA` Hi-Z (`INPUT`) and releases `/WAIT` via `BUSRQ_LO` (`U3C` pin 9 → immediately clears `/WAIT`), waits for `BUSACK`, and releases `BUSRQ_HI`. Under `IM 1`, the Z80 ignores the data bus during INTA and vectors to `$0038`, so `iorq_dispatch()` needs no data-driving changes unless `IM 0`/`IM 2` vector injection is ever desired. (Note: `z80_debug()` in `z80.c:210` only checks `!GET_RD || !GET_WR` falling edges, so INTA cycles are skipped when single-stepping unless `/IORQ` or `M1` is checked.)

3. **Unresolved Clue from Phase 2: Why the `INTMODE = 1` + `SCTIMENABLE = TRUE` Test Hung with Zero Output**:
   - In `RomWBW/Source/HBIOS/hbios.asm:3261-3370`, `PRTX(STR_BANNER)` runs **109 lines before `HB_EI` (`line 3370`)** and long before `SCTIM_INIT` (`line 3758`, where `SCTIM` enables IRQs on port `$0F`). Changing *only* `INTMODE = 0` and `SCTIMENABLE = FALSE` (same AVR firmware, same `Z8CSYS`/`Z8CRTC`/`Z8CSER`/`Z8CDSK` code) switched a zero-output hang into a clean boot (`"it worked"`).
   - That narrows the pre-banner hang down to code gated by `INTMODE == 1` or `SCTIMENABLE == TRUE` executing before `PRTX(STR_BANNER)` completes:
     - **`SCTIM_PREINIT` → `SCTIM_DETECT` (`sctim.asm:60-73, 134-150`)**: Writes `0x00` to `$0F` and polls `IN A, ($0F)` waiting up to `53,036` iterations for bits `1:0` to increment (`20` ms at 50 Hz if `Timer0`/`mmc_disk_timerproc` is ticking; ~0.5 s fallback if not).
     - **`ACIA_PREINIT` / `HB_CHRES` enabling `RIE` (`0x96`) while `DI` (`acia.asm:548-566`)**: Any leftover byte in AVR `RxFifo[0]` (e.g., trailing `\n` after `\r`, noise, or keypress) immediately triggers `sio0_irq_pending() = 1` and pulls `U4` `GPA2` (`/INT`) low via `iox0` during `PREINIT`, before `HB_EI`.
     - **NMOS vs. CMOS Z80 `LD A,I` (`hbios.asm:271-303`, `cfg_RCZ80.asm:55`)**: `Z8C_DMA_EXEC` and `HBX_BNKCPY` use `HB_PUSHINT`/`HB_POPINT` (`LD A,I`), which assumes a CMOS Z80 when `NMOSCPU = FALSE` (while `DI`, `IFF2=0` so `PO` still holds pre-`HB_EI`, but after `HB_EI` an NMOS Z80 can corrupt interrupt state if `/INT` hits during `LD A,I`).
     - **First-ever hardware exercise of `U4 GPA2` `/INT` + INTA `/WAIT` on Rev 6**: Once `HB_EI` executes (or if any code path entered `$0038`), `z80ctrl`'s `/INT` line and INTA `BUSRQ`/`WAIT` timing had never previously been tested on physical Rev 6 hardware.

#### Stage 5A — AVR Optimization & Standalone Z80 IM 1 + `SCTIM` Hardware Test (No RomWBW)

**Files (`z80ctrl`)**:
- `lib/bus/z80.c`:
  - Call `CTRLX_CLEAR(INTERRUPT)` once in `z80_run()` initialization before enabling `irq_sync_function`, reducing `z80_sync_irq()` assertion from 2 SPI transactions (6 B) to 1 SPI transaction (3 B, `INT_OUTPUT` only).
  - Verify `IOX_GPINTEN` (`halt_mask`) does not interact with `GPA2` toggling, and verify Rev 6 `/INT` pull-up & open-drain release (`INT_INPUT`) electrically.
- **Standalone Z80 verification snippet** (tiny `<32` B test loaded from `z80ctrl` CLI):
  - `IM 1`, `$0038` ISR increments a RAM counter and acknowledges `$0F` (`OUT ($0F), 0` + `OUT ($0F), $FF; EI; RETI`), main loop enables `$0F` (`OUT ($0F), $FF`), `EI`, `JR $`.
  - Exercise under both `watch io` and `run` on Rev 6 to confirm `/INT` assertion (~50 Hz), Z80 INTA `/WAIT` release via `iorq_dispatch()`, clean `$0038` vectoring, and clean `INT_INPUT` release on Halt/Reset.

#### Stage 5B — Bisect Pre-Banner Hang & Decouple Serial from `INTMODE = 1` in RomWBW

**Files (`z80ctrl` & `RomWBW/`)**:
- **Hardware bisect**:
  1. Test `INTMODE = 1` with `SCTIMENABLE = FALSE` first (plus Halt/step inspection via `z80ctrl`) to isolate whether the zero-output hang came from `SCTIM_PREINIT`/`SCTIM_DETECT` vs `ACIA` IM 1 / `HB_PUSHINT` / `/INT`.
  2. Verify installed Z80 silicon (CMOS vs NMOS; set `NMOSCPU .SET TRUE` if needed).
- **Decouple UARTs from IM 1 (`RomWBW/Source/HBIOS/z8cser.asm`, `Config/RCZ80_z80ctrl*.asm`) & `z80.c`**:
  - Extend `z8cser.asm` with a multi-unit `DDB` table (`Z8CSERCNT`, modeled on `sser.asm`/`acia.asm`) so `Z8CSER0` owns console `UART0` (`$80/$81`) and `Z8CSER1` owns `UART1` (`$40/$41`), both **polled** under `INTMODE = 1` (also adding dynamic `MODE` baud rate on console `UART0`). *(Note: stock `acia.asm` forces IM 1 RX interrupts on all `ACIA` instances when `INTMODE = 1`, so replacing `ACIA` with polled `Z8CSER` on UART0/1—and either using polled DMA SNIOS from Stage 3D, a third polled `Z8CSER` unit, or RTS-gated `cpnet_irq_pending()` for `ACIA1`—avoids physical UART SPI interrupt storms cleanly.)*
  - Drop `sio0_irq_pending()` from `z80_sync_irq()` so `UART0` RX causes zero SPI traffic (`sctim_irq_pending()` only for 50 Hz ticks).
  - Re-enable `INTMODE .SET 1` and `SCTIMENABLE .SET TRUE` in `RCZ80_z80ctrl.asm` and `RCZ80_z80ctrl_ram.asm`, verify `SCTIM` 50 Hz ticks (`TIMER`, `BOOT_TIMEOUT` countdowns, `SYS_GETTIMER`) and zero missed console characters, and check `z80ctrl NG` (`AVR128DB64` + `LUTS.md` `INTACK`) compatibility when targeting NG hardware.

**Phase 5 Milestone**: Standalone IM 1 test confirms 50 Hz `/INT` + INTA `/WAIT` handling on Rev 6 hardware; RomWBW boots cleanly with `INTMODE = 1`, `SCTIM` (`TIMER` / `BOOT_TIMEOUT` countdowns), and polled `Z8CSER` without serial drops or SPI interrupt storms.

---

### Phase 6: Cleanup & Codebase Review

**Goal**: Remove the superseded `filedma` interface, reclaim Flash/SRAM/port space, and audit the whole firmware + RomWBW patch set for remaining cleanup opportunities.

#### Stage 6A — Remove the Unused `filedma` Interface

**Files (`z80ctrl`)**:
- **Delete**: `lib/emulation/filedma.c`, `lib/emulation/filedma.h`, `test/filedma_mock_test.c`.
- **Update**:
  - `lib/bus/io_devices.h`, `lib/bus/io.c`: remove `Z80CTRL_FATFS_DMA` (`"fatfs"`, port `0x0B`) and `#include "filedma.h"` (frees port `0x0B`).
  - `src/cli.c`: remove `#include "filedma.h"` and `file_dma_save_cli()` call in `cli_runprg` (`.prg` loading/execution stays intact without saving a FatFs DMA CLI buffer).
  - `test/cli_mock_test.c`, `test/io_mock_test.c`, `test/memory_transfer_mock_test.c`, `test/run_host_tests.py`: remove `filedma` stubs/build entries.
- **Reclaimed resources**: ~2.5–3 KiB Flash, ~150+ B static SRAM (`cli_buf[128]` + `dma_state` + pattern buffer), and Z80 port `0x0B`.

#### Stage 6B — Codebase Review & Optional Post-Cleanup Optimizations

1. **Dead-code & duplication audit across `z80ctrl`**:
   - Inspect `lib/util/ffwrap.{c,h}` for any helpers that had `filedma.c` as their sole caller.
   - Check for duplicated utilities across `lib/emulation/` (e.g., BCD conversion vs. `lib/peripherals/rtc_bcd.h`, `bdos_names[]` PROGMEM table shared between `bdos.c` and `cpnet.c`, unused legacy constants like `DPBSIZE`/`SKEWSIZE` from old `disk.c`, shared `dma_mailbox_command` usage).
   - Verify consistent `-Wall` cleanliness, `PROGMEM` string placement, and `ATmega1284P` + `AVR128DB64` build checks.
2. **Evaluate now-unblocked `FF_USE_FASTSEEK 1` in `diskimg.c`**:
   - With `filedma.c` removed, no Z80 guest code depends on FatFs's `FIL` binary layout; benchmark backward seeks on large multi-slice `.img` files and enable `FF_USE_FASTSEEK 1` with compact AVR-owned `cltbl[]` buffers inside `diskimg.c` if profiling shows a meaningful speedup.
3. **Final verification & documentation pass**:
   - Run full `python3 test/run_host_tests.py` and `pio run -e rev6`, recording final Flash/SRAM footprints in `test/README` / `README.md`.
   - Review `git diff` inside `RomWBW/` to ensure changes are minimal, idiomatic, and cleanly exportable as a standalone RomWBW patch/PR.

---

## 5. Verification Checklist

| Phase / Stage | Automated Host Tests (`run_host_tests.py`) | Target / Build Checks | Hardware Smoke Tests (`z80ctrl` Rev 6) |
| --- | --- | --- | --- |
| **0** | Baseline suite passes | `pio run -e rev6`; `make -C RomWBW/Tools` | — |
| **1A** | `sio_mock_test` (reset/TDRE) + `hdisk_mock_test` (512B HD/FD + `DISKS.CFG`) + unchanged `disk_mock_test` | `pio run -e rev6` (0 warnings) | Existing `mount`/`boot` + monitor console |
| **1B** | — | `RCZ80_z80ctrl` & `RCZ80_z80ctrl_ram` build (`z8cdsk` + `CBIOS` + `DEVLIST`) | Boot RomWBW banner (`INTMODE=0`), boot CP/M 2.2/ZSDOS/CP/M 3 from `.img`, read/write + reset persistence |
| **2A** | `z8csys_mock_test` + `hdisk_mock_test` (`0x10..0x23`) + `sio_mock_test` (RTS/RXIE) + `io_mock_test` (`sctim`) | `pio run -e rev6` | Existing `date`, `clkdiv`, `baud` CLI |
| **2B** | — | Full RomWBW build (`INTMODE=0`, `z8crtc`, `z8cser`, `CPUKHZ`/`CPUSPD`) | Calibrated MHz, polled `ACIA0`, `RTC`/`DATE` + persistent `NVSW` boot config, `UART1` `MODE` baud, `CPUSPD`, optional `TMS`/`SN` |
| **3A/3B** | `bdos_mock_test` (unchanged) + `cpnet_mock_test` (all CP/NET 1.2/3.0 fns) | `pio run -e rev6`, verify SRAM <4.5 KiB | Existing `cli_runcom` (`bdos.bin`) + `netmount`/`netunmount` CLI |
| **3C/3D** | `cpnet_mock_test` (DRI framing, polled/RTS behavior, NAK recovery, opt DMA) | `pio run -e rev6` + opt `CPN12Z8C.LBR` | Stock `CPN12SER.LBR` & `CPN3SER.LBR` (polled `ACIA1`): `DIR`, `STAT`/`SHOW`, `PIP`, `ZDE`, `RDATE`; verify files on host PC |
| **4A/4B** | `hdisk_mock_test` (137B SIMH & Altair `.dsk` skew/framing/flush) | Full RomWBW build (`MID_SIMH1M`/`MID_ALT315` in `CBIOS` & `CPM3`) | Mount & read/write SIMH `cpm2.dsk` in RomWBW; verify modified `.dsk` boots via `boot` & passes `cpmtools -f simh -T simh` |
| **5A/5B** | `io_mock_test` (`z80_sync_irq`/single-SPI toggle + `sctim`) | `pio run -e rev6` + `INTMODE=1` ROM (`sctim` + multi-port polled `z8cser`) | Standalone IM 1 test (50 Hz `/INT` + INTA `/WAIT`), pre-banner bisect, `SCTIM` countdowns & `SYS_GETTIMER` without serial IRQ storms |
| **6A/6B** | Full test suite passes after `filedma` removal | `pio run -e rev6` + `AVR128DB64` checks; record final Flash/SRAM | Full end-to-end smoke test (`.prg`, `.com`, `boot .dsk`, RomWBW `.img`/`.dsk`/CP/NET/RTC/optional IM 1 `SCTIM`) |
