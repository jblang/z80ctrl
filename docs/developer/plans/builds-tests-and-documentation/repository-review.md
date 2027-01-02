# Repository review and action plan

**Open · 2026-12-31.** Both AVR builds, the Linux host suites and the
sanitizers pass at `ded432d` (RomWBW `d4f43ac`), and CI is green on that
commit. A review of the firmware, guest software, build scripts, CI and
guides still found **18 firmware and RomWBW bugs**, two debugger timing
hazards that need a board to confirm, and the gaps in the tests, CI and
guides that let them through. The worst bug orphans a directory tree on
the card. Nothing is fixed yet.

**Next.**

1. Once authorized, tag and publish the
   [RomWBW revisions that `master` has pinned](#keep-old-romwbw-pins-reachable).
   Seven of them survive only in a local reflog.
2. Add failing [regression cases](#regression-cases) for the directory
   move, the memory commands, scripts and the absent video card, then fix
   those bugs.
3. Repair the board test, the CI selector and the upload target, and
   correct the user guides, before packaging a release candidate.

The [work order](#work-order) has the full sequence and how to tell when
each step has worked.

## Scope and evidence

**Original plan.** Follow a builder from a fresh checkout through running
and debugging a program, installing firmware and recovering from an
upgrade. Assess data integrity, test coverage and the instructions at
each step. For the [first board-tested release](#publishing-a-board-tested-release),
a builder should be able to identify, install and restore the same ZIP.

The review started at z80ctrl `ded432d` with RomWBW pinned to `d4f43ac`.
The only local change was the generated
`firmware/.vscode/c_cpp_properties.json`. The Linux runs used PlatformIO
Core 6.2.0. The [artifact digests](#review-artifacts) identify the two
firmware builds and the local RomWBW images.

| Area | What passed |
| --- | --- |
| Firmware and host | `python3 -B docs/review.py check` built Rev 6 and Rev 4 and passed the host unit and integration tests, style, links and whitespace checks. `pio run -e host -t sanitize` reported no ASan or UBSan errors. |
| CI | All 68 local tests under `.github/ci` passed. The GitHub Actions `Firmware and docs` push run passed at `ded432d`. |
| RomWBW | Host `integration-all` passed with `Z80CTRL_SUITE=romwbw` and `Z80CTRL_SEED=42` using the existing local ROM and disk. |
| CP/NET | The installed and archived copies of `SNIOS.SPR` on slice 0 and `NDOS3.COM` on slice 3 matched the built clients. |
| Published state | The fork's `z80ctrl-cpnet` branch holds the pinned `d4f43ac`. The Pages site and `z80ctrl.zip` download resolve. |

The review combined three kinds of evidence. Each bug below says which
one supports it.

- **Host.** Reproduced in the host monitor on a disposable FAT image, or
  for the tooling in a throwaway repository. The host runs the monitor
  against an emulated Z80, which makes it practical to inspect a damaged
  filesystem or repeat a boot with one setting changed.
- **Source.** Traced from the trigger to the effect by reading the code,
  and not run. One case also rests on a disassembly of the linked Rev 6
  image.
- **Board.** Depends on bus timing the host does not model. Treat these
  as hazards until a Rev 6 run confirms or dismisses them.

The read covered the firmware outside the bundled FatFs, the guest
library and example programs, the z80ctrl drivers and configurations in
the RomWBW fork, the build and CI scripts, and the guides. It looked for
memory corruption from guest-supplied indexes, lengths and addresses in
the control interface, the BDOS and FAT services and the SIMH devices,
and found none. The bugs below are logic, compatibility and bus-state
errors.

**Not covered.** Windows and physical boards. A clean rebuild of the
complete ZIP, because the local machine lacked `srec_cat`. The SjASMPlus
comparison and the Doxygen audit, because neither tool was installed.
Upstream `ff.c`, the vendored ZSDOS body, the rest of RomWBW and the
benchmark commands were not read. The [earlier Rev 6 runs] establish a
procedure for testing a new candidate.

### Why the checks still passed

Each gap here has a fix under
[tests, CI and repository maintenance](#tests-ci-and-repository-maintenance)
or a case under [regression cases](#regression-cases).

- The host reads scripts with its own routine, because host stdio cannot
  wrap a FatFs handle. The [interactive test] therefore passes on a path
  the board never runs.
- The host mocks do not model the backplane when the video or sound card
  is absent, and the [board model] does not hold `/WAIT` during an
  interrupt acknowledge.
- The scripted RomWBW replay always sets `base 0`. In an interactive
  session, leaving another bank selected kept the same ROM from reaching
  the boot prompt.
- `test_board.py` has assertions that can never run, and `changes.py`
  selects no job for five scripts that CI executes.
- `check_links.py` validates relative link targets. It does not look at
  external URLs, opcode values or assembly offsets in the guides.

## Work order

Fix bugs in the order below. Take a fresh [size baseline] before the
first AVR change and report the signed flash and SRAM change with each
step.

| Step | Work | Done when |
| --- | --- | --- |
| 1 | [Keep old RomWBW pins reachable](#keep-old-romwbw-pins-reachable). Needs authorization to publish. | Every revision pinned in `master`'s history is reachable from a published fork tag or branch, and a fresh recursive clone checks out the oldest. |
| 2 | Fix the [card](#files-on-the-card) and [memory command](#memory-commands-and-scripts) bugs rated high or medium. | Their regression cases fail at `ded432d` and pass after the fix, on the host. |
| 3 | Fix the [absent-card bus writes](#bus-and-peripherals) and the [RomWBW](#romwbw-startup-and-clock) bugs. | The mock and host cases pass, and RomWBW boots from a nonzero `base`. |
| 4 | Repair the [test and CI gaps](#tests-that-cannot-fail-and-changes-ci-ignores). | The moved assertions run, each of the five scripts selects a job and the board runner refuses to upload the wrong image. |
| 5 | Correct the [user guides and references](#user-guides-and-references). | Each corrected example has been run on the host or the equipment it names. |
| 6 | Fix the remaining low-severity bugs and the [developer pages](#developer-guides-doxygen-site-configuration-and-plans) alongside related work. | Their cases pass, or the plan records why one was dropped. |
| 7 | Run the two [debugger hazards](#debugger-timing-hazards) on Rev 6. | Each is reproduced and fixed, or dismissed with a capture. |
| 8 | Add the [session improvements](#running-and-debugging-programs), then publish the [board-tested release](#publishing-a-board-tested-release). | The release steps in that section are complete. |

Steps 2 through 5 block the release candidate. Steps 6 and 7 can land
before or after it, and the release notes should list whatever is still
open.

## Firmware and RomWBW bugs

All 18 bugs are open: one high, eight medium and nine low. **High** means
files on the card are lost. **Medium** means a command silently does the
wrong thing, or the firmware drives the bus when it should not. **Low**
covers narrow triggers, custom builds and cosmetic faults. Each symptom
links to its check under [regression cases](#regression-cases).

### Files on the card

| Severity | What the user sees | Cause | Evidence |
| --- | --- | --- | --- |
| High | [Moving a directory into its own subtree](#directory-moves) makes the tree unreachable. | [`ffw_rename`][FAT wrappers] calls `f_rename` without checking whether the destination is inside the source. The [guest FAT rename] has the same omission. | Host |
| Medium | [`copy`, `ren` and `del`](#missing-and-multiple-file-operands) hide an earlier operand's error and silently ignore a missing literal file. | [`iterate_paths`][FAT wrappers] overwrites `fr` on each operand and treats an empty `f_findfirst` match (`fno.fname[0] == 0`) as `FR_OK`. | Host for several operands, source for a single missing file |
| Low | A `.COM` program given [an argument with a long base name](#program-arguments) opens a different file. `LONGFILENAME.TXT` becomes `LONGFILE.NAM`. | `fcb_setname` in the [FCB names] copies eight characters and then takes the next three as the extension without skipping to the dot. `cli_runcom` passes monitor arguments through unchecked. | Source |

Resolve the destination and validate the whole operation before changing
a directory entry. Share the ancestry check between the monitor and the
guest service. Report `FR_NO_FILE` when an operand matches nothing, and
report each operand's error as it happens.

### Memory commands and scripts

| Severity | What the user sees | Cause | Evidence |
| --- | --- | --- | --- |
| Medium | [Memory commands](#banked-ram-transfers) wrap past installed RAM and overwrite low memory. | Batch and interactive `poke`, `fill` ([memory commands]), `loadbin` and `savebin` ([binary loader], [bus memory]) accept offsets up to `FFFFF` without checking `base_addr` plus the length against `mem_limit()`. On a 64K board `fill 10000 1ffff 00` clears `0000`–`FFFF`. | Host |
| Medium | On a board, [the last line of a script](#scripts) is dropped when the file has no trailing newline. An `AUTOEXEC.Z8C` that ends in `boot /SIMH/cpm2.dsk` never boots and prints nothing. | `cli_readline` in the [command reader] treats `NULL` from `fgets` as end of input. avr-libc returns `NULL` at end of file even after storing characters. | Source and the linked image |
| Medium | [A script that runs itself](#scripts) overflows the stack. | `dispatch_line` in the [command reader] calls `cli_exec` with no depth limit. Each level takes about 600 bytes and about 11,600 bytes are free, so roughly 19 levels fit. | Source |
| Medium | [`coleco`](#coleco-clock-and-load-checks) runs after a failed load, and loses its 4 MHz clock after a guest that changed speed. | [coleco.c] ignores `mem_loadbin() == UINT32_MAX` and accepts a directory that passes `f_stat`. It calls `set_clkdiv(5)` before `z80_reset(0)`, whose `timing_end()` ([timing.c]) restores `saved_divider`. | Source |
| Low | [`dump` and `tmsdump`](#memory-and-vram-dumps) skip bytes on continuation, treat `dump 0 0` as a full screen, print one row too many and add `base` to VRAM addresses. | [`dump_mem`][memory commands] sets `start = end + buflen` instead of the row address, uses `end == 0` to mean an omitted end, loops while `i <= end` and prints `base_addr + i` for the 14-bit VRAM offset. | Host for continuation, source for the rest |

Check each transfer against `mem_limit() - base_addr` before the first
byte is written. Share one check across batch and interactive `poke`,
`fill`, `loadbin` and `savebin`, with separate limits for video RAM and
flash. The [Intel HEX loader] already rejects `end >= mem_limit()`. On
the 1 MiB `MEM_512K_ROM_RAM` configuration, `00000h`–`7FFFFh` is flash
and the writable RAM is `80000h`–`FFFFFh`. The [monitor reference] says
installed RAM may be smaller than the accepted range. It should say the
command reports an error instead.

Read script lines with one routine on both builds, so the host test
exercises the code the board runs. Limit script nesting to a fixed depth
and report the script that exceeded it.

For `coleco`, end the previous session before saving the clock divisor,
stop when either load fails and reset with `z80_reset_loaded(0)` after
`set_clkdiv(5)`.

### Bus and peripherals

| Severity | What the user sees | Cause | Evidence |
| --- | --- | --- | --- |
| Medium | [With no TMS9918A fitted](#absent-video-and-sound-bus-state), every Z80 reset writes 16 times to port `01h`, and the `tms*` commands drive ports `00h` and `01h`. | `tms_detect()` leaves `tms_base = 0`. `tms_config()` ([tms9918.c]) has no `if (!tms_base) return;`, and the [reset code] calls it on every reset and launch. `tmsdump`, `tmsfill` and `tmslbin` are unguarded, and `tmsreg` prints shadow state for a card that is not there. | Source |
| Low | [`sn76489_mute()`](#absent-video-and-sound-bus-state) leaves the AVR driving `FFh` on `D0`–`D7`. | [sn76489.c] sets `DATA_OUTPUT` and returns without `DATA_INPUT`. The pins stay outputs until the next memory or I/O helper runs. `bus_release()` restores them before the Z80 gets the bus. | Source |

The rule for both is that the AVR drives the backplane only for a device
it has detected, and leaves the data pins as inputs between transfers.
Guard `tms_config()` and the `cli_tms*` entry points when `tms_base` is
zero, and restore `DATA_INPUT` at the end of `sn76489_mute()`.

#### Debugger timing hazards

These two are not counted as bugs. Both follow from the code and the
documented wait circuit, and neither can be reproduced on the host.

| What could happen | Why | How to confirm |
| --- | --- | --- |
| `debug` or `step` hangs, and the halt key is dead, while the Z80 sits in `/WAIT` without an `/RD` or `/WR` edge. | `debug_loop()` in the [reset code] returns to the top of its loop until `debug_clock_edge()` reports a strobe. The halt-key check, `bus_status()` and `iorq_dispatch()` come after it. An interrupt acknowledge asserts `/M1` and `/IORQ` with no strobe, and an [earlier note][interrupt note] records that Rev 6 does not gate `/WAIT` with `/M1`. `z80_run()` polls `/WAIT` on every pass and is not affected. | Run a guest with interrupts enabled and an interrupt source under `debug` with `break int` off. Press the halt key. |
| A halt key pressed during guest port I/O lets one I/O cycle finish with nothing answering it. An `IN` reads a floating bus and an `OUT` is lost. | `stop_guest()` in the [reset code] samples `/WAIT` once, then calls `bus_request()`. `/BUSREQ` low disables the wait circuit, so a cycle whose `/IORQ` falls after the sample completes unserviced. The window is about two T-states. | Capture `/IORQ`, `/WAIT` and `/BUSREQ` while stopping a guest that polls ACIA status at `10h`. Compare bytes sent and received across many stops. |

The open [memory-wait plan] captures the same bus handoffs and can share
the setup.

### RomWBW startup and clock

| Severity | What the user sees | Cause | Evidence |
| --- | --- | --- | --- |
| Medium | [RomWBW fails to boot](#romwbw-startup) after a change of bank. | The [ROM loader] writes relative to `base_addr`, and the [reset code] selects that mapping. | Host |
| Medium | A DS1302 that is uninitialized or set past 2077 hides `Z8CRTC` from HBIOS, so the clock cannot be set from RomWBW. | `Z8CRTC_INIT` ([z8crtc.asm]) calls `Z8CRTC_GETTIM0` (`13h`) and returns on error before `RTC_SETDISP`. The [calendar conversion] rejects a year above `77h`. [rtc.c] also masks DS1302 `SEC` bit 7 without checking Clock Halt. | Source |
| Low | A custom build [misidentifies RomWBW ROMs](#rom-identification-across-disk-switches) when `FEAT_SIMH_HDSK=0` or `FEAT_BLOCK_DISK=0`. | [SBC_simh_z80ctrl.asm] defines `Z80CTRL`, which embeds the native `"Z8CI\x02"` marker in a ROM that uses the `FDh` driver. With `FEAT_SIMH_HDSK=0`, `identify_rom()` in the [ROM loader] skips the name check and returns `ROM_NATIVE`. `ROM_NATIVE` itself has no `#if FEAT_BLOCK_DISK`, so `RCZ80_z80ctrl_ram.rom` is accepted without block disks. | Source |

Boot RomWBW the same way from any `base`. Write the ROM starting at
physical `00000h` and select bank 0 on reset, as `.PRG` launches do with
`dma_load_prg` and `z80_reset_prg`. A monitor setting should not leak
into a guest loader.

Have `Z8CRTC_INIT` register its dispatcher when `SYSINFO` reports
`CTRL_FEAT_RTC`, so an unset clock can be initialized from RomWBW. Drop
`#DEFINE Z80CTRL` from [SBC_simh_z80ctrl.asm] to match upstream, and
guard `ROM_NATIVE` with `#if FEAT_BLOCK_DISK`.

### Timers

| Severity | What the user sees | Cause | Evidence |
| --- | --- | --- | --- |
| Low | Booted without a mountable card, [guest uptime restarts from zero](#timer-counters) on every file operation. | `mmc_disk_initialize()` in the [SD driver] restarts the 100 Hz callback, and `timer_callback_start()` in the [timer backend] zeroes `elapsed_ms`. FatFs re-initializes the disk on each path call while the volume is unmounted. `UPTIME_MS`, the HBIOS counters and the SIMH stopwatch all read that count. Card detect is hard-wired, so a card mounted at boot never triggers it. | Source |
| Low | After 49.7 days, [HBIOS ticks and seconds](#timer-counters) jump back instead of wrapping. | `hbios_time()` in the [control handler] divides the millisecond count before adding the guest's offset. The [control reference] says all timer counters wrap at 2³² units, which holds only for `UPTIME_MS`. | Source |

Keep the millisecond count across a restart of the callback. For the
HBIOS counters, either keep tick and second counts that wrap on their
own, or correct the reference.

### CP/M file service

| Severity | What the user sees | Cause | Evidence |
| --- | --- | --- | --- |
| Low | A program that [rewrites the record it just read](#cpm-record-position) by decrementing `CR` writes the wrong record at an extent boundary. | After reading record 127, `fcb_setseq` in the [FCB helpers] returns `EX+1, CR=0`. CP/M 2.2 leaves `CR=80h` and changes extent on the next call. The decrement gives `CR=FFh`, and `fcb_seqrecord` addresses record 383. | Source |
| Low | `F_OPEN` with [a stale `CR` of `80h` or more](#cpm-record-position) reports the record count of the next extent. A 1,280-byte file opens with `RC=0` instead of 10. | `open_or_create` in the [file open code] clears only `S2` before `fcb_update_extent(fcb, fcb_seqoffset(fcb), ...)`, and the offset includes `CR`. CP/NET treats `CR=FFh` specially and nothing else. | Source |

The early rollover is deliberate. The [BDOS test] asserts it at a module
boundary. Follow the [compatibility rule] before changing it: find a
program that uses the idiom and the behavior it needs.

### Minor faults

One low-severity entry covers three small faults found in source.

- `tms_init()` clears `0x3fff` bytes of VRAM, leaving `3FFFh` as it was.
- `t_block_read` in [z8ctest.asm] checks `(de)` for `'0'..'7'` without
  checking that `(de + 1)` is zero, so `z8ctest block 10` tests unit 1.
- `uint8_t << 8` shifts into the sign bit of a 16-bit `int` on the AVR in
  [mcp23s17.c], [bus.h] and [tms9918.c]. Cast before shifting.

## Tests, CI and repository maintenance

### Tests that cannot fail and changes CI ignores

- **Spliced unit test in [test_board.py].** Commit `cf0e42e` inserted
  `test_smoke_monitor_accepts_rev6_and_rev4_survey` ahead of the last
  seven assertions of `test_benchmark_reports_successful_repetitions`.
  They now sit inside `with self.assertRaisesRegex(...)` after
  `make_smoke("Board: z80ctrl REV3 (20 MHz)")` raises, so they never
  run. They would raise `NameError` on `report` and `consoles` if they
  did. Move them back to the end of the benchmark test.
- **Missing mappings in [changes.py].** A change to any of five scripts
  selects no job. Map `firmware/scripts/cpm3_image.py`, which [simh.py]
  imports, to `integration` and `test_package`. Map
  `firmware/scripts/avr_flags.py`, `firmware/scripts/module_sizes.py`,
  `firmware/test/test_avr_flags.py` and
  `firmware/test/test_module_sizes.py`, which the `check` target runs,
  to `checks`. Add cases to `test_changes.py`, and cross-check the
  selector against every script that `targets.py` and the integration
  suite import.
- **Link targets outside Markdown.** Renaming or deleting a script that a
  guide links to does not select `docs`, so the broken link passes until
  the next Markdown change. Run the link check for any deleted or
  renamed path.
- **Hardcoded `-e rev6` in `run_board.py --upload`.** [rev6/console.py]
  always builds `rev6`, although `Smoke.monitor()` in [rev6/checks.py]
  now accepts Rev 4. A `BOARD_REV=6` image on Rev 4 drives `ADDRHI`
  outputs onto Rev 4 control, interrupt and `SDCD` pins. Read the
  revision from `survey` before uploading, or require an `--env` that
  matches it.
- **Host mock coverage.** [host_cases.py] compiles only `z80.c` with
  `BOARD_REV=4`. Add `bus.c`, `io.c` and `mmc.c`. Add a case with
  `-DFEAT_BLOCK_DISK=0 -DFEAT_SIMH_HDSK=1` to cover `identify_rom()`,
  and mock cases for the absent video and sound cards.

### Build and review tooling

- **Scope checker and the submodule.** If `guest/RomWBW` already holds an
  untracked file when a task starts, [edits.py] misses untracked files
  added there later. `git diff --submodule=diff` prints nothing for
  untracked content, so the fingerprint never changes. Reproduced in a
  throwaway repository. Fingerprint the submodule's own status as well,
  and add a submodule case to `test_edits.py`.
- **Doxygen audit on Python 3.11.** [audit_doxygen.py] calls
  `relative_to(Path.cwd())` on a path under `tempfile.mkdtemp(dir=...)`
  with a relative `dir`. `mkdtemp` returns an absolute path only from
  Python 3.12, and the [documentation build guide][build-docs.md] says
  3.11.5 works. CI pins 3.13. Not run, because only 3.14 was installed.
  Resolve the directory first or raise the documented minimum.
- **Truncated `HD.DSK`.** `create_hard_disk` in [guest_build.py] skips
  the file if it exists, and the target is `Precious`, so an interrupted
  8 MiB write leaves a short image that later builds accept. Write to a
  temporary file and rename it, as the other staged files do.

### Firmware size and clarity

| Build | Flash | Static SRAM |
| --- | ---: | ---: |
| Rev 6 | 89,760 bytes (68.5%) | 4,770 bytes |
| Rev 4 | 89,020 bytes (67.9%) | 4,767 bytes |

Both builds have room for readable validation and useful diagnostics.
Revisit small flash savings when a measured limit threatens a supported
build. Compare [sequential record timings] on the same board, clock and
card to catch any slowdown.

Small cleanups to bundle when touching these files:

- Remove the empty `#if FEAT_BDOS_FAT` blocks in the [command table] and
  [z80ctrl.h].
- Change the `dir` help string in the [command table] from
  `"long format"` to match the wide output of `cli_dir`.
- Rename the `ioxrd` and `ioxwr` handlers (`cli_ioxread`,
  `cli_ioxwrite`) to match `check_style.py`.
- Keep `guest/RomWBW/Source/Images/Makefile` in step with the standalone
  `Source/CPNET` `.lbr` builds. The Makefile depends on
  `Binary/CPNET/*.lbr`, while the slice definitions take `snios.spr` and
  `ndos3.com` from `Source/CPNET/z80ctrl/`.
- Delete the unused draft [scratch.txt].

### Keep old RomWBW pins reachable

`master` has pinned 14 fork revisions. Only the current one is on a
published fork branch, and the fork has no tags. Rebasing the pinned
branch left the rest behind.

| Pinned revisions | Where they survive |
| --- | --- |
| `d4f43ac` | Published on `z80ctrl-cpnet`. |
| `0cc665f`, `c58179c`, `63e655c`, `4ac3cc1`, `db674da`, `be6c515` | The local `z80ctrl-orig` branch, which was never pushed. |
| `860bd9e`, `7204d68`, `7b6646a`, `a415768`, `bf4ca64`, `115b67c`, `ca5372f` | No local branch. Only the submodule's reflog keeps them. |

GitHub still served `860bd9e` and `0775ea5` by hash on 2026-12-31, but
it can collect unreferenced commits. Once a revision is gone, the parent
commits that pin it, from 2026-12-10 through 2026-12-31, cannot check
out their submodule. That breaks bisecting and rebuilding an earlier
package. It also breaks links. The [ZSDOS source] and the [guest README]
cite `be6c515` as the origin of the vendored ZSDOS. The draft index and
one completed plan link to seven more commits on `z80ctrl-orig`.

Tag each pinned revision in the fork and push the tags. Tag the current
pin before any later rebase. The local branch also needs its upstream
set. The fork's remote-tracking refs are stale and list no
`origin/z80ctrl-cpnet`.

### Keep links and the checkout consistent

- **RomWBW source links.** The [port guide] has 11 links to `860bd9e`,
  the [ZSDOS guide] has three and the [BDOS reference] has one. HBIOS
  and `SBC_simh_z80ctrl.asm` changed between that revision and the pin.
  Point the 15 links at `d4f43ac9c4b1c532adc5ab31f9d1be6b18297b01` and
  verify each target in the fork. Leave the historical revisions in
  plans and test records alone. Add a check that a fork link outside
  the archived plans and the blog names the pinned revision.
- **External links.** A one-time check of all 372 external URLs found
  these failures. Nothing in CI checks them.
  - `https://www.cpm.z80.de/` in the [FAT guide] and two
    `https://www.z80.info/` links in the [disassembler draft] fail over
    HTTPS and work over HTTP.
  - The OSH Park shared project in the [I/O expander page] returns 404.
  - The `platformio` branch link in the December 15 post returns 404
    since the branch was deleted. Changing a post needs an explicit
    request for that post.
  - The NXP PCF8563T page and the Analog and Maxim DS1302 and DS1306
    datasheets failed from a script. Those sites block scripts, so
    check them in a browser.
- **Tracked editor files.** PlatformIO rewrites
  `firmware/.vscode/c_cpp_properties.json` with absolute paths for the
  current machine, which is why it is the one dirty file. [tasks.json]
  is a personal Windows task that compiles one file with
  `C:/msys64/ucrt64/bin/avr-gcc.exe` and a misspelled
  `-mmcu=atmega1284pp`. Untrack both with `git rm --cached`. The root
  `.gitignore` already covers `.vscode`.

## Documentation and plan accuracy

The user guides and references block the release candidate. The
developer pages can be corrected alongside related work. Find each
passage by the quoted text. Line numbers will move as the pages change.

### User guides and references

| Page | Discrepancy | Fix |
| --- | --- | --- |
| [basic-and-pascal.md] | `OUT 5,19` sends `13h` (`GET_RTC`) where the text asks for the millisecond timer, so the wait loop hangs. | Change to `OUT 5,18` (`12h`, `UPTIME_MS`). |
| [native-programming.md] | `sample_adc` skips eight bytes with `ld b, 8` and reads the IOX3 mask from the 16-byte revision 2 `SYSINFO` reply. | Change to `ld b, 6 ; Skip the feature and route fields` to reach IOX1. |
| [guest-assembly.md] | Lists `z8c_hdsk_reset`, `z8c_hdsk_read`, `z8c_hdsk_write` and `z8c_hdsk_params`, which no file in `guest/` defines. The same page says raw block disks are not in `z80ctrl.asm`. Says `z8c_probe` and `z8c_dma_probe` match revision 1 where the code and firmware use 2. | Delete the `z8c_hdsk_*` table, change the revision to 2 and remove the unused link definitions. |
| [sd-card.md] | The RomWBW disk upgrade runs `unmount C:` and `unmount B:`, leaving `A:` (`HD0.IMG`) mounted. | Change to `unmount B:` and `unmount A:`. |
| [custom-firmware.md] and [avr.ini] | Gives `14h`–`15h` (`SET_TICKS`, `SET_SECS`) for the native RTC. Says `FEAT_SIMH_PSEUDO=0` removes interrupts and speed control. Says HDSK includes both geometries and `romwbw`. `avr.ini` has no `; -DFEAT_BLOCK_DISK=0` line. | Give `13h` and `17h`, say `FEAT_SIMH_PSEUDO=0` keeps native `04h/05h`, update the HDSK upgrade bullet and add the missing comment. |
| [romwbw.md] | The boot transcripts show `v3.7.0-dev.28`, while the pin sets `BIOSVER` to `3.7.0-dev.30`. The `W` row says “The SIMH clock”. | Update both transcripts and name `Z8CRTC`. |
| [altairz80-disk-images.md] | The text says to skip `unmount B:`, but the transcript unmounts `I:` and `A:`. | Add `unmount B:` to the transcript or revise the text. |
| [monitor-commands.md] and [glossary.md] | `rz` and `sz` lack the `(FEAT_ZMODEM)` guard and `mount` lacks the `HDSK SIMH` suffix. The glossary still says RomWBW uses `HDSK`. | Add the guard and the suffix, update `HDSK` and add `Z8CDSK`. |
| [control reference] | “All timer counters wrap at 2³² units” is false for `GET_TICKS` and `GET_SECS`. | Settle with the [timer fix](#timers). |

### Developer guides, Doxygen, site configuration and plans

| Page | Discrepancy | Fix |
| --- | --- | --- |
| [guest-tests.md] | Describes the SIMH stopwatch and HDSK tests, slots `1–7` and `9 passed`. | Describe native `04h/05h`, `13h` and `20h–27h` across slots `0–7` and eight tests: `8 passed` with `block`, `7 passed, 0 failed, 1 skipped` without. |
| [plan-guide.md] and [cheat-sheet.md] | Refer to the deleted `loose-ends/` directory. The example runs `docs/review.py plan` on `plans/firmware-features/control-interface.md`, which has been archived. | List the four current categories and use a live plan path. |
| [sd-card-distribution.md] | `Binary/Apps/ZDE/zde19.com` and `Binary/Apps/bbcbasic.{com,txt}` exist only after a `romwbw` build. `d_infocom/u15/` has no `VEZZA.COM`. `COL-CAVE.COM` lacks its `.PTR` files. `ZCNFG24.CFG` is in `u14/`. | Use clean-checkout paths: `Source/Images/Common/All/u15/ZDE.COM`, `Source/Images/d_wp/u1/ZDENST16.COM`, `Source/Apps/BBCBASIC/`, the standalone VT100 `VEZZA-AV.COM`, `ADVI.PTR` and `ADVT.PTR`, and `Common/Z/u14/ZCNFG24.CFG`. |
| [build-docs.md], [port guide], [guest-build.md], [measuring-performance.md] | The `optional` Doxygen profile says 1 KiB XMODEM transmit where the code sends 128 bytes. `SBC_simh_z80ctrl` is described as a `z80ctrl-simh` branch although upstream merged it in `996a63f`. “Rev 6 package” wording remains. `bench records` omits the `rpt-*` repeat pass. | Match the current code and the `z80ctrl.zip` package. |
| [z80ctrl.h] and [fat.h] | The published Doxygen still calls `cli_mount` and `cli_unmount` floppy-only for `A–H` (`0–7`), and says `FAT_CMD_CLOSE` (`48h`) accepts `FFh` to close every handle. | Describe `A–L`, block and HDSK images and `[128\|512]`. Point close-all at `CTRL_CMD_FAT_CLOSE_ALL` (`31h`). |
| [control-interface-plan], [firmware-architecture.md], [cpntest.asm] | A broken `[simh-signals.md]` reference and unused definitions in the middle of the file. Duplicate link definitions that differ only in case. A stale `FEF0h` mailbox comment. | Remove the broken, unused and duplicate definitions and the comment. |
| [mkdocs.yml] and [build_pages.py] | Eight staged files appear in neither `nav` nor `not_in_nav`, so Pages publishes and indexes them: `AGENTS.md`, `firmware/README.md`, `firmware/include/README`, `firmware/lib/README`, `firmware/lib/fatfs/README.md`, `firmware/test/README`, `hardware/iox/README.md` and `hardware/nextgen/README.md`. | Add them to `not_in_nav`, or leave `AGENTS.md` out of `stage_sources()`. |

## Running and debugging programs

The [README] presents the host monitor as a way to test the software.
It's also a way to learn Z80 programming before buying a board. Show how
to run and debug one native program on a PC, then repeat the session on
Rev 6.

### A first session with GREET

Make the [host monitor] easy to find from the README. A reader with a
fresh checkout should be able to follow the setup instructions, run
`pio run -e host -t interactive` (`host-win` on Windows), enter
`cd /EXAMPLES` and `greet`, see `Hello from my program!` and leave with
`quit`. This takes no board or SD card.

Running [GREET] by name already reads its [PRG header]. The
[debugging example] asks the reader to supply the load address and
skip the six-byte header by hand. That illustrates the format. For
everyday debugging, a program should start with the same bank mapping
and arguments it gets in a normal launch.

1. **Start at the entry point.** A proposed `debugprg GREET.PRG` would use
   the [normal loader] to set the banks, load the program and pass
   arguments. Assemble GREET on the PC, debug it on the host and
   transfer the same `.PRG` to Rev 6. Repeat over UART0 and compare the
   file hashes. Both sessions should stop at `1000h` before the first
   instruction, reach `1003h` with `break opfetch` and `step`, then print
   the greeting once on `run`. Record both instruction addresses and the
   console output. Repeat with [ARGS] and two arguments from a nonzero
   base. Compare with a normal launch. A malformed header should leave the
   monitor at the prompt.
2. **Test the published instructions.** The [guest tests] maintain a
   separate version of the debugging example. Have the host runner read
   selected commands and expected results from the greeting and debugging
   transcripts. Run them on a disposable FAT image. Allow build-dependent
   operand addresses, but verify the stops and output. Changing an
   expected address or greeting should fail the test and identify the
   guide and command.

### Finding commands, programs and symbols

Once a user can step through GREET, the monitor could answer three
questions that otherwise require looking up a command, tracing the search
path or reading an assembler listing.

| Question | Proposed improvement | How to verify it |
| --- | --- | --- |
| How do I use this command? | Implement `help <command>` from the [command table]. | Check `break`, `watch`, `mount` and `attach` on full and compact builds. Verify aliases, disabled features and the existing bare `help` listing. |
| Which file will run? | Have `which <program>` use the monitor's [lookup rules]. | From `/WORK` with `path /TOOLS`, check that `which foo` selects `/WORK/FOO.PRG` and `which foo.com` selects `/TOOLS/FOO.COM`. Check built-ins and scripts. A paused guest must remain resumable. |
| Where is this routine? | Import assembler symbols in the host debugger. | Load the [ARGS] symbols, break on `print_arg` and show the label in disassembly. A numeric breakpoint should stop at the same address. Clear stale labels on the next load. Evaluate AVR support after the host trial. |

### Building a program on the SD card

GREET starts with a binary assembled on a PC. A useful test of the
proposed SD card tools would be to build a program entirely on the card.
Try `ED`, `ASM` and `LOAD` under standalone ZSDOS. Assemble `HELLO.ASM`,
run `HELLO.COM`, change its greeting and rebuild it. The second run
should print the edited message so a stale `.COM` cannot pass. Repeat
on a disposable host image and on Rev 6.

The same results could feed a compatibility table in the SD card guide.
Record the binary digest, workload, environment and any limitations in
the catalog. Show standalone ZSDOS, RomWBW CP/M 2.2, RomWBW CP/M 3 and
AltairZ80 separately. Mark untested combinations explicitly, including
any replacement binary until it has its own results. The installation
check can still use the existing `cpmtest.com`.

## Installation and releases

A builder needs to know which firmware is installed and which card image
goes with it. The [manifest] already records both the ZIP assembly
revision and the firmware build revision. They can differ because CI can
reuse earlier components. The [development download] changes with new
builds, so a link alone cannot identify a working installation.

### Identifying the installed firmware

The [startup banner] and [`survey`][survey output] already support
`GITVERSION`. Supply the short Git revision when building for Rev 6 and
Rev 4, mark local modifications and keep source archives buildable
without Git.

Two constraints shape how the revision is passed. A quoted
`-DGITVERSION="..."` fails `validate_command()` in [avr_flags.py],
because its `-D` pattern allows no quotes. Pass an unquoted token and
stringify it in C, or generate an untracked header. A `-dirty` suffix
also changes the flash size by up to 12 bytes across the banner and
`survey`. Account for the length of the version string when
`docs/review.py size --against` compares a clean baseline with a
modified tree.

Check both outputs against `firmware_build.checkout_revision`, including
a ZIP assembled from a newer checkout than its firmware.

### Publishing a board-tested release

Give builders a permanent download they can install on a blank board and
return to after an upgrade. Start with stock Rev 6 and the 512 KiB
CPU/RAM/RTC board. Include Rev 4 firmware and report each board's actual
coverage separately, including any build-only result.

1. **Select the ZIP.** Save `z80ctrl.zip` from a successful `master` run.
   Verify that `checkout_revision` includes the fixes from steps 2
   through 5 of the [work order](#work-order). Record the run, ZIP
   SHA-256, manifest revisions, RomWBW pin and both HEX digests. From a
   clean recursive checkout of `checkout_revision`, [verify the package]
   and compare installed and archived CP/NET clients. Run the
   [package integration tests] on the extracted card with the full suite
   at seed 0 and the RomWBW suite at seed 42. The contents must match
   the manifest and both suites must pass. Check that the directory move
   and RAM tests pass at the firmware revision. Record any other open
   bugs. If the ZIP changes, repeat the checks on the replacement.
2. **Install on a blank AVR.** Follow the candidate's [installation guide]
   with a blank ATmega1284P, USBasp and USB-to-TTL adapter. Link the
   AVRDUDE log and board details from the [USBasp check]. Upload
   `firmware/rev6.hex` over UART0 and use the [new card guide] to put
   `sd_card/` on disposable FAT32 media. Running `cpmtest.com` from
   `/TESTS` should print `CP/M BDOS is ready.` and return to the monitor.
   Correct any gaps in the guides and repeat the affected steps. Run the
   [board smoke test] through cleanup on a dedicated card from the same
   ZIP. Record the installed HEX digest separately from the host
   checkout, plus the board revision, clock, UART transcript and runner
   report. Fix `run_board.py --upload` before using `--upload` on Rev 4
   hardware, and repeat on Rev 4 with its own HEX when available.
3. **Upgrade and roll back.** Start with an older working development ZIP
   identified by digest on disposable media. Save one file on FAT and one
   inside the RomWBW disk. Hash both, back up the card and keep its
   matching firmware. Follow the [upgrade guide], including any CP/NET
   client update. Run `cpmtest.com`, boot the disk and check both files.
   Restore the earlier firmware and backup together and repeat. Both
   installations must start and preserve both hashes. The instructions
   should identify the correct firmware and backup pair.
4. **Publish and verify.** Once authorized, tag the manifest's
   `checkout_revision` and attach the tested ZIP to a GitHub Release.
   Include its SHA-256, hardware results, known limitations and matching
   installation and upgrade instructions. Give the README and setup guide
   separate links for the release and development builds. Verify the tag,
   download the release and compare it byte for byte with the tested ZIP.
   Check the development link too. Record the release URL, checksums and
   test results here. Publish a new version for any later archive change.

## Regression cases

Use the [host monitor] at `ded432d` with a fresh disposable FAT image for
each monitor case, and host mocks for the peripheral, timer, file service
and `identify_rom()` checks. Keep the tests with the fixes and record the
first passing revision for each.

### Directory moves

```text
mkdir /A
mkdir /A/B
savebin 100 1ff /A/TEST.BIN
move /A /A/B
dir /
```

The move reported no error. The monitor and `mdir` showed an empty root.
On the 1.44 MB image, `fsck.fat -n` found three orphaned clusters
(1,536 bytes). Only the monitor path was exercised.

**Pass when** the monitor and guest FAT service reject moves into the
source directory or its descendants before changing the disk. Include
relative paths, case changes and aliases. Verify the tree and file bytes
with `mtools`, check for lost clusters with `fsck.fat -n` and confirm a
move to a sibling still works.

### Missing and multiple file operands

Run `mkdir /ABC` and `savebin 0 f DATA.BIN` on each fresh image. With a
single source, `copy /NONEXIST/MYFILE /ABC` reported
`error enumerating files: path not found`. Try one command per image.
Each processed `DATA.BIN` without reporting the first source's error.

```text
copy /NONEXIST/MYFILE DATA.BIN /ABC
ren /NONEXIST/MYFILE DATA.BIN /ABC
del /NONEXIST/MYFILE DATA.BIN
```

Also try a missing literal file in an existing directory, alone:
`del NOFILE.TXT` and `copy NOFILE.TXT /ABC`.

**Pass when** each bad or missing source gets one diagnostic whether it
comes first, alone or last, and each valid operand still runs once.

### Program arguments

Run a `.COM` program that prints its default FCB, with the arguments
`LONGFILENAME.TXT` and `ABCDEFGHI.TXT`.

**Pass when** the FCB holds `LONGFILE` with `TXT` and `ABCDEFGH` with
`TXT`, as the CP/M command processor would build them, and a name of
eight characters or fewer is unchanged.

### Banked RAM transfers

On the 512 KiB host, repeat this setup for each write in the table.
After each write, run `base 0` and `dump 0 f`. Address zero should still
contain `AA`.

```text
base 0
poke 0 aa
poke 100 44 55
savebin 100 101 DATA.BIN
base 70000
```

| Write starting at the last byte of RAM | Observed byte at address zero |
| --- | --- |
| `poke ffff 01 02` | `02` |
| `fill ffff 10000 dd` | `DD` |
| `loadbin ffff DATA.BIN` | `55` |

For `loadbin`, use the [actual byte count][bus memory] after applying
the file offset, length and end of file.

**Pass when** a one-byte write to the last address succeeds and each
crossing reports an error with both the last byte and address zero
unchanged. Cover batch and interactive `poke`, `fill`, `loadbin` and
`savebin` on the 64 KiB, 512 KiB and 1 MiB configurations, respecting
the `80000h`–`FFFFFh` RAM window on `MEM_512K_ROM_RAM`. Include nonzero
file offsets and omitted, zero and explicit lengths.

### Scripts

The [interactive test] already ends `INIT.Z8C` with `base 30000` and no
newline, and expects it to run. It passes because the host reads the
file with `host_script_line()`. On the AVR, `cli_readline` calls
avr-libc `fgets`, which the linked Rev 6 image shows returning `NULL`
as soon as `fgetc` reports end of file.

For nesting, put the single line `loop` in `LOOP.Z8C` and enter `loop`.
Also try two scripts that run each other.

**Pass when** the same line reader serves both builds and the existing
test covers it, a board runs the final unterminated line of
`AUTOEXEC.Z8C`, and a script nested past the limit stops with one error
naming the script and returns to the prompt. The two levels that the
current test nests must still work.

### Coleco clock and load checks

In a host mock with a paused guest that changed speed with `SET_SPEED`
(`clkdiv = 10`, `saved_divider = 2`), run `coleco` with a valid ROM, and
again with a missing path, a directory and a failing `mem_loadbin()`.

**Pass when** the valid launch runs at `clkdiv = 5` (4 MHz) and restores
`clkdiv = 2` on exit, and each invalid ROM stops before
`z80_reset_loaded(0)` or `z80_run()`.

### Memory and VRAM dumps

At 80 columns, `dump 0 f` followed by `dump` resumed at `0001F`, skipping
15 bytes. Save the first unprinted address after the last row.

**Pass when** the second dump starts at `00010`, or at `00008` after
`dump 0 7` at 40 columns. Check that `dump 0 0` prints one row, a default
screenful fits `screenheight` without scrolling the header, an end in
the middle of a row works, **Ctrl+C** cancels on a board, and `tmsdump`
ignores `base_addr` and rejects addresses above `3FFFh`.

### Absent video and sound bus state

In a host mock with `tms_detect()` finding no VDP (`tms_base == 0`),
call `z80_reset(0)`, `z80_debug_from(0)`, `cli_tmsdump`, `cli_tmsfill`
and `cli_tmslbin`. Also call `tms_init()` with a mock VDP present, and
`sn76489_mute()` with `FEAT_SN76489=1`.

**Pass when** the calls without a VDP produce no `io_in` or `io_out`
cycle on ports `00h` and `01h`, `tmsreg` reports that no VDP is
installed, `tms_init()` clears all `0x4000` bytes including `3FFFh`, and
`sn76489_mute()` leaves `DATA_INPUT` (`DDRC == 0`) on exit.

### RomWBW startup

Install `RCZ80_z80ctrl_ram.rom` as `/ROMWBW/ROMWBW.ROM`. In an interactive
session, `base 0` followed by `romwbw` reached the boot prompt in 0.15
seconds. A fresh session with `base 10000` and `romwbw` gave no banner
in 12 seconds.

**Pass when** the interactive command boots with the correct mapping
from both `base 0` and a nonzero `base`, without the user resetting
`base` first.

### ROM identification across disk switches

Build host mocks for `FEAT_SIMH_HDSK=0` with `FEAT_BLOCK_DISK=1`, and for
`FEAT_BLOCK_DISK=0` with `FEAT_SIMH_HDSK=1`. Test `identify_rom()`
against `SBC_simh_z80ctrl.rom` and `RCZ80_z80ctrl_ram.rom`.

**Pass when** `SBC_simh_z80ctrl.rom` carries no `"Z8CI\x02"` marker and
is rejected when `FEAT_SIMH_HDSK=0`, and `RCZ80_z80ctrl_ram.rom` is
rejected when `FEAT_BLOCK_DISK=0`.

### Timer counters

In a host mock, start with no mountable volume, read `UPTIME_MS`, run
two path operations and read it again. Separately, set the millisecond
count just below 2³² and read `GET_TICKS` and `GET_SECS` on each side of
the rollover.

**Pass when** `UPTIME_MS` never decreases across a disk initialization,
and the tick and second counters either advance by one step across the
rollover or the [control reference] documents the discontinuity.

### CP/M record position

In the [BDOS test], read sequential record 127 of a file of at least
16,384 bytes, decrement `CR` and write. Open a 1,280-byte file with
`EX = 0` and `CR = 80h`.

**Pass when** the write changes record 127, leaves record 383 and the
file size alone, and the open returns `RC = 10`. If the early rollover
is kept, record the program that was checked and why it is safe.

## Review artifacts

These SHA-256 digests identify the local HEX files and the ROM and disk
used for the host replay. Two independent builds of `ded432d` produced
the same two HEX files. Record the release candidate's digests
separately.

```text
63d4aca4dfbf1cc76c7c837ce7dbf6fa52dde04f70b43d6be3b4dcf026ad101b  rev6/firmware.hex
eaa2f1432d577c25ae58b89d48914f57ced9ed4ba5b2037d6eae9258277a217a  rev4/firmware.hex
903fe647200f483f5fbb69ae98907268338ff200120ea320f6c5cc20ea515577  romwbw/romwbw.rom
1956a118a0064a85340e284a75b6b71cc077b02ea987d5333191e1e18274a5c0  romwbw/hd0.img
```

[altairz80-disk-images.md]: ../../../guides/altairz80-disk-images.md
[ARGS]: ../../../../guest/examples/args.asm
[audit_doxygen.py]: ../../../audit_doxygen.py
[avr.ini]: ../../../../firmware/avr.ini
[avr_flags.py]: ../../../../firmware/scripts/avr_flags.py
[basic-and-pascal.md]: ../../../guides/basic-and-pascal.md
[BDOS reference]: ../../../reference/bdos-service.md
[BDOS test]: ../../../../firmware/test/bdos_mock_test.c
[binary loader]: ../../../../firmware/src/file.c
[board model]: ../../../../firmware/test/integration/board.c
[board smoke test]: ../../hardware-validation.md#run-the-checks
[build-docs.md]: ../../build-docs.md
[build_pages.py]: ../../../build_pages.py
[bus memory]: ../../../../firmware/lib/bus/memory.c
[bus.h]: ../../../../firmware/lib/bus/bus.h
[calendar conversion]: ../../../../firmware/lib/emulation/calendar.c
[changes.py]: ../../../../.github/ci/changes.py
[cheat-sheet.md]: ../../cheat-sheet.md
[coleco.c]: ../../../../firmware/src/coleco.c
[command reader]: ../../../../firmware/src/cli.c
[command table]: ../../../../firmware/src/cli_commands.h
[compatibility rule]: ../../verifying-changes.md#review-the-change
[control handler]: ../../../../firmware/lib/emulation/control.c
[control reference]: ../../../reference/control-interface.md
[control-interface-plan]: ../complete/firmware/control-interface.md
[cpntest.asm]: ../../../../guest/test/cpntest.asm
[custom-firmware.md]: ../../../guides/custom-firmware.md
[debugging example]: ../../../guides/monitor.md#debugging
[development download]: ../../../../README.md#latest-development-build
[disassembler draft]: ../../../drafts/disassembler.md
[earlier Rev 6 runs]: ../complete/builds-tests-and-documentation/automated-rev6-validation.md#rev-6-results
[edits.py]: ../../../../.github/ci/edits.py
[FAT guide]: ../../../guides/cpm-on-fat.md
[FAT wrappers]: ../../../../firmware/lib/util/ffwrap.c
[fat.h]: ../../../../firmware/lib/emulation/fat/fat.h
[FCB helpers]: ../../../../firmware/lib/emulation/bdos/fcb.h
[FCB names]: ../../../../firmware/lib/emulation/bdos/fcb.c
[file open code]: ../../../../firmware/lib/emulation/bdos/metadata.c
[firmware-architecture.md]: ../../firmware-architecture.md
[glossary.md]: ../../../reference/glossary.md
[GREET]: ../../../../guest/examples/greet.asm
[guest FAT rename]: ../../../../firmware/lib/emulation/fat/path.c
[guest README]: ../../../../guest/README.md
[guest tests]: ../../../../firmware/test/integration/guests.py
[guest-assembly.md]: ../../../reference/guest-assembly.md
[guest-build.md]: ../../guest-build.md
[guest-tests.md]: ../../guest-tests.md
[guest_build.py]: ../../../../firmware/scripts/guest_build.py
[host monitor]: ../../host-monitor.md#start-the-monitor
[host_cases.py]: ../../../../firmware/test/host_cases.py
[I/O expander page]: ../../../hardware/io-expander.md
[installation guide]: ../../../guides/firmware-installation.md#first-time-bootloader-programming
[Intel HEX loader]: ../../../../firmware/lib/util/ihex.c
[interactive test]: ../../../../firmware/test/integration/test_interactive.py
[interrupt note]: ../complete/guest-software-and-storage/romwbw-cpnet.md
[lookup rules]: ../../../reference/monitor-commands.md#command-lines-and-paths
[manifest]: ../../ci-and-releases.md#identify-a-package
[mcp23s17.c]: ../../../../firmware/lib/iox/mcp23s17.c
[measuring-performance.md]: ../../measuring-performance.md
[memory commands]: ../../../../firmware/src/memory.c
[memory-wait plan]: ../firmware-features/mwait-debugging.md
[mkdocs.yml]: ../../../mkdocs.yml
[monitor reference]: ../../../reference/monitor-commands.md
[monitor-commands.md]: ../../../reference/monitor-commands.md
[native-programming.md]: ../../../guides/native-programming.md
[new card guide]: ../../../guides/sd-card.md#prepare-a-new-card
[normal loader]: ../../../../firmware/lib/emulation/dma.c
[package integration tests]: ../../host-integration.md#test-a-package-before-copying-it-to-a-card
[plan-guide.md]: ../../plan-guide.md
[port guide]: ../../romwbw-port.md
[PRG header]: ../../../reference/control-interface.md#native-prg-abi
[README]: ../../../../README.md
[reset code]: ../../../../firmware/lib/bus/z80.c
[rev6/checks.py]: ../../../../firmware/test/rev6/checks.py
[rev6/console.py]: ../../../../firmware/test/rev6/console.py
[ROM loader]: ../../../../firmware/src/cpm.c
[romwbw.md]: ../../../guides/romwbw.md
[rtc.c]: ../../../../firmware/lib/peripherals/rtc.c
[SBC_simh_z80ctrl.asm]: https://github.com/jblang/RomWBW/blob/d4f43ac9c4b1c532adc5ab31f9d1be6b18297b01/Source/HBIOS/Config/SBC_simh_z80ctrl.asm
[scratch.txt]: ../../../../firmware/lib/util/scratch.txt
[SD driver]: ../../../../firmware/lib/peripherals/mmc.c
[sd-card-distribution.md]: ../guest-software-and-storage/sd-card-distribution.md
[sd-card.md]: ../../../guides/sd-card.md
[sequential record timings]: ../../measuring-performance.md#time-debugger-operations-and-sequential-records
[simh.py]: ../../../../firmware/test/integration/simh.py
[size baseline]: ../../measuring-performance.md#measure-flash-and-sram
[sn76489.c]: ../../../../firmware/lib/peripherals/sn76489.c
[startup banner]: ../../../../firmware/src/z80ctrl.c
[survey output]: ../../../../firmware/lib/bus/io.c
[tasks.json]: ../../../../firmware/.vscode/tasks.json
[test_board.py]: ../../../../firmware/test/test_board.py
[timer backend]: ../../../../firmware/lib/avr/avr_timer.c
[timing.c]: ../../../../firmware/lib/emulation/simh/timing.c
[tms9918.c]: ../../../../firmware/lib/peripherals/tms9918.c
[upgrade guide]: ../../../guides/sd-card.md#upgrade-an-existing-card
[USBasp check]: alternate-hardware-checks.md#usbasp-bootloader
[verify the package]: ../../ci-and-releases.md#verify-a-guest-release
[z80ctrl.h]: ../../../../firmware/include/z80ctrl.h
[z8crtc.asm]: https://github.com/jblang/RomWBW/blob/d4f43ac9c4b1c532adc5ab31f9d1be6b18297b01/Source/HBIOS/z8crtc.asm
[z8ctest.asm]: ../../../../guest/test/z8ctest.asm
[ZSDOS guide]: ../../zsdos-runtime.md
[ZSDOS source]: ../../../../guest/zsdos.asm
