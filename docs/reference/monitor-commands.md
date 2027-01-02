# Monitor commands

Enter commands at the `Z:\>` prompt. See the [monitor guide] for worked
examples and [firmware installation] for upload instructions.

## Command lines and paths

- On the board, **Ctrl+C** stops `type`, `cat`, `more`, `dir`, `ls`,
  `deltree`, `rm -r`, `help`, `dump`, `d`, `tmsdump`, `disasm`, `goto` scan
  loops, and console output from `savehex`. It also stops any enclosing
  scripts. The [host monitor] finishes the output before reading **Ctrl+C** at
  the next prompt. Running Z80 programs and serial transfers handle their own
  input.
- The monitor matches command names without regard to case. It splits arguments
  on spaces, tabs, or line endings. Use names without spaces. Console lines can
  contain up to 79 characters. Script lines can contain up to 255 characters
  and 127 tokens including the command name. The monitor discards overlong
  lines in full.
- Built-in commands take precedence. For a bare name, the monitor tries `.COM`,
  `.PRG`, `.Z8C`, `.SUB`, and `.BAT` in the current directory, then in that
  order in each directory listed by [`path`]. The first matching file wins,
  even if it fails to load.
- Include the extension to select a file type or bypass a built-in. Include a
  directory, such as `./` or `/TOOLS/`, to bypass the search path. With
  `FEAT_BDOS_FAT=0`, the monitor skips `.COM` files. With `FEAT_SEARCH_PATH=0`,
  it only checks the current or specified directory.
