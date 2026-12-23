# RomWBW drivers, unified DMA and CP/NET

**Complete.** The port and Rev 6 acceptance run closed in `3228010`.
The [implementation record](#verification-record)
covers the final runs and skipped checks. The port map below predates
the [current DMA and byte-I/O interface](../../../../reference/control-interface.md).
The [RomWBW port guide](../../../romwbw-port.md#copy-between-local-and-mapped-drives)
follows a file copy through the shipped HBIOS and CP/NET drivers.

## 1. Goal & Scope

This plan covers the native **RomWBW** port for `z80ctrl` (CP/M 2.2, ZSDOS, and CP/M 3), unified port `0x07` DMA peripherals (`Z80CTRL_DMA`), and CP/NET FAT server support. Phases 0–9 are complete. Phase 10 was optional and phase 11 was deferred.

The [implementation plan](#4-implementation-plan) records the phases in order. The [verification checklist](#5-verification-checklist-at-handoff) includes the build sizes at each stage.

---

## 2. System Architecture & Port Map

```mermaid
flowchart TB
    subgraph Z80["Z80 Guest (RomWBW INTMODE=0 & Standalone .COM/.PRG)"]
        OS["CP/M 2.2 / ZSDOS / CP/M 3 / Standalone"]
        BDOS_STUB["guest/bdos.asm (0xFA00)<br/>8 KiB Blocks, A: + netmount B:-H:"]
        CPNET_CLI["RomWBW CP/NET Client<br/>CPN12Z8C (1.2) / CPN3Z8C (3.0)"]
        CBIOS["RomWBW CBIOS / CP/M 3 BIOS"]
        HBIOS["RomWBW HBIOS<br/>(MM_Z2 / MM_Z80CTRL, CPUKHZ / CPUSPD,<br/>SYS_GETTIMER / SYS_GETSECS)"]
        Z8CSER["z8cser.asm (polled CIO Units 0 and 1)<br/>Z8CSER0 @ 0x00/0x01, Z8CSER1 @ 0x02/0x03"]
        Z8CDSK["z8cdsk.asm (DIO)<br/>Port 0x07 (0x00-0x03)"]
        Z8CRTC["z8crtc.asm (RTC+NVRAM)<br/>Port 0x07 (0x20-0x23)"]
        Z8CFAT_Z["Native .PRG programs<br/>FatFs (0x30-0x41), GET_ARGS (0x13),<br/>NET_MOUNT/INFO (0x14-0x15)"]
        EXT_CARDS["Optional: tms.asm (0xBE)<br/>& sn.asm (0xFF)"]

        OS --> BDOS_STUB
        OS --> CPNET_CLI
        OS --> CBIOS
        OS -.-> Z8CFAT_Z
        CBIOS --> HBIOS
        HBIOS --> Z8CSER
        HBIOS --> Z8CDSK
        HBIOS --> Z8CRTC
        HBIOS -.-> EXT_CARDS
    end

    subgraph AVR["z80ctrl AVR Firmware (ATmega1284P / AVR128DB64)"]
        IORQ["iorq_dispatch() + z80_sync_irq()"]
        CHANNEL["channel.c (UART, ACIA, IOX, FatFs)"]
        ACIA["acia.c (UART0/UART1<br/>Reset, FIFO TDRE, RTS-Gated RX)"]
        Z8CDMA["dma.c (Port 0x07 Unified DMA)<br/>Disk, System, Timer, Channels, RTC/NVRAM, IOX,<br/>Net Mount, BDOS, CP/NET, FatFs"]
        Z8CFAT["fat.c (0x30-0x41)<br/>4 FIL + 2 DIR Handles"]
        BDOS_C["bdos.c (0x50)<br/>10-Byte Mailbox (A: + B:-H:)"]
        CPNET_C["cpnet.c (0x14-0x15, 0xC0-0xC1)<br/>CP/NET 1.2 & 3.0 Engine"]
        CPMFS["cpmfs.c + fcb.c<br/>Unified 8 KiB Block Engine"]
        DSK88["floppy.c (0x08-0x0A)<br/>Altair 88-DISK Controller"]
        DISKIMG["diskimg.c (Shared 8-Slot Table)<br/>Raw 512B + Raw 137B + Cluster Guard"]
        HW["AVR HW: UART0/1, PWM CLK,<br/>DS1302/DS1306 RTC, 100Hz Timer, IOX /INT"]
        FATFS["FatFs R0.15 (FF_FS_TINY=1)<br/>SD Card"]

        Z8CSER <--> IORQ
        Z8CDSK <--> IORQ
        Z8CRTC <--> IORQ
        Z8CFAT_Z <--> IORQ
        CPNET_CLI <--> IORQ
        BDOS_STUB <--> IORQ

        IORQ --> CHANNEL
        IORQ --> Z8CDMA
        IORQ --> DSK88

        CHANNEL --> ACIA
        CHANNEL --> HW
        CHANNEL --> Z8CFAT
        ACIA --> HW
        Z8CDMA --> CHANNEL
        Z8CDMA --> HW
        Z8CDMA --> DISKIMG
        Z8CDMA --> Z8CFAT
        Z8CDMA --> BDOS_C
        Z8CDMA --> CPNET_C
        BDOS_C --> CPMFS
        CPNET_C --> CPMFS
        DSK88 --> DISKIMG
        Z8CFAT --> FATFS
        CPMFS --> FATFS
        DISKIMG --> FATFS
    end
```

### Complete Conflict-Free Z80 I/O Port Map

| Port(s) | `z80ctrl` Device | Phase | RomWBW / Guest Role |
| --- | --- | --- | --- |
| `0x00–0x03` | Channels 0–1 | **Ph 7** | Ch 0 (`0x00–0x01` `UART0`), Ch 1 (`0x02–0x03` `UART1`) |
| `0x04–0x05` | `z8cctl2`/`z8cdat2` | **Ph 7** | Ch 2 (default `IOX` chip 1 MCP23S17). Ch 3 is unassigned by default. |
| **`0x07`** | `z80ctrl` (`Z80CTRL_DMA`, `dma.c`) | **Ph 1, 2, 4–8** | Unified DMA mailbox (`0x00–0x03` block disks, `0x04` floppy metadata, `0x10–0x13` Sys/Clock/Baud/Args, `0x14–0x15` CP/NET Mount/Info, `0x16–0x17` 50 Hz Timer, `0x18–0x19` Channel Cfg/Info, `0x20–0x23` RTC+NVRAM, `0x24–0x25` IOX R/W, `0x30–0x41` FatFs, `0x50` BDOS, `0xC0–0xC1` CP/NET DMA) |
| `0x08–0x0A` | `dskstat`/`dskctrl`/`dskdata` | Existing (**Ph 1** refactor) | Altair 88-DISK (`floppy.c`, backed by shared `diskimg.c`) |
| `0x0B` | *Free* | Freed in **Ph 4** | Legacy `filedma.c` (`Z80CTRL_FATFS_DMA`) removed, superseded by `z8cfat` on `0x07` |
| `0x0C` | *Free* | Freed in **Ph 6** | Legacy `bdos` (`Z80CTRL_BDOS_EMU`) removed; BDOS (`0x50`) & CP/NET DMA (`0xC0–0xC1`) moved to port `0x07` |
| `0x0D–0x0E` | *Free* | Freed in **Ph 3** | Temporary virtual ACIA1 removed once DMA CP/NET superseded serial |
| `0x0F` | *Free* | **Ph 2** → Freed **Ph 5** | Temporary SC737 50 Hz timer (`Z80CTRL_SCTIM`) removed once superseded by `0x16–0x17` on port `0x07` |
| `0x10–0x13` | Channel 0–1 aliases | **Ph 7** | SIMH/Altair 88-2SIO compatibility. Control ports `0x10` and `0x12` are read-only by default. |
| `0x40–0x41`, `0x80–0x81` | *Free* | Freed in **Ph 7** | Programs that need the legacy ACIA addresses can bind channels and map the ports explicitly. |
| `0x78–0x7C` | `wbwbank` | Existing (**Ph 1** `MM_Z80CTRL`) | 512K ROM/RAM (`MM_Z2`) or ROMless 512K RAM (`MM_Z80CTRL` @ `0x78`) |
| `0xA9–0xAA` | `msxcol`/`msxrow` | Existing | MSX keyboard (unused by RomWBW) |
| `0xBE–0xBF` | `tmsram`/`tmsreg` | Existing (**Ph 2** opt) | External `TMS9918A` video (optional `TMSMODE_COLECO` via stock `tms.asm`) |
| `0xFF` | `sn76489` | Existing (**Ph 2** opt) | External `SN76489` sound (optional `SNMODE_RC` via stock `sn.asm`) |

### Key Architectural Findings Verified Against Both Codebases

1. **RomWBW HBIOS handles banking and multi-sector I/O automatically (`Source/HBIOS/hbios.asm:4880-5145`)**:
   - Inside `z8cdsk.asm`'s single-sector callback, `HL` and the 12-byte `z8c_disk_mailbox_t` are always in the Z80's currently mapped 64 KiB address space, so unbanked `mem_read()`/`mem_write()` works identically on both `MM_Z2` and `MM_Z80CTRL`.
2. **Concrete gotchas caught during codebase audit & hardware bring-up**:
   - **6850 ACIA auto-detect (`acia.asm:629-643`)**: `ACIA_DETECT2` writes `$03` (Master Reset) and requires reading back `0x00`, then writes `$02` and requires `(status & 0x0E) == 0x02`.
   - **6850 ACIA `INTMODE=1` RTS flow control (`acia.asm:52-58, 224-261`)**. Under `INTMODE=1`, `acia.asm` uses a 32-byte RX ring buffer (`ACIA_BUFSZ=32`) and writes `ACIA_RTSOFF` (`%01000000`, bit 6) when half-full. Firmware `acia.c` gates RX-ready on RTS.
   - **Open-drain `/INT` SPI cost & `/WAIT` INTA interaction (`bus.h`, `mcp23s17.c`, `io.c`, `z80.c`)**: On Classic boards, `/INT` sits on MCP23S17 `U4` behind 5 MHz SPI (`3` bytes / ~6–8 µs per `iox0_write`), and Rev 6's `/WAIT` circuit is not gated with `/M1`, so Z80 INTA cycles also trap `iorq_dispatch()` when `A7:A6` hits a jumpered `J4` quadrant. Keeping `INTMODE = 0` with `sio0_irq_pending()` removed and port `0x07` `IRQ_EN = 0` by default yields zero SPI IRQ overhead.
   - **CHS floppy seek & LBA bit 31 (`hbios.asm:5271, 7677`)**. `Z8CDSK_SEEK` converts CHS `(cyl, head, sec)` to an LBA using the unit's `spt` (`9`/`15`/`18`, 2 heads) and sets bit 31 so `HB_DSKINCLBA` works for multi-sector floppy reads. `dma.c` forwards the LBA to `diskimg.c`, which masks bit 31 and checks the block count.
---

## 3. Working Rules & Compatibility Constraints

- Preserve the monitor commands and standalone `.COM` loading with `guest/bdos.bin`. Keep the Altair 88-DISK and serial aliases at their existing addresses. The default port map above defines the programmable channels and which legacy ACIA ports require explicit assignments.
- Keep `z80ctrl` firmware compiling cleanly with `-Wall -Werror=return-type -Werror=uninitialized -Werror=maybe-uninitialized -Werror=incompatible-pointer-types` for `ATmega1284P` (`rev6`) and passing `AVR128DB64` peripheral checks.
- Keep RomWBW modifications self-contained inside the gitignored `RomWBW/` tree following RomWBW's module, `DDB`, and cascading `Config/` conventions so they can be exported as a clean patch/PR.
- Every firmware subsystem must have host-side AddressSanitizer + UndefinedBehaviorSanitizer tests wired into `test/run_host_tests.py` compiling and executing production code directly.
- Do not modify bundled FatFs (`lib/fatfs/`) unless required; `FF_USE_FASTSEEK` stays `0`.

---

## 4. Implementation Plan

### Phase 0 `[Done]`: Build & Verification Baseline

- Built RomWBW's native Unix tools in `RomWBW/Tools/unix/` (`uz80as`, `zxcc`, `cpmtools`, `lzsa`, `compress`) via `make -C RomWBW/Tools`.
- Confirmed `srec_cat` availability (`srecord` package) and verified unmodified `RCZ80_std` builds alongside baseline `z80ctrl` host tests and `rev6` build (`72,432` B Flash / `3,084` B RAM).

---

### Phase 1 `[Done]`: Bare Minimum to Boot RomWBW

- **UART FIFO & ACIA detection (`lib/avr/avr_uart.{h,c}`, `lib/emulation/sio.{h,c}`, `lib/bus/io_devices.h`)**: Split `UART_BUFF` into `UART_RX_BUFF 128` + `UART_TX_BUFF 64`, added `uart_txfree()`, tracked per-port `ctrl` (`sio0_control`/`sio1_control`) with Master Reset returning `0x00` and `TDRE=1` whenever `uart_txfree() > 0`.
- **Shared disk image layer (`lib/emulation/diskimg.{h,c}`, `lib/emulation/disk.{h,c}`)**: Extracted the 8-slot `FIL` table (`DISKIMG_NUM_DRIVES = 8`), added raw 512-byte HD/FD geometry detection (`MID_HD`, `MID_FD*`) and block R/W with `f_sync`, preserved raw 137-byte passthrough for `disk.c`, and added cross-interface dirty-cache flushing.
- **Block-disk DMA on port `0x07` + `romwbw` CLI (`src/cpm.c`, `src/cli_commands.h`)**: Added `Z8C_DMA_MAGIC = 0x5A`, `Z8C_CMD_DISK_INIT/INFO/READ/WRITE` (`0x00–0x03`, 12-byte `z8c_disk_mailbox_t`), `/ROMWBW/DISKS.CFG` + `HD0..HD3.IMG` fallback, and `romwbw [filename]`.
- **RomWBW port (`RomWBW/`)**: Added `MM_Z80CTRL` (`13`), `DIODEV_Z8CDSK` (`$13`), `z8cdsk.asm`, `DEVTBL`/`DEVLIST` entries, and `Config/RCZ80_z80ctrl.asm` (`MM_Z2`) + `Config/RCZ80_z80ctrl_ram.asm` (`MM_Z80CTRL`). Verified booting CP/M 2.2, ZSDOS, and CP/M 3 on Rev 6 hardware.

---

### Phase 2 `[Done]`: Additional Hardware Support (`INTMODE = 0` Baseline)

- **RTC NVRAM & system DMA (`lib/peripherals/rtc*.c`, `lib/emulation/z8cdma.c`)**: Added `rtc_nvram_size()`/`read()`/`write()` (`31` B on DS1302, `96` B on DS1306) and port `0x07` commands `Z8C_CMD_SYS_INFO` (`0x10`), `Z8C_CMD_SYS_SET_CLKDIV` (`0x11`), `Z8C_CMD_SYS_SET_BAUD` (`0x12`), `Z8C_CMD_RTC_GET_TIME`/`SET_TIME` (`0x20–0x21`), and `Z8C_CMD_RTC_NVRAM_READ`/`WRITE` (`0x22–0x23`).
- **Open-drain `/INT` & RTS gating (`lib/bus/z80.c`, `lib/emulation/sio.c`)**: Added `z80_sync_irq()` (`irq_sync_function`) and ACIA `ACIA_RTSOFF` gating.
- **RomWBW drivers (`RomWBW/Source/HBIOS/`)**: Added shared atomic `Z8C_DMA_EXEC`, `CB_CPUKHZ`/`SYS_GETCPUSPD`/`SYS_SETCPUSPD`, `z8crtc.asm` (`DATE` + `NVSW`), `z8cser.asm` (`UART1` `$40/$41` + `BF_CIOINIT` baud), and optional `TMSENABLE`/`SNENABLE` toggles while keeping `INTMODE = 0`. Verified on Rev 6 hardware.

---

### Phase 3 `[Done]`: CP/NET 1.2 & 3.0 Support

- **Shared CP/M-on-FatFs engine (`lib/emulation/cpmfs.{h,c}`, `lib/emulation/fcb.{h,c}`)**: Extracted FatFs file/search operations from `bdos.c`, added mounted-disk-image cluster safety checks (`diskimg_is_cluster_mounted` / `diskimg_probe_cluster`), and added CP/M 3 helpers (`F_TRUNC` 99, `DRV_SPACE` 46, `F_FLUSH` 48, `F_TIMEDATE` 102).
- **CP/NET 1.2 & 3.0 server (`lib/emulation/cpnet.{h,c}`, `src/cpm.c`)**: Implemented 261-byte `cpnet_msg_t` half-duplex `cpnet_dispatch()` (`0xFF` `NTWKIN`, `0xFE` `NTWKDN`, `64–65`, `70–71`, `13–48`, `98–106`) and CLI `netmount`/`netunmount`/`netdbg`.
- **DMA CP/NET transport (`RomWBW/Source/CPNET/z80ctrl/`)**: Replaced the temporary virtual `ACIA1` serial transport (`0x0D`/`0x0E`, freed) with pure-8080 DMA `snios.asm` (`CPN12Z8C.LBR`) and `mkndos3.py`-grafted `ndos3.com` (`CPN3Z8C.LBR`) using `CPNET_DMA_SEND` (`0xC0`) / `CPNET_DMA_RECV` (`0xC1`). Verified on Rev 6 under both CP/M 2.2 and CP/M 3.

---

### Phase 4 `[Done]` *(formerly Phase 5)*: Cleanup, Consolidation & Native `z8cfat` on Port `0x07`

- **Removed legacy `filedma` (`port 0x0B`)**: Deleted `lib/emulation/filedma.{c,h}` and `test/filedma_mock_test.c`, freeing port `0x0B` and `clibuf[256]`.
- **Added unified port `0x07` extensions**:
  - `Z8C_CMD_SYS_GET_ARGS` (`0x13`, `z8c_args_mailbox_t`): serializes `.prg` `argc`/`argv[]` directly from live `cli_runprg()` stack pointers (`3` B SRAM).
  - `Z8C_CMD_NET_MOUNT` (`0x14`) & `Z8C_CMD_NET_INFO` (`0x15`, `z8c_net_mailbox_t`): guest mount/unmount/query for `A:`–`H:` with `.` and `..` relative paths.
  - `lib/emulation/z8cfat.{h,c}` (`0x30–0x41`): handle-based native FatFs + directory DMA (`OPEN`, `CLOSE`, `READ`, `WRITE`, `SEEK`, `TRUNC`, `SYNC`, `STAT`, `OPENDIR`, `READDIR`, `CLOSEDIR`, `MKDIR`, `UNLINK`, `RENAME`, `CHDIR`, `GETCWD`, `CHMOD`, `GETFREE`) over 12-byte `z8c_fat_mailbox_t` and 22-byte `z8c_fat_stat_t` (`4` `FIL` + `2` `DIR` handles, auto-closed on `z80_run()` exit, with `diskimg_probe_cluster()` write guards).
- **Consolidated emulation modules**: Merged `hdisk` + `z8csys` into `z8cdma.{c,h}`, moved `DISKS.CFG` + `diskimg_probe_cluster()` into `diskimg.{c,h}`, shared `mem_stream_*` / `mem_read_cstr` / `mem_write_cstr` in `memstream.{c,h}`, and moved static tables into `PROGMEM` (`85,134` B Flash / `3,773` B RAM).

---

### Phase 5 `[Done]` *(formerly Stage 6A)*: Unified Port `0x07` 50 Hz System Timer

- **Replaced `sctim` (`port 0x0F`) with `0x16–0x17` on port `0x07`**:
  ```c
  typedef struct __attribute__((packed)) {
      uint8_t  status;    /* +0: out: Z8C_ST_* */
      uint8_t  flags;     /* +1: bit 0=IRQ_EN, bit 1=IRQ_PENDING(out)/IRQ_ACK(in),
                                 bit 2=SET_TICKS(in), bit 3=SET_SECS(in) */
      uint8_t  tickfreq;  /* +2: out: 50 (Hz) */
      uint8_t  subtick;   /* +3: out: 0..49 ticks within current second */
      uint32_t ticks;     /* +4..7: 32-bit 50 Hz tick counter */
      uint32_t secs;      /* +8..11: 32-bit seconds counter */
  } z8c_timer_mailbox_t;
  ```
- Wired `mmc_set_timer_hook(z8c_timer_tick_100hz)` in `src/z80ctrl.c`, removed `sio0_irq_pending()` (`sio.{h,c}`) and `Z80CTRL_SCTIM` (`io_devices.h`/`io.c`), and kept `/INT` zero-overhead while `IRQ_EN == 0`.
- Updated `RomWBW/Source/HBIOS/hbios.asm` (`INTMODE == 0`) to delegate `SYS_GETTIMER`/`SYS_GETSECS`/`SYS_SETTIMER`/`SYS_SETSECS` to port `0x07` and removed `SCTIMENABLE`/`SCTIMIO` from `Config/RCZ80_z80ctrl*.asm` (`85,250` B Flash / `3,780` B RAM).

---

### Phase 6 `[Done]`: Unified Port `0x07` BDOS + CP/NET Consolidation

- **Single DMA port (`0x07` only; port `0x0C` freed)**:
  - Removed `Z80CTRL_BDOS_EMU` (`"bdos"`) from `io_devices.h` and `0x0C` from `default_ports[]` in `io.c`.
  - Moved `CPNET_DMA_SEND` (`0xC0`) and `CPNET_DMA_RECV` (`0xC1`) into `z8cdma_execute()` (`z8cdma.c`), updated `RomWBW/Source/CPNET/z80ctrl/snios.asm` (`dmaprt = 07h`, `dmamag = 5ah`), and rebuilt `CPN12Z8C.LBR`, `CPN3Z8C.LBR`, and `RomWBW/Binary/hd1k_{cpm22,cpm3,z3plus,combo}.img`.
- **Compact 10-byte BDOS mailbox & unified 8 KiB `cpmfs` (`bdos.{h,c}`, `cpmfs.{h,c}`, `fcb.h`, `z80.c`)**:
  - Replaced `bdos_dma_reset`/`bdos_dma_command`/static mailbox state with `Z8C_CMD_BDOS` (`0x50`) and stack-allocated `z8c_bdos_mailbox_t` (`func`, `rodsk`, `de`, `dma`, `ret`, `curdrv`, `usernum`) + `cpmfs_close_all()` on `z80_run()` exit.
  - Removed `cpmfs_geom_t` (`2k`/`4k`/`8k`) and 2 KiB macros in `fcb.h`; unified `cpmfs.c` on compile-time 8 KiB blocks (`CPMFS_BLOCK_SIZE = 8192`, `CPMFS_TOTAL_BLOCKS = 1024`, `CPMFS_DIR_BLOCKS = 4`, `CPMFS_ALV_BYTES = 128`).
  - Added multi-drive support (`A:` = `"."` + `netmount`ed `B:`–`H:` via `cpnet_get_drive()`), `DRV_SET`, `DRV_LOGINVEC`, `DRV_ROVEC`, per-drive `DRV_ALLOCVEC`, and guest pointer wraparound checks.
- **Guest stub & footprint (`examples/bdos.asm`, `examples/bdos.bin`)**:
  - Updated `examples/bdos.asm` (`base = 0FA00h`, re-framed port `0x07` per call, 8 KiB `dpblk`, uninitialized trailing 128-byte `alvec:`, portable `ds` alignment) and assembled `examples/bdos.bin` (`1,217` B, down from `1,735` B) via SLR `Z80ASM.COM` under `zxcc`.
  - **Verified**: `python3 test/run_host_tests.py` passed (`bdos`, `cpmfs`, `z8cdma`, `io`, `cli`, `cpnet`, etc.); `pio run -d firmware -e rev6` built with 0 warnings at **`85,194` B Flash (`65.0%`) / `3,697` B RAM (`22.6%`)**; hardware-verified on Rev 6 (`assign`, `ls.com`, `stat`, `pip`, `mbasic`, `netmount b /romwbw`, `CPN12Z8C.LBR`, `CPN3Z8C.LBR`).

---

### Phase 7 `[Done]`: Programmable Byte-I/O Channels & Legacy Port Consolidation

**Goal**: Consolidate `Z80CTRL_DEV`/`REG`/`LO`/`HI` (`0x00–0x03`) and `EMU_ACIA0`/`EMU_ACIA1` (`0x40–0x41`, `0x80–0x81`) into **4 programmable Control/Data byte channels** inside Quadrant 0 (`0x00–0x05`) configurable both via monitor `assign` and port `0x07` DMA, freeing Quadrants 1 & 2 on Rev 6 (`0x78` `wbwbank` and `TMS9918A` run without AVR `/WAIT` stalls) while keeping SIMH/Altair `0x10–0x13` compatibility.

1. **Channel Engine (`N = 4` channels, `lib/emulation/channel.{h,c}` + `dma.c` + `io_devices.h` / `io.c`)**:
   - Replace `Z80CTRL_DEV`/`REG`/`LO`/`HI` and `EMU_ACIA0_*`/`EMU_ACIA1_*` in `io_devices.h` with 4 Control/Data device pairs: `z8cctl0`/`z8cdat0` .. `z8cctl3`/`z8cdat3`.
   - **Default Quadrant 0 port map**:
     - `0x00–0x01` RW: Ch 0 (`z8cctl0`/`z8cdat0`) → `Z8C_CHAN_UART` unit `0` (`UART0` console)
     - `0x02–0x03` RW: Ch 1 (`z8cctl1`/`z8cdat1`) → `Z8C_CHAN_UART` unit `1` (`UART1` aux)
     - `0x04–0x05` RW: Ch 2 (`z8cctl2`/`z8cdat2`) → `Z8C_CHAN_IOX` unit `1` (`MCP23S17` chip 1)
     - `0x10` R / `0x11` RW: Ch 0 (`z8cctl0`/`z8cdat0`, SIMH/Altair 88-2SIO 0 alias)
     - `0x12` R / `0x13` RW: Ch 1 (`z8cctl1`/`z8cdat1`, SIMH/Altair 88-2SIO 1 alias)
     - Ch 3 (`z8cctl3`/`z8cdat3`): `Z8C_CHAN_NONE` (unassigned by default; assignable via `assign` or `Z8C_CMD_CHAN_CFG`).
     - Ports `0x40–0x41` and `0x80–0x81` removed from `default_ports[]` (Quadrants 1 & 2 free; stock RC2014 ACIA software can opt in via `CHANNEL_ACIA` + `assign`).
   - **Supported channel types (`type`)**:
     - `Z8C_CHAN_NONE (0)`: `IN` returns `0xFF`, `OUT` ignored.
     - `Z8C_CHAN_UART (1)`: `unit = 0..1` (backed by `sio.c`, preserving `attach` file redirection). `IN CTRL` reports `bit 0` = RX ready, `bit 1` = TX FIFO space, `bit 2` = TX idle (`uart_txfree` full/empty); `OUT CTRL` reserved/RX flush; `IN/OUT DATA` reads/writes 1 byte.
     - `CHANNEL_ACIA (2)`: `unit = 0..1` (6850 ACIA / 88-2SIO mode via `acia.c`). `IN CTRL` returns `acia_status(unit)` (Master Reset `0x03` → `0x00`, `TDRE`, `RDRF`, `IRQ`); `OUT CTRL` calls `acia_control(unit, val)` (including `ACIA_RTSOFF` gating); `IN/OUT DATA` reads/writes 1 byte.
     - `Z8C_CHAN_IOX (3)`: `unit = 1..7` (MCP23S17 chip address). `OUT CTRL` selects register `reg`; `IN CTRL` returns `reg`; `IN/OUT DATA` calls `iox_read(unit, reg)` / `iox_write(unit, reg, val)`.
     - `Z8C_CHAN_FAT (4)`: `unit = 0..3` (open `z8cfat` file handle). `IN CTRL` reports `bit 0` = not-EOF/readable, `bit 1` = writable, `bit 7` = error; `IN/OUT DATA` reads/writes 1 byte through the open `FIL` handle.
   - **Port `0x07` DMA commands**:
     - `Z8C_CMD_CHAN_CFG (0x18)` & `Z8C_CMD_CHAN_INFO (0x19)` using an 8-byte `z8c_chan_mailbox_t`:
       ```c
       typedef struct __attribute__((packed)) {
           uint8_t status;    /* +0: out: Z8C_ST_* */
           uint8_t chan;      /* +1: in: channel index (0..3) */
           uint8_t type;      /* +2: in/out: Z8C_CHAN_* */
           uint8_t unit;      /* +3: in/out: UART/SIO 0..1, IOX 1..7, FAT 0..3 */
           uint8_t reg;       /* +4: in/out: selected IOX reg or SIO/UART ctrl */
           uint8_t flags;     /* +5: in/out: bit 0=RO_CTRL, bit 1=AUTO_RESET */
           uint8_t ctrl_port; /* +6: in/out: Z80 CTRL port (0xFF = unchanged/unassigned) */
           uint8_t data_port; /* +7: in/out: Z80 DATA port (0xFF = unchanged/unassigned) */
       } z8c_chan_mailbox_t;
       ```
       Guards against overwriting `EXT_UNKNOWN` external devices or port `0x07` (`Z80CTRL_DMA`), unassigns any previous dynamic port owned by that channel when moved, and restores default channel bindings on `z80_run()` exit.
     - `Z8C_CMD_IOX_READ (0x24)` & `Z8C_CMD_IOX_WRITE (0x25)` using a 4-byte `z8c_iox_mailbox_t` (`status`, `chip`, `reg`, `value`) for chip-addressed MCP23S17 access without rebinding a channel.

2. **Guest Stub, Examples & RomWBW Updates**:
   - `examples/bdos.asm` & `examples/bdos.bin`: switch `constat`/`condata`/`punstat`/`pundata` from `0x10–0x13` to Ch 0–1 (`0x00–0x03`).
   - `examples/ioxblink.bas` & `examples/lcd.bas`: update from `0x00–0x02` (`z8cdev`/`z8creg`/`z8cdlo`) to Ch 2 (`0x04–0x05`).
   - `examples/rtc.bas`, `examples/graphclk.bas`, `examples/lcdclock.asm`: replace raw DS1302/DS1306 port `0x00–0x02` accesses with chip-independent `Z8C_CMD_RTC_GET_TIME` (`0x20`) on port `0x07` (and `lcdclock.asm` GPIO to Ch 2 `0x04–0x05`).
   - `RomWBW/Source/HBIOS/z8cser.asm` & `Config/RCZ80_z80ctrl*.asm`: extend `z8cser.asm` to a multi-unit `DDB` table (`Z8CSERCNT = 2`: `Z8CSER0` @ `0x00/0x01`, `Z8CSER1` @ `0x02/0x03`, both polled with dynamic `MODE` baud via port `0x07` `0x12`), disable `ACIAENABLE` in `RCZ80_z80ctrl*.asm`, and rebuild ROMs.

3. **Tests, Standardization & Hardware Verification**:
   - Update `io_mock_test.c`, `acia_mock_test.c`, `dma_mock_test.c`, `fat_mock_test.c`, and `channel_mock_test.c` to cover all 5 channel types (`NONE`/`UART`/`ACIA`/`IOX`/`FAT`), `CHAN_CFG`/`CHAN_INFO` + port guardrails, `IOX_READ`/`WRITE`, `0x40`/`0x80` unassigned by default, and `0x10–0x13` Altair aliasing.
   - Standardized `lib/emulation/` filenames (`acia`, `channel`, `dma`, `fat`, `floppy`) and public symbol prefixes across all callers and host tests.
   - Verified on Rev 6 hardware: `assign` Quadrant 0 layout (`0x00–0x05`, `0x07`, `0x08–0x0A`, `0x10–0x13`), `ls.com`/`stat.com` (`bdos.bin` on `0x00–0x03`), `netmount`, RomWBW `Z8CSER0`/`Z8CSER1` + `Z8CDSK0` + `Z8CRTC` + CP/NET 1.2 (`cpnetldr`/`login`/`network`/`dir`), and `boot /disks/simh/cpm2.dsk` (`0x10–0x13` Altair aliases).

---

### Phase 8 `[Done]` — Guest Software & Verification

1. **Modular Z80 Libraries, Hardware Test Suites & Cleanup `[Done]`**:
   - Moved the BDOS stub and disassembler fixture to `guest/` and retired examples for the legacy port map. Added `hello.prg`, `cat.prg`, `ticks.prg`, and `cpmhello.com` as runnable examples.
   - Added `guest/z80ctrl.asm` for native z80ctrl programs using unified port `0x07` DMA and programmable byte-I/O channels. The BDOS, CP/NET, floppy, and ACIA protocol helpers live in their respective hardware suites. [Library reference](https://github.com/jblang/z80ctrl/blob/4460ab338d357834914d89477590cd215ab61508/guest/REFERENCE.md)
   - Updated `guest/README.md`, `guest/TESTS.md`, `firmware/README.md`, `firmware/test/README`, and `firmware/lib/emulation/bdos.h`.
2. **Host and board verification.** The phase included AVR syntax checks for
   `avr_gpio.h`, `avr_uart.c`, `avr_timer.c`, `avr_spi.c` and `chipsel.c`.
   The board smoke tests included `hello world` and `cat cat.asm`. The
   [acceptance runs](#earlier-rev-6-and-emulator-runs) record the results,
   follow-up block read and equipment-dependent skips.
3. **Repository status before closeout**
   - The guest software and firmware fixes are committed on `romwbw`. The local RomWBW checkout is on its `z80ctrl` branch at `4ba9d58`, with export still open.
   - Permanent FAT-image and Z80 test runners are follow-up work. The local design is in `firmware/test/HARNESS_PLAN.md`.

---

### Phase 9 `[Done]` — Documentation

1. **Full Unified Port `0x07` (`Z80CTRL_DMA`) & Programmable Channel Interface Reference** *(e.g. `firmware/DMA_INTERFACE.md`)*:
   - Transport & framing protocol (`IN A,($07)` → `0x5A` reset, 2-byte little-endian mailbox pointer, 1-byte command, re-entrancy across shared callers, 64 KiB boundary & banked execution rules).
   - Programmable byte-I/O channels (`z8cctl0..3` / `z8cdat0..3` on `0x00–0x05`, channel types `NONE`/`UART`/`SIO`/`IOX`/`FAT`, default Quadrant 0 assignments & `0x10–0x13` SIMH/Altair compatibility, and `assign` vs `Z8C_CMD_CHAN_CFG`).
   - Complete opcode table and byte-by-byte mailbox layouts, bitflags, and status/error codes for every subsystem:
     - **Disk (`0x00–0x04`)**. `DMA_CMD_DISK_INIT`, `DMA_CMD_DISK_INFO`, `DMA_CMD_DISK_READ`, `DMA_CMD_DISK_WRITE`, and `DMA_CMD_FLOPPY_INFO` with `dma_disk_mailbox_t`. Cover `DISKS.CFG`, the `HD0..HD3.IMG` fallback, and the floppy byte count and write-protection flag.
     - **System, Baud, Args & Channels (`0x10–0x13`, `0x18–0x19`)**: `SYS_INFO`, `SYS_SET_CLKDIV`, `SYS_SET_BAUD` (5-bit `SER_BAUD*` codes), `SYS_GET_ARGS`, `CHAN_CFG`, `CHAN_INFO`.
     - **CP/NET Mount & Info (`0x14–0x15`)**: `NET_MOUNT`, `NET_INFO`, `Z8C_NET_*` flags, relative `.`/`..` path rules.
     - **50 Hz System Timer (`0x16–0x17`)**: `SYS_GET_TIMER`, `SYS_SET_TIMER`, `Z8C_TMR_F_*` flags, `tickfreq = 50`.
     - **RTC, NVRAM & IOX (`0x20–0x25`)**: `RTC_GET_TIME`, `RTC_SET_TIME`, `RTC_NVRAM_READ`, `RTC_NVRAM_WRITE`, `IOX_READ`, `IOX_WRITE`.
     - **Native FatFs & Directory DMA (`0x30–0x41`)**: `FAT_OPEN`..`FAT_GETFREE`, `z8c_fat_mailbox_t`, `z8c_fat_stat_t`, `FA_*`/`AM_*`/`FR_*` semantics, handle limits (`4` `FIL`, `2` `DIR`), cluster write protection.
     - **BDOS (`0x50`)**: `Z8C_CMD_BDOS`, `z8c_bdos_mailbox_t`, supported BDOS calls, 8 KiB DPB/ALV, `A:` + `netmount`ed `B:`–`H:` mapping.
     - **CP/NET DMA (`0xC0–0xC1`)**: `CPNET_DMA_SEND`, `CPNET_DMA_RECV`, `cpnet_msg_t` packet layout and supported CP/NET 1.2 & 3.0 functions.
   - Short Z80 assembly call snippets demonstrating the shared `0x07` framing sequence and byte-channel I/O.
2. **RomWBW Branch Overview & User Guide**:
   - Document `romwbw` CLI, `/ROMWBW/DISKS.CFG`, `MM_Z2` vs `MM_Z80CTRL` (`RCZ80_z80ctrl` / `RCZ80_z80ctrl_ram`), HBIOS drivers (`z8cdsk`, `z8crtc`, `z8cser`), CP/NET server setup (`netmount`/`netunmount`/`netdbg`, `CPN12Z8C.LBR`/`CPN3Z8C.LBR`), standalone `bdos.bin` usage/assembly (`guest/bdos.asm`), and the Quadrant 0-consolidated Z80 I/O port map (including Rev 6 `J4` `/WAIT` jumper guidance).
3. **Update Existing Docs**:
   - Link the protocol reference and RomWBW guide from the root README and summarize RomWBW and CP/NET support. [Root README](../../../../../README.md)
   - Add the 8 KiB block geometry, drive mapping, and RomWBW/CP/NET verification notes to the existing `guest/bdos.bin` instructions. [Firmware README](https://github.com/jblang/z80ctrl/blob/4460ab338d357834914d89477590cd215ab61508/firmware/README.md)
   - Update the footprint table and list the current `dma`, `fat`, `channel`, `floppy`, `cpmfs`, `cpnet`, and `acia` tests. [Firmware test report](https://github.com/jblang/z80ctrl/blob/4460ab338d357834914d89477590cd215ab61508/firmware/test/README)
   - Keep the native programming tutorial, library reference, and firmware validation guide in sync. [Tutorial](https://github.com/jblang/z80ctrl/blob/4460ab338d357834914d89477590cd215ab61508/guest/README.md) · [Reference](https://github.com/jblang/z80ctrl/blob/4460ab338d357834914d89477590cd215ab61508/guest/REFERENCE.md) · [Test guide](https://github.com/jblang/z80ctrl/blob/4460ab338d357834914d89477590cd215ab61508/guest/TESTS.md)

---

### Phase 10 `[Optional]` *(formerly Phase 9 / Stage 6B)*: 50 Hz IM 1 Interrupts via Port `0x07` (`INTMODE = 1`)

- **`z80ctrl` (`lib/bus/z80.c`)**: Call `CTRLX_CLEAR(INTERRUPT)` once at `z80_run()` start so enabling `IRQ_EN` via `Z8C_CMD_SYS_SET_TIMER` (`0x17`) costs 1 SPI transaction (3 B, `INT_OUTPUT` only) per `/INT` edge; release `INT_INPUT` cleanly on `IRQ_ACK` or `z80_run()` exit.
- **Hardware bisect on Rev 6**: Standalone `<32` B IM 1 test (`IRQ_EN = 1` via `0x17`, `IRQ_ACK` in `$0038` ISR) to verify `/INT` assertion and `/M1`-ungated INTA `/WAIT` release, then verify `INTMODE = 1` RomWBW build & CMOS vs. `NMOSCPU` `LD A,I` behavior.
- **IM 1 timer hook (`RomWBW/`)**: Hook port `0x07` `Z8C_CMD_SYS_GET_TIMER` + `IRQ_ACK` → `HB_TIMINT` alongside the polled multi-unit `z8cser.asm` (`Z8CSER0` + `Z8CSER1`) added in Phase 7.

---

### Phase 11 `[Skipped / Deferred]` *(formerly Phase 10 / Phase 4)*: AltairZ80 and original Altair `.dsk` Support in `diskimg.c`

- Deferred; `z80ctrl` uses native 512-byte RomWBW `.img` disks for RomWBW and keeps standalone `.dsk` booting via `88-DISK` (`floppy.c`). Would add 4 × 128B ↔ 512B translation (`DISKIMG_SIMH_137`/`DISKIMG_ALTAIR_137`) inside `diskimg.c` plus `MID_SIMH1M`/`MID_ALT315` DPBs in `RomWBW/` if ever revisited.

---

## 5. Verification checklist at handoff

| Phase | Status | Automated Host Tests (`run_host_tests.py`) | Target / Build Checks | Hardware Smoke Tests (`z80ctrl` Rev 6) |
| --- | --- | --- | --- | --- |
| **0** | **Done** | Baseline suite passed | `pio run -e rev6`; `make -C RomWBW/Tools` (`72,432` B / `3,084` B) | — |
| **1** | **Done** | `sio_mock_test`, `dma_mock_test`, `floppy_mock_test` | `pio run -e rev6`; `RCZ80_z80ctrl` & `RCZ80_z80ctrl_ram` | Boot RomWBW (`INTMODE=0`), boot CP/M 2.2/ZSDOS/CP/M 3 `.img`, read/write persistence |
| **2** | **Done** | `dma_mock_test` (`0x10..0x23`), `sio_mock_test`, `io_mock_test` | `pio run -e rev6`; full RomWBW build (`z8crtc`, `z8cser`, `CPUSPD`) | Calibrated MHz, `ACIA0`, `Z8CRTC` `NVSW`, `UART1` `MODE`, `CPUSPD`, optional `TMS`/`SN` |
| **3** | **Done** | `cpmfs_mock_test`, `cpnet_mock_test` | `pio run -e rev6`; `CPN12Z8C.LBR` / `CPN3Z8C.LBR` | DMA CP/NET 1.2 & 3.0 (`DIR`, `DIR [FULL]`, `PIP`, `ERA`, `RDATE`) |
| **4** | **Done** | `fat_mock_test`, `dma_mock_test` (`0x13–0x15`) | `pio run -e rev6` (`85,134` B / `3,773` B) | `.prg` CLI args, `fat` handles, guest `NET_MOUNT`/`NET_INFO` *(see Ph 8)* |
| **5** | **Done** | `dma_mock_test` (`0x16–0x17`), `io_mock_test` (`0x0F` free) | `pio run -e rev6` (`85,250` B / `3,780` B); `INTMODE=0` ROM | `TIMER.COM`, `TUNE.COM`, `VGMPLAY.COM` @ 50 Hz *(see Ph 8)* |
| **6** | **Done** | `bdos_mock_test` (8 KiB + multi-drive), `cpmfs_mock_test`, `dma_mock_test` (`0x50`, `0xC0–0xC1`), `io_mock_test` (`0x0C` free) | `pio run -e rev6` (`85,194` B / `3,697` B); `examples/bdos.bin` (`1,217` B); `CPN*Z8C.LBR` + `hd1k_*.img` | `assign` (`0x0C` free), `ls.com`, `stat`, `pip`, `mbasic`, `netmount b`, `CPN12Z8C` & `CPN3Z8C` on port `0x07` |
| **7** | **Done** | `io_mock_test`, `acia_mock_test`, `dma_mock_test`, `fat_mock_test`, `channel_mock_test` (all 5 channel types, `0x18–0x19`, `0x24–0x25`, `0x10–0x13` alias, `0x40`/`0x80` free) | `pio run -e rev6` (`87,114` B / `3,749` B); rebuilt `bdos.bin`, updated `examples/*.{bas,asm}`, multi-unit `z8cser.asm` RomWBW ROMs | `assign` (Q0 only), `ls.com`/`stat.com` (`0x00–0x03`), `netmount`, RomWBW `Z8CSER0`+`Z8CSER1`/`Z8CDSK0`/`Z8CRTC` + CP/NET 1.2, `boot cpm2.dsk` (`0x10–0x13`); *Phase 8*: `ioxblink`/`lcd`/`rtc`/`graphclk`/`lcdclock` & `J4` Q1/Q2 jumper removal |
| **8** | **Done** | Six AVR peripheral mocks and 21 firmware suites passed with GCC. | `pio run -e rev6` used 87,712 B flash (66.9%) and 3,761 B static RAM (23.0%). | [Board and emulator results](#earlier-rev-6-and-emulator-runs) |
| **9** | **Done** | — | Review all links, port tables, and struct layouts against headers | Verify example Z80 snippets in `DMA_INTERFACE.md` assemble & run |
| **10** | **Optional** | `io_mock_test` (`z80_sync_irq` 1-SPI toggle) | `pio run -e rev6`; `INTMODE=1` ROM (multi-unit `z8cser` + port `0x07` IM 1) | Standalone IM 1 test + `INTTEST.COM` / `HB_ADDIM1` on Rev 6 |
| **11** | **Skipped** | — | — | — |

## Outcome

The z80ctrl port supports RomWBW with CP/M 2.2, ZSDOS, and CP/M 3. Its HBIOS
drivers use programmable byte-I/O channels and a shared port `0x07` for DMA.
Standalone `.COM` and `.PRG` programs use the same firmware services. The
implementation and its Rev 6 acceptance run are complete.
[RomWBW boot guide](../../../../guides/romwbw.md) · [CP/NET guide](../../../../guides/cpnet.md#share-sd-card-files-with-cpnet)

### RomWBW checkout and boot

- The RomWBW fork's `z80ctrl` branch lives in the separate, gitignored
  `guest/RomWBW/` checkout. The [build guide](../../../romwbw-port.md#build-the-rom-and-disk-image)
  names the source revision and tools. The port follows RomWBW's module, device data block (`DDB`), and
  cascading configuration conventions. [RomWBW fork](https://github.com/jblang/RomWBW/tree/z80ctrl)
- `RCZ80_z80ctrl` uses `MM_Z2` with 512 KiB ROM and 512 KiB RAM.
  `RCZ80_z80ctrl_ram` uses `MM_Z80CTRL` for ROMless 512 KiB RAM. Both use
  `INTMODE = 0`. The firmware monitor command `romwbw [filename]` loads
  `/ROMWBW/ROMWBW.ROM` by default. [Monitor implementation](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/src/cpm.c)
- `z8cdsk.asm` exposes native block disks. Disk init reloads config-managed
  images from `/ROMWBW/DISKS.CFG`, preserves manually mounted units, and
  falls back to `/ROMWBW/HD0.IMG` through `HD3.IMG` when it cannot open the
  config. Config lines can name a unit and use `ro` for read-only access.
  Relative image paths resolve under `/ROMWBW/`. The `hd1k_cpm22`,
  `hd1k_cpm3`, `hd1k_z3plus`, and `hd1k_combo` images were rebuilt for the
  port. [Disk-image implementation](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/lib/emulation/diskimg.c)
- `z8cser.asm` exposes `Z8CSER0` and `Z8CSER1` as polled serial units backed
  by channels 0 and 1. HBIOS `MODE` baud changes use opcode `0x12` and the
  RomWBW baud codes. `z8crtc.asm` exposes HBIOS clock calls, ZSDOS
  timestamps, and `NVSW` boot switches through the AVR RTC driver. The
  DS1302 supplies 31 bytes of NVRAM and the DS1306 supplies 96. Under CP/M
  2.2, `WDATE` reads through HBIOS. `RTC.COM` accesses a directly attached
  DS1302 on the RCBus RTC port.
- HBIOS calibrates `CB_CPUKHZ` from firmware system info and implements
  `CPUSPD` through the clock divider. The AVR's 100 Hz timer hook supplies
  50 Hz system ticks to the RomWBW timer and seconds calls. The clock
  protocol on port `0x07` also exposes IRQ control flags. [DMA declarations](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/lib/emulation/dma.h)

### Z80 port assignments

The [port map](#complete-conflict-free-z80-io-port-map) lists the assignments and the phase that introduced or freed each port.

Channel 3 starts unassigned. Each channel provides a control/data pair and
supports `NONE`, `UART`, `ACIA`, `IOX`, and `FAT` bindings. DMA can relocate
channel ports while protecting port `0x07` and external devices. The firmware
restores defaults when the guest exits. [Default port mappings](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/lib/bus/io.c) · [Channel implementation](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/lib/emulation/channel.c) · [Guest channel reference](../../../../reference/guest-assembly.md#console-and-byte-io)

### DMA and storage design

Use the [DMA and byte-I/O reference](../../../../reference/control-interface.md)
for opcode layouts and result values.

- Reading port `0x07` resets framing and returns `0x5A`. A caller then writes
  a little-endian mailbox address and a command byte. Each caller supplies
  the framing sequence and keeps the mailbox and relevant buffers in the
  mapped Z80 address space. The firmware checks for 64 KiB wraparound.
  RomWBW HBIOS handles banking and multi-sector I/O around the single-sector
  `z8cdsk` callback. A floppy CHS seek converts to LBA using the unit's
  geometry and sets bit 31 for HBIOS multi-sector address advancement.
  The firmware masks that bit when checking the block range. [DMA implementation](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/lib/emulation/dma.c) · [Disk-image implementation](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/lib/emulation/diskimg.c)
- Block DMA (`0x00–0x04`) and the Altair 88-DISK controller share eight
  disk-image slots. RomWBW uses native 512-byte images. The 88-DISK controller
  retains raw 137-byte `.dsk` access. A dirty sector is flushed before a
  conflicting access, and filesystem writes protect mounted image clusters.
  [Disk images](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/lib/emulation/diskimg.c) · [88-DISK](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/lib/emulation/floppy.c)
- Native `.PRG` arguments use `0x13`. The FAT commands at `0x30–0x41` use
  firmware-owned handles, with up to four open files and two directories.
  The mailbox is 12 bytes and the wire-format directory/stat record is 22
  bytes. Guest exit closes open handles. The bundled FatFs configuration
  uses `FF_FS_TINY = 1` and `FF_USE_FASTSEEK = 0`. [FatFs DMA declarations](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/lib/emulation/fat.h) · [FatFs configuration](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/lib/fatfs/ffconf.h)
- Standalone `.COM` launches use the `guest/bdos.bin` stub at `0xFA00` and a
  10-byte mailbox on command `0x50`. The firmware uses the current FAT
  directory for `A:` and `netmount`ed directories for `B:`–`H:`, with user
  area 0. Standalone BDOS and CP/NET share `cpmfs.c` and `fcb.c` with an 8 KiB
  block size, 1,024 blocks, four reserved directory blocks, and a 128-byte
  allocation vector. [BDOS stub](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/guest/bdos.asm) · [BDOS declarations](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/lib/emulation/bdos.h) · [CP/M filesystem declarations](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/lib/emulation/cpmfs.h)
- CP/NET 1.2 and 3.0 use a half-duplex 261-byte message on DMA send `0xC0`
  and receive `0xC1`. The server is node `00` and can export FAT directories
  as `A:`–`H:`, user area 0. Monitor commands are `netmount`, `netunmount`,
  and `netdbg`. Native guests can use mount and info opcodes `0x14–0x15`.
  The RomWBW fork builds the 8080-compatible DMA SNIOS for `CPN12Z8C.LBR`
  and uses `mkndos3.py` to install it in `NDOS3.COM` for `CPN3Z8C.LBR`.
  [CP/NET engine](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/lib/emulation/cpnet.c) · [CP/NET declarations](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/lib/emulation/cpnet.h)
- The [CP/NET setup guide](../../../../guides/cpnet.md#share-sd-card-files-with-cpnet) covers client startup, drive mapping, and copying files on both CP/M versions.

### Rev 6 compatibility details

- Keeping emulated console and disk devices in Quadrant 0 lets `J4` leave
  Quadrants 1 and 2 out of AVR `/WAIT` interception where the external bank
  switch and TMS9918A need to run directly. Keep the Altair aliases and
  standalone `.COM` loader compatible when changing the default map.
- RomWBW's 6850 detection writes Master Reset `0x03` and expects a status of
  `0x00`. It then writes `0x02` and expects `(status & 0x0E) == 0x02`.
  Firmware `TDRE` indicates TX FIFO space. Under RomWBW's ACIA `INTMODE = 1`,
  the driver deasserts RTS when its 32-byte receive ring is half full, and
  firmware gates RX-ready on RTS. The native z80ctrl `z8cser` driver uses
  polled UART mode. [Firmware ACIA implementation](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/lib/emulation/acia.c)
- Rev 6 `/WAIT` is independent of `/M1`. Interrupt acknowledge cycles can
  therefore enter the AVR I/O handler when the address selects a quadrant
  enabled on `J4`. The open-drain `/INT` line is on an MCP23S17 behind SPI.
  A three-byte transaction takes roughly 6–8 µs at 5 MHz. The default
  `INTMODE = 0` and clear `IRQ_EN` avoid the SPI cost of interrupt edges.
  [Bus definitions](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/lib/bus/bus.h) · [Z80 run loop](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/lib/bus/z80.c)

### Verification record

On December 8, 2026, the published RomWBW `z80ctrl` branch pointed to
`be6c515459f5074bfda0ee293c3d31397cb5db44`. Both documented CP/NET archive
targets built from that source in a temporary tree using the existing native
tools. NULU reported adding the DMA `SNIOS.SPR` to the 79,616-byte CP/NET
1.2 library and the patched `NDOS3.COM` to the 108,416-byte CP/NET 3 library.
At the time, a clean ROM and disk-image rebuild and a fresh Rev 6
walkthrough were still open. See the [later Rev 6 results](../builds-tests-and-documentation/guest-service-board-tests.md#hardware-run-on-2026-12-11)
for tests with the shared BDOS implementation.

#### Earlier Rev 6 and emulator runs

- All six AVR peripheral mocks and 21 firmware mocks passed with Clang
  22.1.8 under ASan and UBSan using
  `ASAN_OPTIONS=detect_leaks=0 python3 firmware/test/run_host_tests.py`.
  GPIO and peripheral syntax checks passed for ATmega1284P and AVR128DB64.
  Clean `rev6` builds from the root and `firmware/` matched. Their footprint
  was 87,894 of 131,072 bytes of flash and 3,761 of 16,384 bytes of static RAM,
  compared with the pre-port baseline of 72,432 and 3,084 bytes respectively.
  The build uses `-Wall` with return-type, uninitialized, and incompatible
  pointer diagnostics treated as errors. [Host test runner](https://github.com/jblang/z80ctrl/blob/df954436820602d70b3940436db3ce66c29653ff/firmware/test/run_host_tests.py) · [Original baseline](../firmware/firmware-code-review.md#outcome)
- Both RomWBW HBIOS application variants assembled. z80asm and SjASMPlus
  produced ten identical guest binaries matching the checked-in files. All
  58 guest checks passed in the Z80 emulator through the monitor loader with
  a block image, disposable floppy, and simulated serial loopback. The
  disposable FAT image also verified monitor path handling and the `netmount`
  diagnostic for an existing file. Rev 6 confirmed the absolute-path `dir`
  fix. [Guest validation guide](../../../guest-tests.md)
- Earlier Rev 6 runs booted CP/M 2.2, ZSDOS, and CP/M 3. Both CP/NET versions,
  standalone BDOS, the Quadrant 0 assignments, and an AltairZ80 `cpm2.dsk`
  boot were exercised. The December 7, 2026 acceptance run passed 56 guest
  checks with zero failures, including all eight floppy tests with sector
  restoration. The follow-up `z8ctest block 4` passed all 16 of its checks,
  bringing board coverage to 57 of 58 guest checks across both runs.
  `hello`, `cat`, `ticks`, and `cpmhello` also ran on the board.
- The first RomWBW launch after the block test stopped printing after the
  device table. Reconnecting Minicom reset z80ctrl, and the next launch
  booted CP/M 2.2 from hard disk unit 1, slice 0. The initial stall's cause
  is unconfirmed. Under `INTMODE = 0`, `TIMER` advanced from 2,014 to 2,548
  ticks over about ten seconds. `CPUSPD H` and `CPUSPD F` switched from
  10 MHz to 5 MHz and back. The monitor `date` was confirmed, and consecutive
  CP/NET `RDATE` and HBIOS `WDATE` reads reported 23:31:43 and 23:31:44
  respectively on December 7, 2026.
- Wired UART1 loopback and clock/`NVSW` retention across power loss were
  skipped by choice. The board had no sound or video cards attached, so
  `TUNE` timer mode, `VGMPLAY` with `hbios_tmr`, and expansion jumper checks
  were skipped for this setup.

### Optional follow-up designs

The optional IM 1 interrupt design and the deferred AltairZ80 image translation are recorded in phases 10 and 11.

- **Repeatable host integration tests.** The prototype FAT-image and
  Z80 emulator runs can become permanent test runners. The design covers
  a disposable FAT image backend, loader tests through `iorq_dispatch`,
  deterministic peripherals, and an execution budget for each guest
  program. [Host integration test plan](../builds-tests-and-documentation/test-harness.md)
