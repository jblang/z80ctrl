# Monitor implementation

This page is for anyone adding or changing AVR-side monitor commands under
`firmware/src/`, guest loaders, or memory, file, and serial transfers.
See the [firmware architecture guide] for bus ownership, execution loops, and
emulated-device routing.

| File in `firmware/src/` | Responsibility |
| --- | --- |
| [z80ctrl.c](../../firmware/src/z80ctrl.c) | `main()` startup sequence and banners. |
| [cli.c](../../firmware/src/cli.c), [cli_commands.h](../../firmware/src/cli_commands.h) | Console/script input, Intel HEX line interception, command-table dispatch, and program/script lookup. |
| [file.c](../../firmware/src/file.c) | SD file and directory commands, plus serial transfers (`rx`/`sx`/`rz`/`sz`). |
| [memory.c](../../firmware/src/memory.c) | `dump`, `fill`, `loadbin`/`savebin`, `loadhex`/`savehex`, `base`, and optional flash/VRAM commands. |
| [cpm.c](../../firmware/src/cpm.c) | `mount`, `share`, `attach`, and guest loaders (`cli_boot`, `cli_romwbw`, `cli_runcom`). |
| [z80.c](../../firmware/src/z80.c), [io.c](../../firmware/src/io.c), [hardware.c](../../firmware/src/hardware.c), [term.c](../../firmware/src/term.c), [coleco.c](../../firmware/src/coleco.c), [benchmark.c](../../firmware/src/benchmark.c), [benchmark_micro.c](../../firmware/src/benchmark_micro.c) | Execution/debugger commands, raw `in`/`out`, `survey`/`clkdiv`/`date`, terminal helpers, ColecoVision loader, and diagnostic benchmarks. |

## Command dispatch

Console and script input share one pipeline in [cli.c](../../firmware/src/cli.c):

1. `cli_start()` runs `/AUTOEXEC.Z8C` via `cli_exec()`, then loops calling
   `term_readline()` (scripts use `cli_readline()`, and `Ctrl+C` aborts a
   running script).
2. `cli_dispatch()` intercepts Intel HEX lines (leading `:`) *before*
   splitting the line on whitespace.
3. Built-in names match case-insensitively against three flash tables generated
   from [cli_commands.h](../../firmware/src/cli_commands.h): packed
   names/usage/help strings, handler pointers, and min/max operand counts.
   Shared usage strings compress through 1-byte `CLI_U_*` tags into
   `cli_shared_usages`, and `FEAT_HELP_DESCRIPTIONS=0` omits help text. Keep a
   feature guard around each whole row; an empty help string hides an alias.
   Check argument limits and aliases in the [dispatch mock] with the feature
   enabled and disabled.
4. Built-ins receive a temporary `argv` pointing into the mutable line buffer,
   valid only until the handler returns. Use [parse_uint] (or `_err` to print
   a diagnostic) for bounded numbers and `filename_with_suffix` for bounded
   filename copies.
5. On a built-in miss, `cli_dispatch()` tries `.COM`, `.PRG`, and `.Z8C` in
   the current directory and then each directory in [searchpath.c] ([lookup
   order]). A filename match consumes the command even if loading fails. The
   monitor passes the resolved path to the loader while keeping the original
   command tokens for the guest. Standalone BDOS also uses the search path for
   read-only support files; CP/NET uses only mapped exports.

## Guest loaders and session lifecycle

| Guest format | Entry point | Preparation before starting the Z80 |
| --- | --- | --- |
| Native `.PRG` | [dma.c](../../firmware/lib/emulation/dma.c) (via `cli.c`) | Reads the 6-byte `A5h` header, selects banks, loads payload, writes the optional 257-byte argument area, writes `JP entry` when entry ≥ `0003h`, and starts the Z80. |
| Standalone `.COM` | `cli_runcom()` in [cpm.c] | Loads the `.COM` at `0100h`, loads `zsdos.bin` above it, fills default FCBs and the `0080h` command tail, and resets to `F0FDh` (see [standalone ZSDOS runtime]). |
| AltairZ80 floppy | `cli_boot()` in [cpm.c] | Mounts 1–8 images on slots 0–7 (`A:`–`H:`), loads 137-byte interleaved sectors via `simh_floppy_bootload()`, loads `/SIMHBOOT.BIN` for SIMH images, calls `simh_image_discover(SIMH_DISCOVER_ALTAIR)` when `FEAT_SIMH_HDSK=1`, and resets to `0000h`. |
| RomWBW | `cli_romwbw()` in [cpm.c] | Classifies the ROM via `identify_rom()` (`ROM_NATIVE` `Z8CI\x02` vs `ROM_SIMH` `SBC_simh_z80ctrl`), checks memory size (`384 KiB` on `MEM_512K_RAM`, `512 KiB` on `MEM_512K_ROM_RAM`), calls `simh_image_discover()` with `SIMH_DISCOVER_ROMWBW` or `SIMH_DISCOVER_ROMWBW_SIMH`, streams the ROM via `NOINLINE stream_rom()`, resets to `0000h`, and calls `simh_image_lock(true)` (see [RomWBW port]). |

