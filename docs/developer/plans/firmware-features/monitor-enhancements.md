# Monitor enhancements

**Open · 2027-01-01.** Milestones 1–6 and all software, doc, and host
verification in Milestone 7 are complete on branch `monitor-enhancements`
(Checkpoints 1–6). Pending only physical Rev 6 disposable-card spot-checks.

**Next.** Run Rev 6 disposable-card spot-checks (`sync` → card swap →
automatic remount, empty-socket boot/pull recovery, live-insertion brownout
check, and sequential record I/O spot-check), then close this plan.

## Original plan

Starting from `a8ca0ac` (design finalized at `cca379e`), bring FatFs file,
volume, and script management into
the monitor rather than shipping redundant CP/M wrappers (`ZXD.COM`,
`FILEATTR.COM`, `COPY.COM`, and their `.CFG` files) under `/TOOLS/` in the
[SD card software distribution]. Reusable primitives live in [ffwrap.c] behind
thin `cli_*` wrappers in [file.c], with familiar Windows (`/`) and Unix (`-`)
command variants kept minimal, low-flash, and practical for z80ctrl rather than
attempting full DOS or Unix parity.

**Observable result.** From the monitor prompt, users can inspect wide or
detailed directory listings (with paging and optional sorting), view and edit
FAT attributes, update timestamps, copy files with preserved timestamps and
optional overwrite, delete files, empty directories, or trees safely, check
free space, sync and swap the SD card with automatic remount, optionally
manage volume labels, and run parameterized `.Z8C`/`.SUB`/`.BAT` scripts
with basic CP/M `DO`-style control flow—all within Rev 6 flash and SRAM
budgets.

## Scope

