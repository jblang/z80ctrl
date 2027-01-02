# Monitor enhancements

**Complete · 2027-01-01.** Implemented on branch `monitor-enhancements`
(`9789779`–`271b15f`) with full host checks and **Rev 4** hardware smoke and
live UART0 monitor verification passing. Archived under `complete/firmware/`.

## Outcome

- **Delivered:** MS-DOS `dir` and Unix `ls`/`ls -l` (wide 5-column and
  detailed, always-on paging via `dir /p` and `more`, optional sorting via
  `FEAT_DIR_SORT`), `attrib` + hidden `chmod` stub, `touch`, `copy`/`cp` with
  timestamp preservation and overwrite guards, typed `del`/`era`/`rm` vs.
  `rmdir`/`rd`, constant-stack `deltree`/`rm -r`/`copy /s`/`cp -r`
  (`FEAT_RECURSIVE` + `FEAT_FORCE_DELETE`), `pwd`/`cd`/`chdir` printing
  `Z:\...`, `df`, `sync` + automatic SD recovery, optional `vol`/`label`
  (`FEAT_VOL_LABEL`), `Z:<path>>` prompt, backslash display, `Z:`/`0:` FatFs
  volume mapping on `DRV_MMC=0` (reserving `C:` / `DRV_CFC=1` for future CF
  support), `help [command]` with explicit options, and `.Z8C`/`.SUB`/`.BAT`
  script args, `echo`/`pause`/`defecho`, and `FEAT_SCRIPT_FLOW`.
- **Final sizes:** `rev6` stock `101,994 B` flash (`77.8%`, `29,078 B` free) /
  `4,782 B` static SRAM (HEX SHA-256
  `91af01ee2adb92261a2ae6bc97d0bc135ee53ee96bcf429e10b676b9c8b08388`); `rev4`
  stock `101,300 B` flash (`77.3%`) / `4,779 B` static SRAM (HEX SHA-256
  `058466d6b9c08912156bb64fcb8412ea6d1c2600218d47cf735cbb23d9abe08d`).
- **Host & CI checks:** `pio run -e rev6 -e rev4`, 8-config `rev6` feature flag
  matrix, `pio run -e host -t check` (86 Python tests + C mocks),
  `pio run -e host -t integration`, `test_board.py` (61/61 after updating stale
  `share` backslash expectations in [checks.py] and [test_board.py]), and
  `docs/check_links.py` all passed.