Loaders call `z80_end_session()` to release prior guest handles before starting
a new session. RomWBW keeps disk mounts locked across pause/resume until an
explicit `reset` or guest exit. `stream_rom()` is marked `NOINLINE` so its
512-byte sector buffer is released from the AVR stack before `z80_run()`.

### AltairZ80 floppy boot

With `FEAT_SIMH_FLOPPY` enabled, `cli_boot()` in [cpm.c] mounts one to eight
requested images starting at slot 0 (`A:`–`H:`). The [disk image layer]
identifies the format, and the [floppy controller] accepts original Altair and
SIMH AltairZ80 images.

Both floppy formats store 32 sectors of 137 bytes per track.
`simh_floppy_bootload()` skips the three-byte header of each sector and copies
the 128-byte CP/M record into successive addresses from `0000h` through
`5BFFh`. It reads even sectors first, then odd sectors on each track.

Original Altair disks start at sector 0. SIMH skips four records on track 0,
so the first read is sector 8. The SIMH BIOS also expects a 256-byte
bootstrap at `FF00h`. If loading `/SIMHBOOT.BIN` fails, the monitor returns
before copying any records. Only after a successful load does `cli_boot()`
call `simh_image_discover(SIMH_DISCOVER_ALTAIR)` (when `FEAT_SIMH_HDSK=1`) to
auto-mount `/SIMH/I.DSK` through `L.DSK` on unmounted `I:`–`L:` slots, reset
the Z80 to address zero, and start execution. Automatic mounts from RomWBW
are released, while manual mounts on `I:`–`L:` are preserved.

After changing the controller or image layer, [check disk writes across a
reboot].

## Memory, file, and serial transfers

- [ffw_write_exact](../../firmware/lib/util/ffwrap.h) reports a short write
  as `FR_DENIED` even when FatFs returns success. Use `ffw_write` to print
  the error as well. A partial write can leave bytes in the file.
- Hold the bus for the whole [memory transfer](../../firmware/lib/bus/memory.h).
  `mem_read16` and `mem_write16` use the current mapping and wrap through
  address zero. Check a service's buffer limits before calling them.
  The banked routines add `base_addr` and leave the last 64 KiB window
  selected. Use a `_P` writer for data in AVR program memory.
- [memstream.h](../../firmware/lib/bus/memstream.h) provides
  `mem_stream_from_file()`, `mem_stream_to_file()`, and `mem_load_asset()` for
  synchronous transfers in caller-owned scratch buffers, letting callers
  release large buffers before running a guest.
- [ihex.c](../../firmware/lib/util/ihex.c) parses and emits Intel HEX records
  for pasted console lines and `loadhex`/`savehex`.
  [xmodem.c](../../firmware/lib/util/xmodem.c) implements optional
  `FEAT_XYMODEM` transfers (`rx`/`sx`).

### ZMODEM transfers

The [ZMODEM implementation](../../firmware/lib/util/zmodem.c) transfers
files between UART0 and the SD card. The sender reuses one 1 KiB stack
buffer for metadata and file data. It waits for an acknowledgment after
each block and honors smaller receiver windows.

The receiver advertises a 1 KiB window and full duplex so `sz` honors
`-w`. It keeps two 1 KiB buffers on the stack. Before acknowledging a full
window, foreground code redirects UART 0 input into the spare buffer so the
ISR can unquote escapes and check CRCs while FatFs writes the verified buffer
to the SD card. Foreground code reclaims the decoder when FatFs returns.

```mermaid
sequenceDiagram
    accTitle: ZMODEM double-buffered receive overlap
    participant S as Host (sz -w 1024)
    participant I as UART0 ISR
    participant F as Foreground
    participant D as FatFs / SD

    Note over F: Buffer A filled & CRC verified
    F->>I: Point RX decoder at Buffer B
    F->>S: Send ZACK (next 1 KiB window)
    par Receive next window
        S->>I: Stream next 1 KiB
        I->>I: Unquote & verify CRC into Buffer B
    and Flush previous window
        F->>D: Write verified Buffer A to SD
        D-->>F: Write complete
    end
    F->>I: Reclaim decoder & swap buffers
```

Only verified data goes to the file. If a write fails after an acknowledgment,
the receiver cancels the batch and tries to remove the incomplete file.

The [serial transfer checks] exercise receive windows, file contents and
return to the monitor on hardware.

[firmware architecture guide]: firmware-architecture.md#bus-ownership-and-execution-states
[dispatch mock]: ../../firmware/test/cli_mock_test.c
[parse_uint]: ../../firmware/lib/util/strutil.h
[searchpath.c]: ../../firmware/lib/util/searchpath.c
[lookup order]: ../reference/monitor-commands.md#command-lines-and-paths
[cpm.c]: ../../firmware/src/cpm.c
[standalone ZSDOS runtime]: zsdos-runtime.md
[RomWBW port]: romwbw-port.md
[disk image layer]: ../../firmware/lib/emulation/simh/image.c
[floppy controller]: ../../firmware/lib/emulation/simh/floppy.c
[check disk writes across a reboot]: hardware-validation.md#simh-floppy-disks
[serial transfer checks]: hardware-validation.md#serial-file-transfers