| Area | Disposition | Summary |
| --- | --- | --- |
| FatFs wrappers & CLI | In scope | Reusable `ffw_*` primitives in [ffwrap.c] / [ffwrap.h] with thin `cli_*` wrappers in [file.c] for syntax, formatting, and prompts. |
| Path & switch conventions | In scope | Accept `/` and `\` on input, display `\` across the monitor UI, disambiguate `/switch` from `/path` on Windows-variant commands, and update affected tests and docs. |
| File & volume commands | In scope | Wide and detailed `dir`/`ls`, paged `type`/`cat`/`more`, `attrib` plus hidden `chmod` stub, `touch`, `copy`/`cp`, typed `del`/`era`/`rm` and `rmdir`/`rd`, `pwd`, `cd`/`chdir`, `df`, recursive delete, SD `sync` and automatic card-swap recovery, and optional volume labels. |
| `.Z8C` scripting | In scope | Treat `.SUB` and `.BAT` the same as `.Z8C` in lookup (`.COM` → `.PRG` → `.Z8C` → `.SUB` → `.BAT` per directory; `AUTOEXEC.Z8C` stays the boot script). Positional parameter expansion (`$0`–`$9`, `%0`–`%9`), `echo`, `pause`, `defecho [on\|off]` (default `off`), script-only `echo_on`/`echo_off`, `rem`/`;` comments, and optional `do`, `:label`, `goto`, single-line `if`, and `exit`/`return`. |
| Feature flags | In scope | Five targeted flags in [emulation_config.h], exposed via `cli_features` in [cli.c], updated in `firmware/Doxyfile`, `docs/audit_doxygen.py`, and `firmware/test/host_cases.py`, and documented in [avr.ini] and [custom-firmware.md]. |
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
  [ffwrap.h] (`ffw_copy`, `ffw_chmod`, `ffw_touch`, `ffw_deltree`, file-only
  and directory-only delete helpers, `ffw_getfree`,
  `ffw_getlabel`/`ffw_setlabel`, `ffw_sync`). Keep option parsing, formatting,
  and prompts in [file.c], with automatic stale-handle recovery wired into
  volume-change checks.
- **Baseline hooks already present:** [cli_commands.h] already describes `dir`
  as long format and `ls` as wide format; `FF_USE_CHMOD` is already `1` in
  [ffconf.h] (enabling `f_chmod` and `f_utime`); `fat_guard_mutation()`
  already guards active mounts and shares.
- **Path separators (no upstream FatFs patch):** Keep FatFs and `f_getcwd()`
  using `/` internally. Accept both `/` and `\` everywhere on input
  (including `resolve_absolute()` in [ffwrap.c]). Convert to `\` only at
  monitor display boundaries (`Z:\>`, `dir`, `ls`, `pwd`, `path`,
  `share`, etc.).
- **`/switch` vs. `/path` disambiguation:** On Windows-variant commands, bare
  `/`, tokens containing a second separator (`/` or `\`), `.`, or wildcards
  (`*`, `?`), and non-matching `/NAME` tokens stay paths. Only tokens matching
  that command's known switches parse as switches. Optional `--` ends switch
  parsing, and `\` paths are always unambiguous.
- **Zero-match wildcards:** `ffw_iterate()` reports `file not found` when a
  pattern matches zero entries (confirming no existing test expects silent
  zero-match).

### File and volume commands

| Area | Windows (`/`) | Unix (`-`) | FatFs API | Feature flag | Behavior |
| --- | --- | --- | --- | --- | --- |
| Listing | `dir` (`/w`, `/a`, `/p`, `/o[:][-]n\|e\|s\|d\|g`) | `ls` (`-l`, `-a`, `-m`, `-S`, `-t`, `-r`, `-U`) | `f_findfirst`/`next`, `f_getfree` | Core & `/p`/`-m` always-on; sorting behind `FEAT_DIR_SORT` | `dir` defaults to MS-DOS format (`Directory of Z:\...` header, volume line when `FEAT_VOL_LABEL=1`, 8+3 split names, `<DIR>` or size, `MM-DD-YY` 12-hour `a`/`p` time, `file(s)`/`dir(s)`/`KiB free` footer), sorted by name when `FEAT_DIR_SORT=1`. `ls` defaults to wide, sorted by name (when `FEAT_DIR_SORT=1`), with no footer. `ls -l` uses Unix-style rows (`drhsa`, size, ISO `YYYY-MM-DD HH:MM`, filename, no footer). Both hide `AM_HID`/`AM_SYS` unless `/a`/`-a`. `/p` and `-m` pause every `screenheight` lines via a shared keypress-wait helper (reused by `type /p`, `cat -m`, and `pause`). Wide modes show 5 columns per 80-column row, appending `/` on `ls` and surrounding with `[...]` on `dir /w`. |
| View | `type` (`/p`), `more` | `cat` (`-m`), `more` | `f_open`/`read` | Always-on | Display files; `/p` and `-m` pause every `screenheight` lines via the shared paging/keypress-wait helper. `more` aliases `type /p` (always paged, sharing the `cli_type` handler). |
| Navigation | `cd`, `chdir` (0 args prints cwd) | `pwd` | `f_chdir`, `f_getcwd` | Always-on | Print cwd with `\` separator; change directory accepting `/` and `\`. |
| Copy | `copy` (`/s`, `/y`) | `cp` (`-r`, `-f`) | `f_open`/`read`/`write`, `f_stat`, `f_utime`, `f_mkdir` | Always-on (`/s`, `-r` behind `FEAT_RECURSIVE`) | Always preserves source `fdate`/`ftime` via `f_stat` + `f_utime` after `f_close(&fdst)`. Overwrite is guarded by `fat_guard_mutation()`. With `FEAT_RECURSIVE=1`, `/s` and `-r` recursively copy directory trees using constant stack space. |
| Delete | `del`, `era` (files); `rd` (empty dirs) | `rm` (files; `-r` recursive); `rmdir` (empty dirs) | `f_unlink` | Always-on (`rm -r` behind `FEAT_RECURSIVE`) | `del`/`rm` reject directories (unless `rm -r`); `rmdir`/`rd` reject non-directories (fixes existing quirk where `rmdir FILE.TXT` deletes a file). |
| Recursive delete | `deltree` (`[/y]`) | `rm -r` (`[-f]`) | `f_opendir`/`readdir`/`unlink` | `FEAT_RECURSIVE` (`/y`, `-f` behind `FEAT_FORCE_DELETE`) | Iterative constant-stack post-order deleter (~250 B stack at any depth), `fat_guard_mutation()` per entry, stops on `AM_RDO`, prompts `(y/N)`. `deltree` accepts directories only; `rm -r` accepts files or directories. |
| Attributes | `attrib` (`+r/-r/+h/-h/+s/-s/+a/-a`, view mode) | `chmod` (hidden stub) | `f_chmod` | Always-on | `attrib [path]` displays attributes; modify mode is guarded by `fat_guard_mutation()`. Hidden `chmod` prints `use attrib`. |
| Timestamps | — | `touch` | `f_open`, `f_utime` | Always-on | Create an empty file if missing, or stamp `get_fattime()` via `f_utime`. |
| Free space | (`dir` footer) | `df` | `f_getfree` | Always-on | Display volume capacity and free space. |
| Sync | `sync` | `sync` | `f_sync`, `CTRL_SYNC` | Always-on | Flush dirty floppy/block images (`simh_image_sync_all(true)`), cached BDOS writers (`bdos_close_cache()`), open native FAT handles, file-backed ACIA outputs, and issue `CTRL_SYNC` without ending a suspended session, unmounting images, or dropping shares. |
| Volume label | `vol`, `label` | — | `f_getlabel`, `f_setlabel` | `FEAT_VOL_LABEL` (`FF_USE_LABEL`) | Display or set FAT volume label. |

- **`dir` / `ls` sorting (`FEAT_DIR_SORT`) and paging:** Use a transient
  stack-local bounded entry buffer (~22 B/entry, 128–256 entries, 0 B static
  SRAM) and an iterative Shell sort (avoids linking avr-libc `malloc`/`free`
  and `qsort`). Fall back to unsorted streaming when a directory exceeds the
  cap. `/p` (DOS `dir`, `type`), `-m` (Unix `ls`, `cat`), and `more` paging
  are always-on, pause every `screenheight` lines, and share a paging and
  keypress-wait helper with `pause`. When `FEAT_DIR_SORT=0`, `dir` and `ls`
  keep wide, long, `/a`/`-a`, and `/p`/`-m` streaming in FAT order.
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
  Rev 6 hardware checks must confirm live card insertion does not brown out
  the AVR and test `sync` → swap card → `dir` (first-try auto-remount),
  empty-socket boot → insert card → `dir`, and `sync` → pull card → `help`
  (no lag) → insert card → `dir`.

### `.Z8C` scripts

| Feature | Syntax | Flag | Behavior |
| --- | --- | --- | --- |
| Invocation & args | `<script>[.Z8C\|.SUB\|.BAT] [args...]` | Always-on | `find_program()` in [cli.c] tries `.Z8C`, `.SUB`, and `.BAT` (after `.COM` and `.PRG`) per directory and dispatches all three to `cli_exec()`; `AUTOEXEC.Z8C` remains the boot script. Expands `$0`–`$9` and `%0`–`%9` (`$$`/`%%` literal, empty if unset); replaces `"scripts take no arguments"`. |
| Echo, pause & comments | `echo [text...]`, `pause [text...]`, `rem [text...]`, `;...` | Always-on | Normal commands usable interactively and in scripts: `echo` and `pause` share one implementation printing arguments verbatim (or blank); `pause` waits for a keypress (via the helper shared with `dir /p`, `type /p`, `ls -m`, and `cat -m`) before printing the final newline. `rem` and `;` (with or without following space) are comments. |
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
  cap script nesting depth at 3–4 levels.

## Feature flags and size estimates

Stock `rev6` baseline (`5ddaf70`, `scratch/monitor-enhancements/before`):
**89,760 B** flash (68.5% of 131,072 B), **4,770 B** static SRAM (29.1% of
16,384 B), HEX SHA-256
`63d4aca4dfbf1cc76c7c837ce7dbf6fa52dde04f70b43d6be3b4dcf026ad101b`.

Checkpoint 1 (Milestone 2, `rev6`): **90,118 B** flash (`+358 B`), **4,772 B**
static SRAM (`+2 B` from `strcat(buf, "\\")` literal; convert to `PSTR` in
Milestone 3), HEX SHA-256
`0c1dee224d82cd0b1788172a1a5a87ecf065ac0ad2e4ff229f1ae9d831fb9f28`.

### Always-on subtotal (estimated `rev6` delta)

| Component | Est. Flash | Static SRAM | Notes |
| --- | ---: | ---: | --- |
| `dir`/`ls` detailed + wide, `/a`/`-a`, shared paging (`dir /p`, `type /p`, `ls -m`, `cat -m`, `more`), option helper | ~650–900 B | 0 B | Core long `dir` vs. wide `ls`, hidden/system filter, shared keypress-wait helper |
| `attrib` + hidden `chmod` stub | ~500–700 B | 0 B | `f_chmod` (112 B) is already linked |
| `touch` | ~250–400 B | 0 B | `f_utime` is enabled in [ffconf.h] |
| `copy`/`cp` timestamps + `/y`/`-f` overwrite | ~200–300 B | 0 B | `f_stat` + `f_utime` + `fat_guard_mutation()` |
| `del`/`rm` vs. `rmdir`/`rd` type checks | ~100–150 B | 0 B | Reject dirs in `del`/`rm`, files in `rmdir`/`rd` |
| `pwd` + `cd` 0-arg + `\` display helper + `resolve_absolute()` `\` | ~150–250 B | 0 B | `f_getcwd` is already linked |
| `df` + `dir` free-space footer | ~500–700 B | 0 B | ~350–500 B is `f_getfree` newly linked from `ff.c` |
| `sync` | ~150–250 B | 0 B | Reuses `simh_image_sync_all`, `bdos_close_cache`, ACIA `f_sync`, `CTRL_SYNC` |
| Automatic SD recovery (`CMD13`, `STA_NOINIT`/`CMD0` fixes, handle drop) | ~250–350 B | 0 B | Auto-remounts on swap/error in [mmc.c], [ffwrap.c], [cli.c] |
| `.Z8C` args (`$0`–`$9`, `%0`–`%9`, `$$`/`%%`), `echo`/`pause`/`defecho`/`echo_on`/`echo_off`, `rem`/`;` | ~400–550 B | 1 B | Replaces `"scripts take no arguments"` in [cli.c] |
| `cli_commands.h` table & help strings (always-on) | ~250–350 B | 0 B | With `FEAT_HELP_DESCRIPTIONS=1` |
| **Always-on subtotal** | **~3.4–4.9 KB** | **1 B** | |

### Feature flags (in [emulation_config.h])

| Flag | Default | Est. Flash | Static SRAM | Transient stack | Gates |
| --- | :---: | ---: | ---: | ---: | --- |
| `FEAT_DIR_SORT` | `1` | ~550–800 B | 0 B | 2.8–5.6 KB | `dir`/`ls` Shell sort, `/o...`, `-S`/`-t`/`-r`/`-U`, and streaming fallback |
| `FEAT_RECURSIVE` | `1` | ~700–1,000 B | 0 B | ~250 B | `ffw_deltree`, `ffw_copy_tree`, `deltree`, `rm -r`, `copy /s`, `cp -r`, `(y/N)` prompt |
| `FEAT_FORCE_DELETE` | `0` | ~50–80 B | 0 B | 0 B | `deltree /y` and `rm -f` confirmation bypass (requires `FEAT_RECURSIVE`; `copy /y` and `cp -f` stay always-on) |
| `FEAT_VOL_LABEL` | `0` | ~1,000–1,350 B | 0 B | ~50 B | `FF_USE_LABEL` in [ffconf.h], plus `vol` and `label` |
| `FEAT_SCRIPT_FLOW` | `1` | ~650–950 B | 0 B | ~40 B | `do`, single-line `if` (`exist`, `==`/`!=`, `not`), `goto`, `:label`, `exit`/`return` (when `0`, `.Z8C` keeps args, `echo`/`pause`/`defecho`/`echo_on`/`echo_off`, and `rem`/`;`) |

### Measured `rev6` sizes (`e1ca100` vs. baseline `5ddaf70`)

| Configuration | Flash | vs. Baseline | vs. Stock | Static SRAM | vs. Baseline |
| --- | ---: | ---: | ---: | ---: | ---: |
| Baseline (`5ddaf70`, `before`) | `89,760 B` | — | — | `4,770 B` | — |
| All flags off (`DIR_SORT=0`, `DELTREE=0`, `SCRIPT_FLOW=0`) | `96,954 B` | `+7,194 B` | `-4,174 B` | `4,772 B` | `+2 B` |
| Stock (`DIR_SORT=1`, `DELTREE=1`, `SCRIPT_FLOW=1`) | `101,128 B` | `+11,368 B` | `0 B` | `4,772 B` | `+2 B` |
| All flags on (`FORCE_DELETE=1`, `VOL_LABEL=1`) | `102,306 B` | `+12,546 B` | `+1,178 B` | `4,790 B` | `+20 B` |

Stock `rev6` leaves **29,944 B** flash free (77.2% of 131,072 B), HEX SHA-256
`00b629006d069a214f933482774f5c395ff23241b2b6f3aad2361147c87510cb`. All flags
on leaves **28,766 B** flash free (78.1%). Stock static SRAM rose `+2 B`
(`media_state` + `script_state`).

After shortening the prompt from `z80ctrl:` to `Z:`, stock `rev6` is
`101,122 B` flash (`-6 B`, **29,950 B** free), `4,772 B` static SRAM, HEX
SHA-256 `19fa0327c9968b70ab3431f0c4c59dfffb72617d4c8e4e9c373c33adbdbbef91`.

### Isolated per-flag `rev6` deltas

| Flag | Default | Measured Flash | Static SRAM |
| --- | :---: | ---: | ---: |
| `FEAT_DIR_SORT` | `1` | `+1,628 B` | `0 B` |
| `FEAT_DELTREE` | `1` | `+1,202 B` | `0 B` |
| `FEAT_SCRIPT_FLOW` | `1` | `+1,332 B` | `0 B` |
| `FEAT_FORCE_DELETE` | `0` | `+48 B` | `0 B` |
| `FEAT_VOL_LABEL` | `0` | `+1,132 B` | `+18 B` |

## Milestones and acceptance checks

1. **Baseline measurement (done):** Recorded stock Rev 6 baseline from
   `5ddaf70` with `docs/review.py size` (`89,760 B` flash, `4,770 B` static
   SRAM, HEX SHA-256
   `63d4aca4dfbf1cc76c7c837ce7dbf6fa52dde04f70b43d6be3b4dcf026ad101b`).
2. **Path conventions and shared helpers (done):** Updated
   `resolve_absolute()`, added `ffw_print_path()`, `pwd`, 0-arg `cd`/`chdir`,
   and `parse_unix_opts()`/`parse_dos_opts()` (with `/path` disambiguation and
   `--`), updated affected tests (`monitor.py`, `guests.py`, `romwbw.py`,
   `sd_dist.py`, `test_interactive.py`, `test_terminal.py`, `rev6/console.py`,
   `test_board.py`, `cpm3_image.py`, `cli_mock_test.c`,
   `cpnet_fat_image_test.c`, `strutil_mock_test.c`), and verified `rev6`,
   `rev4`, `host -t check` (86/86 Python tests + C mocks), and
   `host -t integration` with a fresh staged card.
3. **`dir` and `ls` enhancements (`FEAT_DIR_SORT`, done):** Implemented wide
   and detailed listing modes, hidden/system filtering (`/a`/`-a`),
   always-on `/p` (`dir`, `type`), `-m` (`ls`, `cat`), and `more` paging via
   shared `term_wait_key()`/`term_page()`, `ffw_getfree()` for the `dir` footer,
   `FEAT_DIR_SORT=1` Shell sort (`dir /o...`, `ls` default name sort, `-S`,
   `-t`, `-r`, `-U`) with overflow streaming fallback, and `cli-reduced` /
   `memory-transfer-no-sort` host coverage. Verified `rev6` (`93,930 B` flash,
   `+4,170 B` vs. baseline / `+3,812 B` vs. Checkpoint 1; `4,770 B` static
   SRAM, `+0 B` vs. baseline / `-2 B` vs. Checkpoint 1; HEX SHA-256
   `9bee761ad630fe104c4a84e2952a8ff56d0e9269b0be73f6a927aee748f975d7`),
   `rev4` (`93,242 B` flash, `4,767 B` static SRAM), `host -t check`, and
   `host -t integration` (including `dir-sort` and `paging`).
4. **Core file and volume commands (done):** Implemented `attrib`
   (`+|-r|h|s|a`, view mode, `fat_guard_mutation()`), hidden `chmod` stub
   (`use attrib`), `touch`, `copy`/`cp` timestamp preservation and `/y`/`-f`
   overwrite (with self-copy refusal), typed `del`/`era`/`rm` vs. `rmdir`/`rd`,
   `df`, `sync`, zero-match `file not found` in `ffw_iterate_ctx()`, and
   automatic SD recovery (`mmc.c` `CMD13`/`CTRL_PROBE`, `STA_NOINIT`, and
   `CMD0`-retry fixes plus non-writing stale-handle drop helpers across disk
   images, BDOS cache/shares, native FAT, and ACIA files). Verified `rev6`
   (`97,054 B` flash, `+7,294 B` vs. baseline / `+3,124 B` vs. Checkpoint 2;
   `4,771 B` static SRAM, `+1 B` vs. baseline and Checkpoint 2; HEX SHA-256
   `0baa57ae7cdf80df7e1e94ea9ed528977c2b93f07ceb900f650c368be7e1eb80`),
   `rev4`, `host -t check` (including `cpnet-fat-image` and 86/86 Python
   tests), and `host -t integration` (including `file-vol`).
5. **Flagged recursive delete and volume labels (done):** Added
   `FEAT_DELTREE=1`, `FEAT_FORCE_DELETE=0`, `FEAT_VOL_LABEL=0` (`FF_USE_LABEL`),
   and `FEAT_SCRIPT_FLOW=1` in [emulation_config.h], [ffconf.h], [avr.ini],
   [cli.c], `firmware/Doxyfile`, `docs/audit_doxygen.py`, and
   `firmware/test/host_cases.py`. Implemented constant-stack `ffw_deltree()`,
   `cli_deltree()`, `rm -r` (with `(y/N)` confirmation and `AM_RDO`/cwd/root
   guards), `FEAT_FORCE_DELETE` (`/y`, `-f`), and `FEAT_VOL_LABEL` (`vol`,
   `label`). Verified stock `rev6` (`98,406 B` flash, `+8,646 B` vs. baseline /
   `+1,352 B` vs. Checkpoint 3; `4,771 B` static SRAM, `+0 B` vs. Checkpoint 3;
   HEX SHA-256
   `b776996ebe8327c067b9320071870b319a7afe94c73a5017ba5a384b71f92af9`),
   minimal monitor flags (`95,548 B` flash, `4,771 B` SRAM), all monitor flags
   on (`99,584 B` flash, `4,789 B` SRAM, `+18 B` FatFs `badchr`), `rev4`
   (`97,602 B` flash, `4,768 B` SRAM), `host -t check` (including
   `memory-transfer-minimal`/`extras`, `cli-monitor-extras`, and
   `cpnet-fat-image-extras`), `host -t integration` (including `deltree`), and
   `audit_doxygen.py` syntax/macro check (`doxygen` not installed locally).
6. **`.Z8C` script enhancements (`FEAT_SCRIPT_FLOW`, done):** Extended
   `find_in_path()` to `.COM` → `.PRG` → `.Z8C` → `.SUB` → `.BAT`, added
   `echo`/`pause` (shared `cli_echo()` printing the final newline after the
   keypress), `defecho [on|off]` (default `off`), `rem`, `;` comments, and
   `FEAT_SCRIPT_FLOW` `do`. Replaced `"scripts take no arguments"` with
   always-on `$0`–`$9`/`%0`–`%9`/`$$`/`%%` expansion, script-only
   `echo_on`/`echo_off`, depth cap `4` (1 B `script_state` SRAM), and
   `FEAT_SCRIPT_FLOW` `:label` (`[A-Za-z_]`), `goto` (`f_lseek`), single-line
   `if [not] exist` and `==`/`!=`, and `exit`/`return`. Updated
   `test_interactive.py` and `test_terminal.py` for quiet `AUTOEXEC.Z8C`, and
   verified stock `rev6` (`101,128 B` flash, `+11,368 B` vs. baseline /
   `+2,722 B` vs. Checkpoint 4; `4,772 B` static SRAM, `+2 B` vs. baseline /
   `+1 B` vs. Checkpoint 4; HEX SHA-256
   `00b629006d069a214f933482774f5c395ff23241b2b6f3aad2361147c87510cb`),
   minimal monitor flags (`96,954 B` flash, `4,772 B` SRAM),
   `FEAT_SCRIPT_FLOW=0` only (`99,796 B` flash; `FEAT_SCRIPT_FLOW` =
   `+1,332 B`), all monitor flags on (`102,306 B` flash, `4,790 B` SRAM),
   `rev4` (`100,434 B` flash, `4,769 B` SRAM), `host -t check`, and
   `host -t integration` (including `scripts`, `startup`, `hex`, and
   `terminal`).
7. **Size, build, docs, and Rev 6 verification (software & docs done; hardware
   pending):** Measured isolated per-flag Rev 6 deltas (above), updated
   [monitor-commands.md], [monitor.md], [custom-firmware.md], and [sd-card.md],
   removed `DF.PRG` from Phase 3 candidates in [SD card software distribution],
   and ran `docs/review.py check` and `docs/check_links.py`. Still pending:
   physical Rev 6 disposable-card spot-checks (`sync` → card swap → automatic
   remount, empty-socket boot/pull recovery, live-insertion brownout check, and
   sequential record I/O spot-check).

## Finished when

- All commands, path and switch rules, automatic SD recovery, `.Z8C`
  enhancements, and five feature flags in **Design** are implemented, covered
  by host tests and conditional builds, and documented in
  [monitor-commands.md], [monitor.md], [custom-firmware.md], and [sd-card.md].
- Rev 6 flash and static SRAM deltas are recorded against the Milestone 1
  baseline and sequential record I/O speed is preserved.
- Automated checks (`docs/review.py check`, `docs/check_links.py`) and Rev 6
  disposable-card spot-checks (including `sync` → card swap → automatic
  remount and empty-socket recovery) pass.

## Related work

- [SD card software distribution] — tracks the curated `/TOOLS/` set and
  excluded utilities replaced here.
- [CP/M FAT directory enhancements] — covers FAT modification timestamps and
  standalone `zsdos.bin` behavior.

[avr.ini]: ../../../../firmware/avr.ini
[classic-design.md]: ../../../hardware/classic-design.md
[cli.c]: ../../../../firmware/src/cli.c
[cli_commands.h]: ../../../../firmware/src/cli_commands.h
[custom-firmware.md]: ../../../guides/custom-firmware.md
[emulation_config.h]: ../../../../firmware/lib/emulation/emulation_config.h
[ffconf.h]: ../../../../firmware/lib/fatfs/ffconf.h
[ffwrap.c]: ../../../../firmware/lib/util/ffwrap.c
[ffwrap.h]: ../../../../firmware/lib/util/ffwrap.h
[file.c]: ../../../../firmware/src/file.c
[measuring-performance.md]: ../../measuring-performance.md
[mmc.c]: ../../../../firmware/lib/peripherals/mmc.c
[monitor-commands.md]: ../../../reference/monitor-commands.md
[monitor.md]: ../../../guides/monitor.md
[sd-card.md]: ../../../guides/sd-card.md
[SD card software distribution]: ../guest-software-and-storage/sd-card-distribution.md
[CP/M FAT directory enhancements]: ../complete/guest-software-and-storage/zsdos-cpnet-fat.md