- **Rev 4 hardware checks (`271b15f`, run `20270101-173836-636756749`):**
  Uploaded `rev4` (`ae5a369ac042489328fda5a0a7399867bf751f16bb8b0baa91b674d7ba29a797`)
  to `/dev/ttyUSB0` with card `REV6 E94E-A264 216c4545b0c2`. `run_board.py run`
  passed all 13 checks (`UART0 passed in 255.181 s`): slice 0 K→A `3.6129 s`
  (`4,606 B/s`, repeat `3.6137 s`), A→K `3.1746 s` (`5,242 B/s`, repeat
  `3.1553 s`); slice 3 K→A `2.0344 s` (`8,179 B/s`, repeat `2.0062 s`), A→K
  `1.1753 s` (`14,158 B/s`, repeat `14,246 B/s`); `MD0` slice 0 `2.8444 s` and
  slice 3 `2.2254 s`. Live UART0 monitor spot-checks passed for `pwd` (`Z:\`),
  `cd`, `df` (`7623084 KiB total, 180268 KiB used, 7442816 KiB free`), `dir`,
  `dir /w`, `dir /o-s`, `ls`, `ls -l`, `ls Z:\`, `dir C:\` (`invalid drive
  number`), `help`, `help dir`, `chmod`, `echo`, `defecho`, `sync`, `mkdir`,
  `cd Z:\_MONTEST`, `touch`, `attrib +r`/`-r`, `copy /s Z:\_MONTEST
  Z:\_MONCPY`, `deltree` (`(y/N)` confirmation), and clean `ls /`.
- **Verification limits / follow-ups:** Physical Rev 6 live card-swap and
  empty-socket boot/brownout spot-checks were not run on Rev 6 hardware (the
  connected bench board is Rev 4; recovery paths are covered by host mocks and
  Rev 4 smoke/monitor checks passed). `doxygen` and `mkdocs` are not installed
  locally, and reconciling the `help <command>` line in [repository-review.md]
  remains optional.

## Original plan

Starting from `a8ca0ac` (design finalized at `cca379e`), bring FatFs file,
volume, and script management into the monitor rather than shipping redundant
CP/M wrappers (`ZXD.COM`, `FILEATTR.COM`, `COPY.COM`, and their `.CFG` files)
under `/TOOLS/` in the [SD card software distribution]. Reusable primitives
live in [ffwrap.c] behind thin `cli_*` wrappers in [file.c], with familiar
Windows (`/`) and Unix (`-`) command variants kept minimal, low-flash, and
practical for z80ctrl rather than attempting full DOS or Unix parity.

**Observable result.** From the `Z:<path>>` monitor prompt, users can inspect
MS-DOS `dir` or Unix `ls` listings (wide 5-column or detailed, with paging and
optional sorting), view and edit FAT attributes, update timestamps, copy files
and directory trees (`copy /s`, `cp -r`) with preserved timestamps and
optional overwrite, delete files, empty directories, or trees safely, check
free space, sync and swap the SD card with automatic remount, optionally
manage volume labels, query `help [command]`, and run parameterized
`.Z8C`/`.SUB`/`.BAT` scripts with basic CP/M `DO`-style control flow—all
within Rev 6 flash and SRAM budgets.

## Scope

| Area | Disposition | Summary |
| --- | --- | --- |
| FatFs wrappers & CLI | In scope | Reusable `ffw_*` primitives in [ffwrap.c] / [ffwrap.h] with thin `cli_*` wrappers in [file.c] for syntax, formatting, and prompts. |
| Prompt, paths & help | In scope | `Z:<path>>` prompt, `/` and `\` accepted on input, `\` displayed across the monitor UI, `/switch` vs. `/path` disambiguation on Windows-variant commands, and `help` (`command\tdescription`) plus `help <command>` with explicit options. |
| File & volume commands | In scope | MS-DOS `dir` and Unix `ls`/`ls -l`, `type`/`cat` and paged `more`, `attrib` plus hidden `chmod` stub, `touch`, `copy`/`cp` (including recursive `/s`/`-r`), typed `del`/`era`/`rm` and `rmdir`/`rd`, `deltree` (directories only), `pwd`, `cd`/`chdir`, `df`, SD `sync` and automatic card-swap recovery, and optional volume labels. |
| `.Z8C` scripting | In scope | Treat `.SUB` and `.BAT` the same as `.Z8C` in lookup (`.COM` → `.PRG` → `.Z8C` → `.SUB` → `.BAT` per directory; `AUTOEXEC.Z8C` stays the boot script). Positional parameter expansion (`$0`–`$9`, `%0`–`%9`), `echo`, `pause`, `defecho [on\|off]` (default `off`), script-only `echo_on`/`echo_off`, `rem`/`;` comments, and optional `do`, `:label`, `goto`, single-line `if`, and `exit`/`return`. |
| Feature flags | In scope | Five targeted flags in [emulation_config.h] (`FEAT_DIR_SORT`, `FEAT_RECURSIVE`, `FEAT_FORCE_DELETE`, `FEAT_VOL_LABEL`, `FEAT_SCRIPT_FLOW`), exposed via `cli_features` in [cli.c], wired into `firmware/Doxyfile`, `docs/audit_doxygen.py`, and `firmware/test/host_cases.py`, and documented in [avr.ini] and [custom-firmware.md]. |
| Verification & docs | In scope | Host unit/integration tests, conditional builds, Rev 6 size deltas, disposable-card spot-checks (including physical card swap), and user/reference doc updates. |
| Destructive / heavy FatFs | Out of scope | `f_mkfs` / `f_fdisk` (destructive and heavy in flash), `f_expand`, and `f_truncate`. |
| `copy` verify (`/v`) | Out of scope | Omitted to keep `copy`/`cp` lean (timestamp preservation and overwrite only). |
| Full POSIX `chmod` | Out of scope | POSIX `+r` conflicts with FAT `AM_RDO`; provide only a hidden `chmod` stub directing users to `attrib`. |
| Extra `.Z8C` syntax | Out of scope | `shift`, multi-line `if`/`else`/`endif` blocks, and `if error` status tracking. |
| Native `.PRG` candidates | Out of scope | Search, diff, and reporting utilities (`FIND`, `COMPARE`, `TREE`, `HEXDUMP`) remain candidates for Phase 3 of the [SD card software distribution]. |
| CP/M `PIP` pipelines | Out of scope | Text-filter pipelines (`[T8]`/`[U]`/`[Z]`, `RDR:`/`PUN:`/`LST:`). |

## Design

### Architecture and CLI conventions

- **Layering:** Keep generally usable filesystem operations in [ffwrap.c] /
  [ffwrap.h] (`ffw_copy`, `ffw_copy_tree`, `ffw_chmod`, `ffw_touch`,
  `ffw_deltree`, file-only and directory-only delete helpers, `ffw_getfree`,
  `ffw_getlabel`/`ffw_setlabel`, `ffw_sync`). Keep option parsing, formatting,
  and prompts in [file.c], with automatic stale-handle recovery wired into
  volume-change checks in [cli.c].
- **Prompt and path separators (no upstream FatFs patch):** Show `Z:<path>>`
  as the monitor prompt. Keep FatFs and `f_getcwd()` using `/` internally,
  accept both `/` and `\` everywhere on input (including `resolve_absolute()`
  in [ffwrap.c]), and convert to `\` only at monitor display boundaries
  (`Z:\>`, `dir`, `pwd`, `path`, `share`, etc.).
- **`/switch` vs. `/path` disambiguation:** On Windows-variant commands, bare
  `/`, tokens containing a second separator (`/` or `\`), `.`, or wildcards
  (`*`, `?`), and non-matching `/NAME` tokens stay paths. Only tokens matching
  that command's known switches parse as switches. Optional `--` ends switch
  parsing, and `\` paths are always unambiguous.
- **Zero-match wildcards:** `ffw_iterate()` reports `file not found` when a
  pattern matches zero entries.
- **`help` and explicit options:** With `FEAT_HELP_DESCRIPTIONS=1`, bare
  `help` lists visible commands as `command\tdescription`. `help <command>`
  looks up any command (including hidden aliases) and prints
  `command <usage>\ndescription` (omitting empty usage or empty description
  lines). [cli_commands.h] lists explicit `dir` and `ls` switches conditional
  on `FEAT_DIR_SORT`, and describes them as DOS format and Unix format.

### File and volume commands

| Area | Windows (`/`) | Unix (`-`) | FatFs API | Feature flag | Behavior |
| --- | --- | --- | --- | --- | --- |
| Listing | `dir` (`/w`, `/a`, `/p`, `/o[:][-]n\|e\|s\|d\|g`) | `ls` (`-l`, `-a`, `-S`, `-t`, `-r`, `-U`) | `f_findfirst`/`next`, `f_getfree` | Core & `/p` always-on; sorting behind `FEAT_DIR_SORT` | `dir` defaults to MS-DOS format (`Directory of Z:\...` header, volume label/serial when `FEAT_VOL_LABEL=1`, 8+3 split names, `<DIR>` or size, `MM-DD-YY` 12-hour `a`/`p` time, no attributes, `file(s)`/`dir(s)`/`KiB free` footer), sorted by name when `FEAT_DIR_SORT=1`. `ls` defaults to wide, sorted by name when `FEAT_DIR_SORT=1`, with no footer. `ls -l` uses Unix-style rows (`drhsa`, size, ISO `YYYY-MM-DD HH:MM`, filename, no footer). Both hide `AM_HID`/`AM_SYS` unless `/a`/`-a`. Wide modes show 5 columns per 80-column row, appending `/` on `ls` and wrapping `[NAME]` on `dir /w`. |
| View | `type`, `more` | `cat`, `more` | `f_open`/`read` | Always-on | Display files; `more` pauses every `screenheight` lines via the shared paging/keypress-wait helper (sharing `cli_type`). |
| Navigation | `cd`, `chdir` (0 args prints cwd) | `pwd` | `f_chdir`, `f_getcwd` | Always-on | Print cwd as `Z:\...`; change directory accepting `/` and `\`. |
| Copy | `copy` (`/s`, `/y`) | `cp` (`-r`/`-R`, `-f`) | `f_open`/`read`/`write`, `f_stat`, `f_utime`, `f_mkdir` | Always-on (`/s`, `-r`/`-R` behind `FEAT_RECURSIVE`) | Preserves source `fdate`/`ftime` via `f_stat` + `f_utime` after `f_close(&fdst)`. Overwrite is guarded by `fat_guard_mutation()`. With `FEAT_RECURSIVE=1`, `/s` and `-r`/`-R` copy directory trees using constant stack space (`ffw_copy_tree()`), copying files into existing destination directories and refusing self/descendant copies. |
| Delete | `del`, `era` (files); `rd` (empty dirs) | `rm` (files; `-r`/`-R` recursive); `rmdir` (empty dirs) | `f_unlink` | Always-on (`rm -r` behind `FEAT_RECURSIVE`) | `del`/`rm` reject directories (unless `rm -r`); `rmdir`/`rd` reject non-directories. |
| Recursive delete | `deltree` (`[/y]`) | `rm -r`/`-R` (`[-f]`) | `f_opendir`/`readdir`/`unlink` | `FEAT_RECURSIVE` (`/y`, `-f` behind `FEAT_FORCE_DELETE`) | Iterative constant-stack post-order deleter (~250 B stack at any depth), `fat_guard_mutation()` per entry, stops on `AM_RDO`, prompts `(y/N)`. `deltree` accepts directories only; `rm -r` accepts files or directories. |
| Attributes | `attrib` (`+r/-r/+h/-h/+s/-s/+a/-a`, view mode) | `chmod` (hidden stub) | `f_chmod` | Always-on | `attrib [path]` prints `drhsa` attributes and path with no trailing `\`; modify mode is guarded by `fat_guard_mutation()`. Hidden `chmod` prints `use attrib`. |
| Timestamps | — | `touch` | `f_open`, `f_utime` | Always-on | Create an empty file if missing, or stamp `get_fattime()` via `f_utime`. |
| Free space | (`dir` footer) | `df` | `f_getfree` | Always-on | Display volume total, used, and free space in KiB (32-bit math up to 4 TiB). |
| Sync | `sync` | `sync` | `f_sync`, `CTRL_SYNC` | Always-on | Flush dirty floppy/block images (`simh_image_sync_all(true)`), cached BDOS writers (`bdos_close_cache()`), open native FAT handles, file-backed ACIA outputs, and issue `CTRL_SYNC` without ending a suspended session, unmounting images, or dropping shares. |
| Volume label | `vol`, `label` | — | `f_getlabel`, `f_setlabel` | `FEAT_VOL_LABEL` (`FF_USE_LABEL`) | Display or set FAT volume label and serial number (also shown in the `dir` header). |

- **`dir` / `ls` sorting (`FEAT_DIR_SORT`) and paging:** Use a transient
  stack-local bounded entry buffer (`DIR_SORT_MAX = 192`, ~22 B/entry, 0 B
  static SRAM) and an iterative Shell sort (avoids linking avr-libc
  `malloc`/`free` and `qsort`). Fall back to unsorted streaming when a
  directory exceeds the cap. `/p` (DOS `dir`) and `more` paging are
  always-on, pause every `screenheight` lines, and share
  `term_wait_key()`/`term_page()` with `pause`. When `FEAT_DIR_SORT=0`, `dir`
  and `ls` stream in FAT order.
- **Constant-stack recursive helpers (`FEAT_RECURSIVE`):** Keep path buffers
  (`128 B` each) in `ffw_deltree()` / `ffw_copy_tree()` and avoid recursion
  so stack usage stays bounded at any directory depth. `ffw_deltree()` refuses
  root, cwd, and ancestors of cwd, and stops on `AM_RDO` or active guards.
  `ffw_copy_tree()` keeps a 16-entry `uint16_t skip[16]` cursor, preserves
  empty directories, handles copying a file into an existing directory, and
  refuses copying a directory into itself or any descendant.
- **`sync` and automatic SD recovery on Rev 6:** Rev 5/6 boards and the
  Adafruit breakout omit `SDEN` (socket power control) and `/SDCD` (card
  detect) — see [classic-design.md] and [mmc.c]. `sync` flushes all dirty
  buffers before power-off or live card removal without breaking an active
  session; recovery after a card swap or unresponsive I/O failure requires no
  explicit `remount` or `eject` command:
  - In [mmc.c], set `Stat |= STA_NOINIT` on any unresponsive card I/O failure
    (`select()` timeout or `send_cmd()` returning `0xFF`) and on entry to
    `mmc_disk_initialize()` (so a failed init after a prior mount leaves the
    drive uninitialized instead of appearing ready when `ty == 0`).
  - Retry `send_cmd(CMD0, 0)` (up to 5 attempts with dummy clocks at
    `FCLK_SLOW()`) so both newly inserted cards (native SD mode) and unremoved
    cards (already in SPI mode with no `SDEN` power cycle) reset reliably to
    Idle (`0x01`).
  - Before dispatching a monitor command when `!(Stat & STA_NOINIT)`, issue a
    fast `CMD13` (`SEND_STATUS`, `< 50 µs`, mandatory in SD/MMC SPI mode); a
    pulled or freshly inserted card (in native SD mode) returns `0xFF`.
  - On `CMD13` failure (or `STA_NOINIT` already set), drop stale in-RAM
    disk-image, share, BDOS-cache, native-FAT, and file-backed ACIA state
    without flushing writes to the card (FatFs `validate()` also rejects
    stale `FIL` objects once `fs->id` increments), set `Stat |= STA_NOINIT`,
    and let FatFs `mount_volume()` / `mmc_disk_initialize()` mount the new
    card (printing `SD card remounted` when a card is present). Leaving
    `Stat |= STA_NOINIT` when the socket is empty ensures non-SD commands
    incur zero delay until a card is inserted, including after an
    empty-socket boot.

### `.Z8C` scripts

| Feature | Syntax | Flag | Behavior |
| --- | --- | --- | --- |
| Invocation & args | `<script>[.Z8C\|.SUB\|.BAT] [args...]` | Always-on | `find_in_path()` in [cli.c] tries `.Z8C`, `.SUB`, and `.BAT` (after `.COM` and `.PRG`) per directory and dispatches all three to `cli_exec()`; `AUTOEXEC.Z8C` remains the boot script. Expands `$0`–`$9` and `%0`–`%9` (`$$`/`%%` literal, empty if unset); replaces `"scripts take no arguments"`. |
| Echo, pause & comments | `echo [text...]`, `pause [text...]`, `rem [text...]`, `;...` | Always-on | Normal commands usable interactively and in scripts: `echo` and `pause` share `cli_echo()` printing arguments verbatim (or blank); `pause` waits for a keypress (via the helper shared with `dir /p` and `more`) before printing the final newline. `rem` and `;` (with or without following space) are comments. |
| Script echo | `defecho [on\|off]`, `echo_on`, `echo_off` | Always-on | `defecho` queries or sets the default script echo state (initially `off`, 1 B static SRAM). `echo_on` and `echo_off` are script-only overrides inside `cli_exec()`, initialized from `defecho` on entry and restored when a nested script returns. |
| Control flow | `do <script> [args...]`, `:label`, `goto <label>`, `if`, `exit`/`return` | `FEAT_SCRIPT_FLOW` | Single-line `if [not] exist <path> <cmd>` and `if [not] <a> == <b> <cmd>` (plus `!=`). |

- **Label vs. Intel HEX:** Handle `:label` inside `cli_exec()` before
  `cli_dispatch()`, requiring labels to start with `[A-Za-z_]` so Intel HEX
  records (`:10...`, `:00000001FF`) in [cli.c] still dispatch normally.
- **Script-only vs. general commands:** Handle `echo_on`, `echo_off`, `:label`,
  `goto`, and `exit`/`return` solely inside `cli_exec()` (not in
  [cli_commands.h]), keeping `help` clean and saving ~150 B flash; `echo`,
  `defecho`, `rem`, `;`, `do`, and `pause` work anywhere.
- **`if` string comparisons:** Compare raw tokens case-insensitively
  (`==`/`!=`), so DOS-style quoted empty-argument checks
  (`if "$1" == "" goto usage`) work without a separate quote parser.
- **Zero-RAM `goto`:** Rewind with `f_lseek(&fil, 0)` and scan lines reusing
  `buf` (0 B label-table RAM).
- **Stack bounds:** Pass positional arguments as a `char* args[10]` slice
  (20 B) alongside `script[MAXBUF]`, expand lines in a `NOINLINE` helper, and
  cap script nesting depth at `4` (`SCRIPT_MAX_DEPTH`).

## Feature flags and measured `rev6` sizes

Measured on ATmega1284P (`131,072 B` flash, `16,384 B` SRAM). Baseline
snapshot `scratch/monitor-enhancements/before` (`5ddaf70`) has HEX SHA-256
`63d4aca4dfbf1cc76c7c837ce7dbf6fa52dde04f70b43d6be3b4dcf026ad101b`. Pre-polish
stock snapshot `scratch/monitor-enhancements/final-ddaddf2` (`ddaddf2`) was
`103,316 B` flash / `4,772 B` SRAM (HEX SHA-256
`1837904b0b0f369f9dbbaf2d5282d594431ded0d5c49cff0dd9d2dd664b8bcd2`). The
tables below reflect `3da77a7` (`102,058 B` flash / `4,782 B` SRAM, HEX
SHA-256 `56eeb5f4146983d6ee32b59c15c3ea7284dd68091c15fc7055fdd504ef8321eb`),
combining the code-sharing and flash-reclamation pass (`7ea5b33`, `101,838 B`
flash / `4,770 B` SRAM) with FatFs named volume `Z:` mapping for the SD card
(`FF_STR_VOLUME_ID=1`, `FF_VOLUME_STRS="Z"`, leaving `C:` / `DRV_CFC=1` for
future CF support). Printing `Z:` in `cli_pwd()` adds `+16 B` flash (`0 B`
SRAM), bringing stock `rev6` to **`102,074 B`** flash (`77.9%`, **`28,998 B`**
free; HEX SHA-256
`d3ab49ce09faca1f77493a21dca92bd684a044edd22a11a2bfa07bd1070a0c3f`). Removing
`type /p`, `cat -m`, and `ls -m` saved `80 B` flash (`0 B` SRAM), bringing
stock `rev6` to **`101,994 B`** flash (`77.8%`, **`29,078 B`** free; HEX
SHA-256 `91af01ee2adb92261a2ae6bc97d0bc135ee53ee96bcf429e10b676b9c8b08388`).

### Build configurations (optimized working tree vs. baseline `5ddaf70`)

| Configuration | Flash | vs. Baseline | vs. Stock | Static SRAM | vs. Baseline |
| --- | ---: | ---: | ---: | ---: | ---: |
| Baseline (`5ddaf70`, `before`) | `89,760 B` | — | — | `4,770 B` | — |
| All flags off (`DIR_SORT=0`, `RECURSIVE=0`, `SCRIPT_FLOW=0`) | `96,870 B` | `+7,110 B` | `-5,188 B` | `4,782 B` | `+12 B` |
| Stock (`DIR_SORT=1`, `RECURSIVE=1`, `SCRIPT_FLOW=1`) | `102,058 B` | `+12,298 B` | `0 B` | `4,782 B` | `+12 B` |
| All flags on (`FORCE_DELETE=1`, `VOL_LABEL=1`) | `103,506 B` | `+13,746 B` | `+1,448 B` | `4,800 B` | `+30 B` |

Stock `rev6` leaves **29,014 B** flash free (`77.9%` of `131,072 B`). All
flags on leaves **27,566 B** flash free (`79.0%`). Removing `strtoul()` dropped
avr-libc's 2-byte `errno` (offsetting `media_state` + `script_state`);
enabling `FF_STR_VOLUME_ID=1` with `Z:` path prefixes adds `+12 B` in `.data`
(`VolumeStr`, `"Z"`, `"Z:"`, `"Z:/"`), and `FEAT_VOL_LABEL=1` adds `+18 B` from
FatFs `badchr`.

### Feature flags and isolated `rev6` deltas

| Flag | Default | Measured Flash | Static SRAM | Transient stack | Gates |
| --- | :---: | ---: | ---: | ---: | --- |
| `FEAT_DIR_SORT` | `1` | `+1,360 B` | `0 B` | ~4.2 KB | `dir`/`ls` Shell sort, `/o...`, `-S`/`-t`/`-r`/`-U`, default name sort, and streaming fallback |
| `FEAT_RECURSIVE` | `1` | `+2,452 B` | `0 B` | ~250–300 B | `ffw_deltree`, `ffw_copy_tree`, `deltree`, `rm -r`/`-R`, `copy /s`, `cp -r`/`-R`, `(y/N)` prompt |
| `FEAT_SCRIPT_FLOW` | `1` | `+1,368 B` | `0 B` | ~40 B | `do`, single-line `if` (`exist`, `==`/`!=`, `not`), `goto`, `:label`, `exit`/`return` |
| `FEAT_FORCE_DELETE` | `0` | `+40 B` | `0 B` | 0 B | `deltree /y` and `rm -f` confirmation bypass (requires `FEAT_RECURSIVE`; `copy /y` and `cp -f` stay always-on) |
| `FEAT_VOL_LABEL` | `0` | `+1,410 B` | `+18 B` | ~50 B | `FF_USE_LABEL` in [ffconf.h], `vol`, `label`, and `dir` header label/serial lines |

### Flash breakdown by command and subsystem (`rev6` vs. baseline `5ddaf70`)

Computed from ELF symbol deltas between `before/firmware.elf` (`89,760 B`) and
stock `firmware.elf` (`102,058 B`). Because GCC LTO inlines helpers (for
example, much of `FEAT_SCRIPT_FLOW` lands inside `cli_exec()`, and
`FEAT_DIR_SORT` option parsing lands inside `parse_dir_dos_opt()` / `cli_dir()`),
use the **isolated flag** table above for exact build-time flag savings.

| Command / Subsystem | Symbol Delta | Notes |
| --- | ---: | --- |
| `recursive copy/delete` (`FEAT_RECURSIVE`) | `+2,056 B` | `copy_tree_run`, `ffw_copy_tree`, `deltree_run`, `ffw_deltree`, `run_deltree`, `cli_deltree`, path guards |
| `dir` / `ls` core | `+2,010 B` | `print_dir_entry`, `cli_dir`, DOS header, option callbacks, `print_attrs` |
| Scripts core (`.Z8C`/`.SUB`/`.BAT`, `echo`/`pause`/`defecho`) | `+1,834 B` | `cli_exec` (includes inlined flow helpers), `expand_script_line`, `find_in_path`, `cli_echo`, `cli_defecho` |
| `help`, command table, option parser & `ffw_check` | `+1,166 B` | `cli_commands` (`+732 B`), `cli_help`, `parse_opts_core`/`parse_flag_opts`, `ffw_check` |
| `dir` / `ls` sorting (`FEAT_DIR_SORT`) | `+944 B` | `dir_run_sorted`, `dir_cmp`, `dir_ext` (isolated flag total is `+1,360 B`) |
| PROGMEM `__c*` string literals | `+779 B` | Shared/anonymous `PSTR()` text across commands and diagnostics |
| `sync` & auto-remount (`CMD13`/`CMD0`) | `+776 B` | `check_media`, `cli_sync`, `acia_sync`, `xmit_datablock` |
| `df` & `dir` free space | `+720 B` | `f_getfree` (`+434 B`), `cli_df` (`+286 B`) |
| `pwd` / `cd` / path, `Z:` volume & `Z:<path>>` prompt | `+684 B` | `resolve_absolute`, `cli_pwd`, `ffw_print_path`, `ffw_splitpath`, `get_ldnumber`, `searchpath_set`, `cli_loop` |
| `attrib` & `chmod` stub | `+498 B` | `cli_attrib`, `attrib_show`, `attrib_apply`, `ffw_chmod` |
| `copy` / `cp` core | `+402 B` | `cli_copy`, `f_copy` (`f_utime` counted under `touch`) |
| `type` / `cat` / `more` & paging | `+396 B` | `cli_type`, `term_page`, `term_wait_key` |
| `del` / `era` / `rm` / `rmdir` core | `+328 B` | `cli_del`, `delete_typed`, `ffw_delete*`, `iterate_paths` |
| `touch` | `+310 B` | `cli_touch`, `ffw_touch`, `f_utime` (`+144 B`) |
| Script flow (`FEAT_SCRIPT_FLOW`) | `+226 B` | Non-inlined `cli_do`, `next_script_tok` (isolated flag total is `+1,368 B`) |
| Other / LTO code motion | `-495 B` | `bdos_share`, `write_timestamp`, `z80_end_session`, `breakwatch`, trampolines |
| Whole-firmware reclamation | `-718 B` | Dropped `strtoul` (`-512 B`), `parse_hex_err` duplicates (`-200 B`), `skip_strings`, `isxdigit`, `strcat`, error strings |
| **Named symbol sum** | **`+11,916 B`** | |
| Unattributed / `.data` & alignment remainder | `+382 B` | Includes `+12 B` `.data` for `Z:` volume strings; reconciles to exact flash delta |
| **Actual stock `rev6` delta** | **`+12,298 B`** | `89,760 B` → `102,058 B` (`+12 B` static SRAM) |

Disabled-by-default flags add `+40 B` (`FEAT_FORCE_DELETE`) and `+1,410 B` /
`+18 B` SRAM (`FEAT_VOL_LABEL`, `cli_label`, `ffw_getlabel`, `cli_vol`,
`dir_alloc`) when enabled individually.

## Milestones and acceptance checks

1. **Baseline measurement (done, `5ddaf70`):** Recorded stock Rev 6 baseline
   with `docs/review.py size` (`89,760 B` flash, `4,770 B` static SRAM).
2. **Path conventions and shared helpers (done, `9789779`):** Updated
   `resolve_absolute()`, added `ffw_print_path()`, `pwd`, 0-arg `cd`/`chdir`,
   and `parse_unix_opts()`/`parse_dos_opts()` with `/path` disambiguation and
   `--`.
3. **`dir` and `ls` enhancements (done, `fa2a9f4`):** Implemented wide and
   detailed listing modes, hidden/system filtering (`/a`/`-a`), always-on
   paging (`/p`, `-m`, `more`) via `term_wait_key()`/`term_page()`,
   `ffw_getfree()`, and `FEAT_DIR_SORT=1` Shell sort with overflow streaming
   fallback (`93,930 B` flash, `4,770 B` SRAM).
4. **Core file and volume commands (done, `e8dd0d0`):** Implemented `attrib`
   and hidden `chmod` stub, `touch`, `copy`/`cp` timestamp preservation and
   overwrite guards, typed `del`/`era`/`rm` vs. `rmdir`/`rd`, `df`, `sync`,
   zero-match `file not found`, and automatic SD recovery (`CMD13`/`CTRL_PROBE`,
   `STA_NOINIT`, `CMD0` retry, non-writing stale-handle drop; `97,054 B` flash,
   `4,771 B` SRAM).
5. **Flagged recursive delete and volume labels (done, `aaff5c0`):** Added
   feature flags (originally named `FEAT_DELTREE`), `FEAT_FORCE_DELETE`,
   `FEAT_VOL_LABEL`, and `FEAT_SCRIPT_FLOW`, constant-stack `ffw_deltree()`,
   `deltree`/`rm -r` with `(y/N)` confirmation and `AM_RDO`/cwd/root guards,
   and `vol`/`label` (`98,406 B` flash, `4,771 B` SRAM).
6. **`.Z8C` script enhancements (done, `e1ca100`):** Extended `find_in_path()`
   to `.Z8C`/`.SUB`/`.BAT`, added `echo`/`pause`/`defecho`/`rem`/`;`,
   `$0`–`$9`/`%0`–`%9`/`$$`/`%%` expansion, script-only `echo_on`/`echo_off`,
   depth cap `4`, and `FEAT_SCRIPT_FLOW` (`do`, `:label`, `goto`, single-line
   `if`, `exit`/`return`; `101,128 B` flash, `4,772 B` SRAM).
7. **Docs and initial Rev 6 sizes (done, `4fc8fc2`):** Updated
   [monitor-commands.md], [monitor.md], [custom-firmware.md], and [sd-card.md],
   and removed `DF.PRG` from Phase 3 candidates in
   [SD card software distribution].
8. **Post-implementation refinements (done, `5d33945`–`ddaddf2`):**
   - `5d33945` — Shortened monitor prompt from `z80ctrl:` to `Z:<path>>`
     (`101,122 B` flash, `-6 B`).
   - `8c0ba98` — Removed trailing `\` on detailed directory rows; wide `ls`
     appends `/`, wide `dir /w` wraps `[NAME]`, 5 columns per 80-column row
     (`101,220 B` flash).
   - `ef0e029` — Formatted `dir` as MS-DOS (header, 8+3 split names, `MM-DD-YY`
     12h time, `file(s)`/`dir(s)`/`KiB free` footer), `ls -l` as Unix
     (`drhsa`, size, ISO date/time, name), removed `ls` item-count footer, and
     sorted both `dir` and `ls` by default when `FEAT_DIR_SORT=1`
     (`101,748 B` flash).
   - `ecc6962` — Restricted `deltree` to directories only while keeping `rm -r`
     accepting files or directories (`101,800 B` flash).
   - `1c0f345` — Removed trailing attributes column from MS-DOS `dir` rows
     (folding `d` back into `print_attrs()`) and removed trailing `\` from
     `attrib` directory rows (`101,722 B` flash).
   - `61a1520` — Renamed `FEAT_DELTREE` to `FEAT_RECURSIVE` and added
     constant-stack `ffw_copy_tree()`, `copy /s`, and `cp -r`/`-R`
     (including single-file-into-directory copies and self/descendant refusal;
     `103,256 B` flash).
   - `ddaddf2` — Changed bare `help` to `command\tdescription`, added
     `help <command>` printing `command <usage>\ndescription` (including hidden
     aliases), listed explicit `dir`/`ls` options conditional on
     `FEAT_DIR_SORT`, and changed their descriptions to DOS/Unix format
     (`103,316 B` flash, `4,772 B` SRAM).
9. **Final verification and Rev 6 hardware spot-checks (software/host done;
   hardware pending):** Applied a code-sharing, size, and speed pass over
   `ddaddf2` (`7ea5b33`): code sharing (`parse_opts_core`/`parse_flag_opts`,
   shared tree helpers, `clust_to_kib`, `dir_state_t.col`, direct Shell sort
   with deduplicated emit loop, `cli_type` 128 B buffer and merged paging
   branch, packed script directive table, fast-path `expand_script_line`,
   shared `read_script_line`, single `cli_check_media_after()` exit) plus
   whole-firmware flash reclamation (replaced `strtoul()`/`errno` in
   `strutil.c` and `xmodem.c`, moved `parse_hex`/`parse_dec`/`*_err`
   out-of-line, unified `ffw_check()`, `ffw_del_err()`, `ffw_del_type_err()`,
   `delete_typed()`, and `check_media()`, dropped `puts()` and
   `strncasecmp_P()`, compacted `print_attrs()`/`print_dir_entry()` date math
   and `parse_dir_dos_opt()`, narrowed `skip_strings()` to `uint8_t`, and
   deduplicated `line_too_long()`, `path_too_long_error()`,
   `simh_invalid_drive_error()`, and `FR_NO_FILE`). Enabled FatFs named volume
   `Z:` (`FF_STR_VOLUME_ID=1`, `FF_VOLUME_STRS="Z"`) pointing to `DRV_MMC=0`
   (leaving `C:` / `DRV_CFC=1` for future CF support) with `Z:`/`0:` support in
   `resolve_absolute()`, `ffw_splitpath()`, `join_path()`, and
   `searchpath_set()` (`3da77a7`, `102,058 B` flash / `4,782 B` SRAM). Added
   `Z:` prefix to `cli_pwd()` (`271b15f`, `+16 B` flash, `0 B` SRAM; stock
   `rev6` `102,074 B` flash / `4,782 B` SRAM, `rev4` `101,380 B` flash /
   `4,779 B` SRAM). Fixed stale `share` backslash expectations in [checks.py]
   and [test_board.py] (61/61 passing). Passed `host -t check`,
   `host -t integration`, `docs/check_links.py`, `git diff --check`, and **Rev
   4** hardware verification (`run_board.py run` `20270101-173836-636756749`:
   `UART0 passed in 255.181 s`, plus live UART0 monitor spot-checks; see
   **Outcome**). A follow-up removed `type /p`, `cat -m`, and `ls -m` (keeping
   `dir /p` and `more`), saving `80 B` flash (`0 B` SRAM) and bringing stock
   `rev6` to `101,994 B` flash (`77.8%`, `29,078 B` free) and `rev4` to
   `101,300 B` flash (`77.3%`). Remaining non-blocking follow-ups:
   - Physical Rev 6 live card-swap and empty-socket boot/brownout spot-checks
     (bench board tested here is Rev 4).
   - `doxygen` and `mkdocs` strict builds (neither tool is installed locally;
     `docs/audit_doxygen.py` lists `FEAT_RECURSIVE`).
   - Optional: reconcile the `help <command>` line in [repository-review.md].

## Finished when

- All commands, prompt/path/switch rules, `help [command]`, automatic SD
  recovery, `.Z8C` enhancements, and five feature flags in **Design** are
  implemented, covered by host tests and conditional builds, and documented in
  [monitor-commands.md], [monitor.md], [custom-firmware.md], and [sd-card.md].
- Flash and static SRAM deltas are recorded against the Milestone 1 baseline
  and sequential record I/O speed is verified on hardware (Rev 4).
- Automated checks and board smoke/monitor spot-checks pass (Rev 4 complete;
  Rev 6 physical card-swap/brownout spot-check noted as follow-up above).

## Related work

- [SD card software distribution] — tracks the curated `/TOOLS/` set and
  excluded utilities replaced here.
- [CP/M FAT directory enhancements] — covers FAT modification timestamps and
  standalone `zsdos.bin` behavior.
- [repository-review.md] — listed `help <command>` as an open documentation/UX
  item now implemented at `ddaddf2`.

[avr.ini]: ../../../../../firmware/avr.ini
[checks.py]: ../../../../../firmware/test/rev6/checks.py
[classic-design.md]: ../../../../hardware/classic-design.md
[cli.c]: ../../../../../firmware/src/cli.c
[cli_commands.h]: ../../../../../firmware/src/cli_commands.h
[custom-firmware.md]: ../../../../guides/custom-firmware.md
[emulation_config.h]: ../../../../../firmware/lib/emulation/emulation_config.h
[ffconf.h]: ../../../../../firmware/lib/fatfs/ffconf.h
[ffwrap.c]: ../../../../../firmware/lib/util/ffwrap.c
[ffwrap.h]: ../../../../../firmware/lib/util/ffwrap.h
[file.c]: ../../../../../firmware/src/file.c
[measuring-performance.md]: ../../../measuring-performance.md
[mmc.c]: ../../../../../firmware/lib/peripherals/mmc.c
[monitor-commands.md]: ../../../../reference/monitor-commands.md
[monitor.md]: ../../../../guides/monitor.md
[repository-review.md]: ../../builds-tests-and-documentation/repository-review.md
[sd-card.md]: ../../../../guides/sd-card.md
[test_board.py]: ../../../../../firmware/test/test_board.py
[SD card software distribution]: ../../guest-software-and-storage/sd-card-distribution.md
[CP/M FAT directory enhancements]: ../guest-software-and-storage/zsdos-cpnet-fat.md