- Use 8.3 names on the SD card. Input accepts either `/` or `\` as a directory
  separator; display output uses `\`. An optional `Z:` (or `0:`) drive prefix
  addresses the SD card volume. Leading `/` or `\` means the SD root.
  Relative paths begin at the monitor's current directory. Use `.` for the
  current directory and `..` for its parent.
- On Windows-style commands (`dir`, `type`, `copy`, `deltree`), bare `/`,
  tokens containing another `/`, `\`, `.`, `*`, or `?`, and unrecognized
  `/NAME` tokens stay paths. Use `--` to end option parsing before an unusual
  filename.
- Angle brackets mark required arguments. Square brackets mark optional
  arguments. A dagger (†) marks an entry omitted from `help`, including
  aliases. With `FEAT_HELP_DESCRIPTIONS=0`, help lists names and arguments
  only. Guards in parentheses are firmware build definitions.

## Files, directories, and scripts

| Syntax | Behavior |
| --- | --- |
| `dir [/w] [/a] [/p] [/o[:][-]n\|e\|s\|d\|g] [path]` | List entries in MS-DOS format (`Directory of Z:\...` header, plus volume label/serial when `FEAT_VOL_LABEL=1`; 8+3 split names, `<DIR>` or byte size, `MM-DD-YY` 12-hour `a`/`p` time, and `file(s)`/`dir(s)`/`KiB free` footer), sorted by name when `FEAT_DIR_SORT=1`. `/w` selects wide columns (5 per 80-column row, `[NAME]` for directories), `/a` shows hidden/system entries, `/p` pages every screen, and `/o` sorts (`FEAT_DIR_SORT`; `g` groups directories first, `-` reverses). |
| `ls [-l] [-a] [-m] [-S\|-t\|-U] [-r] [path]` | List entries in wide columns (5 per 80-column row, `NAME/` for directories), sorted by name when `FEAT_DIR_SORT=1`. `-l` selects Unix-style detailed format (`drhsa` attributes, byte size, ISO `YYYY-MM-DD HH:MM`, filename), `-a` shows hidden/system entries, `-m` pages, `-S` sorts by size, `-t` by time, `-U` unsorted FAT order, and `-r` reverses sort order. |
| `pwd`, `cd [path]`, `chdir [path]`† | Print the current SD directory (`pwd`, or `cd`/`chdir` with no path) as `Z:\...`, or change to `path`. |
| `mkdir <path> [path ...]`, `md`† | Create each specified directory. |
| `type [/p] <file> [file ...]`, `cat [-m]`†, `more` | Display files in order without adding separators or a final newline. CR, LF and CRLF each produce one CRLF on the console. Other bytes, including terminal escape sequences, pass through unchanged. `type /p`, `cat -m`, and `more` pause every screen (`Enter` advances one line, `q` or **Ctrl+C** quits, any other key advances a page). |
| `copy [/s] [/y] <source> [source ...] <dest>`, `cp [-r] [-f]`† | Copy files and preserve source modification timestamps. With `FEAT_RECURSIVE=1`, `/s` and `-r` recursively copy directory trees (existing destination directories receive the source basename; refuses self/descendant copies). Existing destinations fail unless `/y` or `-f` is given. Overwrite guards mounted/open files and refuses self-copy. |
| `ren <source> [source ...] <dest>`, `move`†, `mv`† | Rename or move files or directories. |
| `del <path> [path ...]`, `era`†, `rm [-r[f]]`† | Delete regular files (rejects directories). With `FEAT_RECURSIVE=1`, `rm -r` deletes files or directory trees after confirmation (`-f` requires `FEAT_FORCE_DELETE=1`). |
| `rmdir <path> [path ...]`, `rd`† | Delete empty directories only (rejects regular files). |
| `deltree [/y] <path> [path ...]` (`FEAT_RECURSIVE`) | Recursively delete directory trees using constant stack space (rejects regular files). Prompts `(y/N)` unless `/y` is given (`FEAT_FORCE_DELETE=1`). Refuses root, cwd, and ancestors of cwd; stops on read-only or active files. |
| `attrib [+|-r\|h\|s\|a ...] [path ...]`, `chmod`† | View or modify FAT read-only, hidden, system, and archive attributes. Modify mode guards mounted/open files. Hidden `chmod` directs users to `attrib`. |
| `touch <file> [file ...]` | Create an empty file if missing, or stamp its modification time from the RTC (or fallback time). |
| `df` | Display FAT volume total, used, and free space in KiB. |
| `sync` | Flush dirty disk images, CP/M file caches, native FAT handles, ACIA file outputs, and SD media without ending a suspended session, unmounting images, or dropping shares. Swap SD cards safely after `sync`; on reinsertion the monitor automatically detects media changes (`CMD13`), drops stale handles without writing, and remounts. |
| `vol`, `label [name\|-]` (optional, `FEAT_VOL_LABEL=1`) | Display the FAT volume label and serial number (`vol` or `label`), set a new label, or clear it with `-`. Requires `FF_USE_LABEL`. |
| `path [\dir1;\dir2;...]` (`FEAT_SEARCH_PATH`) | Display or replace the search path for programs and scripts. Supply up to four absolute FAT directories of up to 39 characters each. The path starts empty. Use `path ;` to clear it. |
| `<script>[.Z8C\|.SUB\|.BAT] [args...]` | Execute commands from a [monitor script], expanding `$0`–`$9` and `%0`–`$9` (`$$`/`%%` literal, empty if unset). Startup tries `AUTOEXEC.Z8C` at the SD root. |
| `do <script> [args...]` (`FEAT_SCRIPT_FLOW`) | Resolve and execute a script file with optional arguments. |
| `echo [text ...]`, `pause [text ...]`, `rem [comment]`, `;...` | Print text verbatim (`pause` waits for a keypress before the final newline) or ignore comment lines both interactively and in scripts. |
| `defecho [on\|off]` | Query or set the default script command echo state (initially `off`). Inside scripts, script-only `echo_on` and `echo_off` override echo locally until the script returns. |

`dir`, `ls`, `attrib`, `copy`, `ren`, `del`, and `rmdir` use FatFs patterns in
the final path component. Use `*` for a run of characters and `?` for one
character. Unmatched patterns report `file not found`. For multiple sources,
use an existing destination directory to keep each source name. Match a
trailing separator to an actual directory.

Put one command on each script line. Whitespace-only lines and `;`/`rem`
comments are skipped. Scripts nest up to four levels deep and use the current
directory for relative paths, even when the script file is elsewhere. Command
errors print a message while the script continues. With `FEAT_SCRIPT_FLOW=1`,
scripts also support `:label` (starting with `[A-Za-z_]` so Intel HEX `:...`
records still load), `goto <label>`, single-line
`if [not] exist <path> <cmd>`, `if [not] <a> ==|!= <b> <cmd>`, and
`exit`/`return`.

- [File handlers]
- [Path and wildcard helpers]

## Memory and file transfer

Addresses, file offsets, lengths, and byte values in this table are
hexadecimal. From/to ranges include both endpoints. Actual bank capacity
depends on the installed RAM and the current `base`.

| Syntax | Behavior |
| --- | --- |
| `base [addr]` (`FEAT_BANKING`) | Display the active physical memory base. With an address, set the active and saved base to a multiple of `10000h` within the detected memory limit (`00000–7FFFF` on 512K RAM, `00000–FFFFF` on 512K ROM/RAM, `00000–0FFFF` on 64K). |
| `dump [start] [end]`, `d`† | Dump memory as hex and ASCII. Without a start, continue from the saved dump position. With no end or end 0, use the screen size. |
| `fill <start> <end> <byte>` | Fill an inclusive range. `asc` and `desc` select repeating ascending or descending byte patterns. |
| `poke <addr> [byte ...]` | Write successive bytes. With an address alone, prompt for each byte. Enter a blank line to skip it or `x` to return to the monitor. |
| `loadbin <addr> <file> [offset] [length]` | Load bytes into RAM. A zero or omitted length reads the rest of the file. |
| `savebin <start> <end> <file>` | Save bytes from RAM to the SD card. |
| `:<Intel HEX record body>` (`FEAT_INTEL_HEX`) | Apply one [Intel HEX record] at the prompt. Address changes persist until another address, a `base` setting or an end-of-file record. |
| `loadhex [file]` (`FEAT_INTEL_HEX`) | Load Intel HEX and report the byte count, physical address range and errors. Without a file, read the console until EOF, a blank line or **Ctrl+C**. Restore the incoming base on every exit. |
| `savehex <start> <end> [file]` (`FEAT_INTEL_HEX`) | Write Intel HEX from a 16-bit address range, using the console when no file is given. |
| `rz` | Receive a CRC-16 ZMODEM batch on UART 0. [Minicom setup] uses `sz -vv -b -w 1024`, which sends this command automatically. Truncates incoming names to 8.3 in the current directory, skips existing files and reports both conditions after the batch. |
| `sz <file> [file ...]` | [Send SD files to Minicom] as a CRC-16 ZMODEM batch on UART 0. Sends each filename without its path. The host handles duplicate names. |
| `rx [file ...]` (optional, `FEAT_XYMODEM=1`) | Receive XMODEM into the supplied filename or `NONAME`. For YMODEM, supplied names override the transmitted names in order. Receiving replaces existing files. |
| `sx <file>` (optional, `FEAT_XYMODEM=1`) | Send the file to the terminal's XMODEM receiver. The default packet size is 1024 bytes. Set `XMODEM_TX_SIZE=128` at build time for 128-byte packets. |

- [Memory handlers]
- [File handlers]
- [ZMODEM]
- [X/Ymodem]

### Intel HEX records

Both input methods start at the active base. An extended address replaces that
base. It applies to subsequent records until changed.

The 80-byte console buffer holds 79 characters plus the line terminator. That
allows up to 34 data bytes per record at the prompt or in console `loadhex`.
Use `loadhex <file>` for records with up to 255 data bytes.

| Type | Effect |
| --- | --- |
| `00` data | Write at the active base plus the 16-bit record offset. The last offset must fit in `FFFFh`. |
| `01` end of file | At the prompt, restore the last successful `base <addr>` setting, initially zero. During `loadhex`, end the load and restore the base active at entry. |
| `02` extended segment | Set the base to the unsigned 16-bit payload multiplied by `10h`. |
| `03` start segment | Validate and ignore the entry point. |
| `04` extended linear | Set the base to the unsigned 16-bit payload multiplied by `10000h`. |
| `05` start linear | Validate and ignore the entry point. |

Types `02` and `04` require offset zero and two bytes, high byte first. Types
`03` and `05` require offset zero and four bytes. They leave the base and
program counter unchanged. Use `run [addr]` to start execution.

The monitor checks the format, checksum and mapped address range before
writing. The mapper limits are 512 KiB for an autodetected 2-window RAM card,
1 MiB for an autodetected 4-window ROM/RAM card and 64 KiB without banking.
Installed RAM may be smaller.

After a rejected extended address, the monitor skips data until it gets a valid
address or EOF. At the prompt, `base <addr>` also clears this error. An active
segment base can fall inside a bank. End the paste or select a 64 KiB-aligned
base before starting the Z80.

## Execution and debugging

| Syntax | Behavior |
| --- | --- |
| `run [addr]` | Run at full speed. An address resets the Z80 and sets the start address. Omit it to resume. |
| `reset [addr]`† | Reset without entering the run loop. Defaults to address 0. |
| `debug [addr]`, `c`† | Start or continue debugger execution until a breakpoint or halt condition. An address resets and starts at that address. |
| `step [count]`, `s`† | Run in the debugger until the given number of address breakpoint matches, in decimal, default 1. To step by instruction, enter `break opfetch` first. With no address breakpoint set, the Z80 keeps running until a stop signal or the halt key. |
| `disasm <start> [end]` (`FEAT_DISASM`) | Disassemble memory using hex addresses. The default end is start plus `0Fh`. The end limits the start of the last instruction. |
| `bus` | Print a bus snapshot. |
| `break [type] [start] [end]` | Stop on a matching bus condition in the debugger. Use `break` alone to list address breakpoints, stop signals and the UART0 halt key. |
| `break <signal> [state]` | Stop when the selected signal is asserted during execution or debugging. HALT and RESET start enabled. INT and NMI start disabled. |
| `break key [value]` | Display or set the UART0 halt key. Use `^A` through `^_` (hex `01` through `1F`) or ASCII Delete (`^?` or `7F`). The default **Ctrl+]** appears as `^] (1D)`. Use `off` or `00` to disable the shortcut. |
| `watch [type] [start] [end]` | Print matching bus cycles or instructions in the debugger. Use `watch` alone to list address watches and signal reporting settings. |
| `watch <signal> [state]` | Report stops caused by the selected signal. Each signal has its own watch, off by default. |
| `clkdiv [divider]` | Display or set the decimal clock divisor 2–255. At 20 MHz, `clkdiv 4` selects 5 MHz. |
| `coleco <rom> [bios]` | Load BIOS at `0000h` and cartridge at `8000h`, then run with clock divisor 5 and reset stop. Default BIOS file is `COLECO.ROM`. |
| `bench [micro\|debug\|records\|bdos\|floppy\|report]`† (`FEAT_BENCHMARK`) | With no argument, [time port I/O and memory transfers] and start counting guest requests. [Use `micro` for bus and file operations, `debug` to reset and step the Z80, or `records`, `bdos` and `floppy` for file workloads]. Use `report` to stop counting and print dispatch times. |

Use `halt`, `reset`, `int` or `nmi` as the signal name. Omit the state to query
a setting and append `on` or `off` to change it.

| Signal | Stop execution | Report the stop |
| --- | --- | --- |
| HALT | `break halt on` | `watch halt on` |
| RESET | `break reset on` | `watch reset on` |
| INT | `break int on` | `watch int on` |
| NMI | `break nmi on` | `watch nmi on` |

For example, `break int on` stops on an asserted interrupt request, including
one from the guest timer. Add `watch int on` to print the reason. A signal
watch alone never stops the Z80. Address breakpoints print their reason only
when a watch of the same type covers the stopped address. Pressing the halt key
always returns quietly.

`break off` clears address breakpoints and leaves the stop signals and halt key
alone. `watch off` clears all address and signal watches.

Older scripts may use `haltkey` or `haltsig`. See [Update older scripts].

For address-based `break` and `watch` conditions use `memrd`, `memwr`, `iord`,
`iowr`, or `opfetch`. The handler also accepts `bus` and displays the range in
its status, but the current debugger loop has no matching `bus` event.
Addresses are hexadecimal. I/O conditions match the low eight address bits. An
`opfetch` condition matches the first byte of each instruction, including the
first prefix. Use `memrd` to match reads of later bytes as well.

| Arguments to `break` or `watch` | Effect |
| --- | --- |
| `type` | Match all addresses for that type. |
| `type start` | Match one address. |
| `type start end` | Match an inclusive address range. |
| `type off` | Clear the specified type. |
| `off` | Clear address breakpoints for `break`, or all watches for `watch`. |

- [Debugger commands]
- [Z80 debugger]

## Disk images and directory exports

A mounted image supplies a whole disk. An export makes a FAT directory
available as individual files. Image slots and exports use independent
drive letters.

- **Disk images.** `boot` requires `FEAT_SIMH_FLOPPY=1` and `romwbw` requires
  `FEAT_BLOCK_DISK=1` or `FEAT_SIMH_HDSK=1`. Any controller enables `mount` and `unmount`.
- **Directory exports.** Either standalone BDOS or CP/NET enables `share` and
  `unshare`. Standalone programs use the launch directory as `A:` and exports
  on `B:` through `H:`. CP/NET uses exports on `A:` through `H:`. Standalone
  launches start at user 0. Standalone programs can also find [support files on
  the monitor search path].

Close native FAT handles before mounting an image. Write-protected files and
volumes open read-only. `mount` requires an existing file. When you replace a
disk, the monitor closes the old image before opening and checking the new one.
If the old image fails to flush or close, the monitor stops the replacement.
Use a 77-track (`337,568`-byte) or 254-track (`1,113,536`-byte) 137-byte-sector
image for Altair or AltairZ80 floppies in slots A–H. Hard disks in A–H
(RomWBW / native block disks) and I–L (SIMH `FDh`) must have a nonzero length
divisible by 512. The monitor rejects standard 512-byte floppy sizes
(`368,640`, `737,280`, `1,182,720`, `1,228,800` or `1,474,560` bytes) to avoid
treating floppy images as hard disks. On I–L, an exact 8 MiB image defaults to AltairZ80 128-byte geometry and
other valid sizes default to 512-byte `FDh` sectors. Pass `128` or `512` to
override the default (for example, `mount I: HD.IMG 512` for an 8 MiB RomWBW
image on the SIMH build). Mode `128` requires an exact 8 MiB image on I–L.
Slots I–L map directly to CP/M `I:` through `L:` (HDSK units 0–3).
Each OS sees only the drives valid for its controller; other mounts appear
empty.
[Feature switches]

| Syntax | Behavior |
| --- | --- |
| `mount [drive filename [128\|512]]` | List mounted disk images by letter, FAT short filename and access mode, or mount an existing image. Slots A–H (0–7) accept floppies or RomWBW 512-byte block images; slots I–L (8–11, when `FEAT_SIMH_HDSK=1`) accept SIMH `FDh` hard disks (default: 8 MiB = 128-byte AltairZ80, other sizes = 512-byte). Append `128` (I–L, exact 8 MiB only) or `512` to override sector size. Each file can occupy only one slot. Drive letters accept an optional colon in either case. |
| `unmount <drive>` | Flush and close the image. Accepts the same letters and numbers as `mount`. |
| `boot <file> [file ...]` | Mount one to eight floppy images starting at `A:` (`A:`–`H:`), auto-mount `/SIMH/I.DSK` through `L.DSK` on unmounted `I:`–`L:` slots (when `FEAT_SIMH_HDSK=1`), and boot `A:`. Manual mounts on `I:`–`L:` take precedence; automatic RomWBW mounts are released. AltairZ80 images require `/SIMHBOOT.BIN`. Original Altair disks boot directly. The loader rejects 512-byte block images and unknown formats in `A:`. |
| `romwbw [file]` | Load and start a native RomWBW ROM with a matching control interface revision, or an `SBC_simh_z80ctrl` SIMH ROM (when `FEAT_SIMH_HDSK=1`). Defaults to `/ROMWBW/ROMWBW.ROM`. End the session before changing disk mounts. |
| `share [drive] [directory] [ro]` | List exports if no arguments. A single drive exports the current directory. A single directory exports it as `A:`. Drive takes `A`–`H`, optionally with a colon, or decimal 0–7. Append `ro` after an explicit drive and directory for a read-only export. |
| `unshare <drive\|all>` | Remove a directory export or all exports. |
| `bdosdbg [on\|off]`† | Display or change BDOS call and FCB tracing for standalone and exported drives (`FEAT_DEBUG_BDOS=1`). |

- [Run CP/M programs directly from the SD card]
- [AltairZ80 disk images]
- [RomWBW boot guide]
- [CP/NET file access]
- [Disk and CP/NET handlers]

### RomWBW disk images

Each time you run `romwbw`, the monitor checks `/ROMWBW/HD0.IMG` through
`HD7.IMG` for slots A–H (block disk units 0–7) when loading a native ROM.
For an `SBC_simh_z80ctrl` SIMH ROM, it checks `/ROMWBW/HD0.IMG` and `HD1.IMG`
for slots I–J (512-byte HDSK units 0–1). Switching between native `romwbw`, SIMH `romwbw` and `boot` unmounts automatic
images from the other ranges while keeping manual mounts. The ROM queries the
mounted images and registers usable hard disks with 512-byte sectors. Floppies
in A–H and hard disks in I–L appear as empty drives to native RomWBW without
warnings.

To use a different filename, mount it in the monitor before running
`romwbw`. A manual mount takes precedence over the numbered file in
that slot. Ctrl+] suspends execution and keeps the current mounts
locked. At the monitor, enter `reset` to end the session before replacing
a mount, then run `romwbw` again.

To upgrade a disk you already use, see [Update an existing disk].

## I/O and terminal

| Syntax | Behavior |
| --- | --- |
| `survey` | Report board revision, build options, detected memory, J4 I/O wait range, configured software peripherals, and probed hardware ports. |
| `in <port>`, `out <port> <byte> [byte ...]` | Read an I/O port or write one or more bytes to the same port. Port and bytes are hex. |
| `attach [unit r\|w\|rw uart0\|uart1\|none\|file]` | List ACIA attachments or connect unit 0–3. Use `r` for guest input, `w` for guest output or `rw` for both directions on a UART or `none`. Give each file its own direction. |
| `baud <uart> <rate>` | Set UART 0 or 1 to a decimal baud rate. Adjust the host terminal after changing UART0. |
| `ioxrd <selector>`†, `ioxwr <selector> <byte>`† | Read or write [IOX GPIO]. Selectors and data bytes are hexadecimal. See [IOX chip selection]. |
| `date [yy mm dd wd hh mm ss]` (`FEAT_RTC`) | Read the fitted RTC or set seven decimal fields using a valid calendar date, weekday 1–7, and 24-hour time. Partial argument lists display the clock and usage. |
| `screen [width] [height]` | Show or set console dimensions in decimal characters. Width 40–255 and height 24–255. |
| `cls` | Clear an ANSI terminal. |
| `ascii <byte> [byte ...]`† | Send hexadecimal character bytes to the console. |
| `esc <suffix> [suffix ...]`† | Send each suffix preceded by ESC. |
| `about [features]` | Show banner, credits, and licenses (with instructions to run `about features`), or list enabled compile-time `FEAT_*` options one per line. |
| `help [command]` | List visible commands and descriptions, or show usage and description for one command (including hidden aliases). |
| `quit` (host only) | Close the disk image and exit the [host monitor]. From a guest, press **Ctrl+]** or the configured halt key first. |

### IOX chip selection

Use `ioxwr 20 01` to select chip 1 and `ioxrd 20` to check the selection. This
reports the selected address even when the chip is absent. Use addresses 1–7.
Any other address disables access until you select a valid chip. The selection
applies only to these monitor commands. Guest programs name the chip in each
[control command].

| Function | Port A selector | Port B selector |
| --- | --- | --- |
| Direction (1 for output, 0 for input) | `21` | `22` |
| Read pins or write the output latch | `23` | `24` |
| Pull-ups (1 to enable) | `25` | `26` |

For example, `ioxrd 23` reads port A on the selected chip. These commands
accept only the chip selector `20` and the six GPIO selectors in the table.

### Peripheral survey

`survey` prints the system configuration in the order below:

1. **`Board:`** — revision, CPU clock, and optional git version.
2. **`IOX SPI masks:`** — printed when `IOX_SPI_MASKS` is defined.
3. **`Memory:`** — autodetected card type (`512K RAM (banked)`,
   `512K ROM/RAM (banked)`, `64K RAM (unbanked)`, or `none`).
4. **`I/O wait:`** — active J4 wait range (`none`, `00-3F`, `40-7F`, `80-BF`,
   `C0-FF`, or `00-FF`).
5. **`Software peripherals:`** — fixed emulated ports in numerical order.
   Devices whose quadrant is excluded by the active J4/`IOWAIT_RANGE` setting
   are marked `(disabled)`; detached ACIAs are marked `(unattached)`.
6. **`Hardware peripherals:`** — known and probed ports in numerical order: the
   autodetected banking card (`MEM_BANK_BASE`, default `78h` for 2-window 512K
   RAM or `78h–7Ch` for 4-window 512K ROM/RAM), autodetected TMS9918A video
   (`BEh–BFh` when present), and configured `SN76489_PORT` (when `FEAT_SN76489`
   is enabled). Any other port that reads as a value other than `FFh` is
   listed as `extern`.

| Device | Default ports (hex) |
| --- | --- |
| `z80ctrl` | 05 CTRL, 06 DATA (`CTRL_BASE`) |
| `floppy` | 08–0A for the optional 88-DISK controller (`DISK_BASE`) |
| `acia0`–`acia3` | 10–11, 12–13, 14–15, 16–17 (`ACIA_BASE`) |
| `msxkey` | A9–AA when `FEAT_MSX_KEY` is enabled (`MSX_KEY_BASE`) |
| `hdsk` | FD for the hard disk controller (`FEAT_SIMH_HDSK`) |
| `simh` | FE for the SIMH pseudo-device (`FEAT_SIMH_PSEUDO`) |

Software port bases are fixed at build time. To move a block, override
`CTRL_BASE`, `DISK_BASE`, `ACIA_BASE`, or `MSX_KEY_BASE` in `firmware/avr.ini`.
The bus probe can miss hardware that reads as `FFh`. Check the board addresses
and [J4 range] before relying on external hardware. Bundled guests use the
default addresses.

### Serial attachments

`attach` connects an emulated ACIA pair to a physical UART or FAT file. The
four pairs stay at fixed addresses (`ACIA_BASE + 2 * unit`); an unattached pair
falls through to external hardware or the pull-up value (`FFh`). Detaching the
last direction marks the unit `(unattached)` in `survey`. If `ACIA_BASE` falls
outside the active J4 I/O wait range, all four pairs are disabled at runtime
and marked `(disabled)` in `survey`. At startup ACIA0 connects to UART0
and the other three pairs are detached.

For example, use ACIA1 at `12h/13h` as a reader and punch with an existing
input file and a separate output file.

```text
attach 1 r INPUT.TXT
attach 1 w OUTPUT.TXT
attach
```

Input starts at the beginning and returns `1Ah` at EOF. Output appends,
creating the file if needed. Normal guest exit syncs output and leaves both
files open at their current positions. The listing shows basenames. Use
`attach 1 rw none` to close both or `attach 1 rw uart1` to connect both
directions to the auxiliary UART. The [SIMH tape commands] can replace ACIA1
file routes. A guest punch creates or truncates its file. Detach files before
editing or removing them on the card. Units sharing a UART share the same
receive queue and baud rate.

- [Port dispatch and survey]
- [Port handlers]
- [Hardware handlers]
- [Terminal handlers]

## Optional video and flash

Addresses, lengths, offsets, and byte values are hexadecimal.

| Syntax | Required definition | Behavior |
| --- | --- | --- |
| `tmsreg` | `FEAT_TMS9918` | Report TMS9918A registers. |
| `tmsdump [start] [end]` | `FEAT_TMS9918` | Dump video RAM. |
| `tmsfill <start> <end> <byte>` | `FEAT_TMS9918` | Fill video RAM. Also accepts `asc` and `desc`. |
| `tmslbin <addr> <file> [offset] [length]` | `FEAT_TMS9918` | Load binary data into video RAM. |
| `erase <addr\|all>` | `FEAT_SST_FLASH` | Erase a flash sector or the whole chip. Requires an autodetected 512K ROM/RAM card (`FEAT_BANKING=1`); prints an error otherwise. |
| `flash <addr> <file> [offset] [length]` | `FEAT_SST_FLASH` | Write binary data to SST flash. Requires an autodetected 512K ROM/RAM card (`FEAT_BANKING=1`); prints an error otherwise. |

- [Command table and build guards]

[monitor guide]: ../guides/monitor.md
[host monitor]: ../developer/host-monitor.md#start-the-monitor
[firmware installation]: ../guides/firmware-installation.md
[File handlers]: ../../firmware/src/file.c
[Path and wildcard helpers]: ../../firmware/lib/util/ffwrap.c
[Memory handlers]: ../../firmware/src/memory.c
[ZMODEM]: ../../firmware/lib/util/zmodem.c
[X/Ymodem]: ../../firmware/lib/util/xmodem.c
[Debugger commands]: ../../firmware/src/z80.c
[Z80 debugger]: ../../firmware/lib/bus/z80.c
[Feature switches]: ../guides/custom-firmware.md#select-firmware-features
[Run CP/M programs directly from the SD card]: ../guides/cpm-on-fat.md
[AltairZ80 disk images]: ../guides/altairz80-disk-images.md
[RomWBW boot guide]: ../guides/romwbw.md
[CP/NET file access]: ../guides/cpnet.md#share-sd-card-files-with-cpnet
[Disk and CP/NET handlers]: ../../firmware/src/cpm.c
[J4 range]: classic-jumpers.md#j4-io-wait-address
[Port dispatch and survey]: ../../firmware/lib/bus/io.h
[Port handlers]: ../../firmware/src/io.c
[Hardware handlers]: ../../firmware/src/hardware.c
[Terminal handlers]: ../../firmware/src/term.c
[Command table and build guards]: ../../firmware/src/cli_commands.h
[Update older scripts]: ../guides/sd-card.md#update-older-scripts
[`path`]: #files-directories-and-scripts
[monitor script]: ../guides/monitor.md#write-scripts
[Intel HEX record]: #intel-hex-records
[Minicom setup]: ../guides/monitor.md#send-from-minicom-with-zmodem
[Send SD files to Minicom]: ../guides/monitor.md#send-to-minicom-with-zmodem
[time port I/O and memory transfers]:
  ../developer/measuring-performance.md#time-bus-operations
[Use `micro` for bus and file operations, `debug` to reset and step the Z80, or `records`, `bdos` and `floppy` for file workloads]:
  ../developer/measuring-performance.md#time-debugger-operations-and-sequential-records
[support files on the monitor search path]:
  ../guides/cpm-on-fat.md#find-shared-utilities
[Update an existing disk]: ../guides/sd-card.md#upgrade-a-romwbw-disk
[IOX GPIO]: control-interface.md#external-expanders
[IOX chip selection]: #iox-chip-selection
[control command]: control-interface.md#external-expanders
[SIMH tape commands]: io-ports.md#simh-files-and-paper-tape
