# Windows host checks

**Open · 2026-12-31.** Verify the `host-win` builds and suites, review and
packaging tools, live interactive console, and CP/M 3 disk builder on Windows.
Record the OS, terminal, Python version and revision with each result.

**Priority 2 (Medium importance / Low effort; no boards required).**

The MinGW cross-build linked on Linux, and GitHub Actions `windows-latest`
passed `firmware` (56s), `checks` (91s), `guest` (88s), `integration` (73s),
and `romwbw` (171s) at `1129e1f` (run #37, `50214346504`). Over 100 commits
have landed since then, including the SIMH pseudo-device, CP/M 3 disk builder,
Control Interface Revisions 1 and 2, the 12-slot disk model, `Z8CDSK` /
`Z8CRTC` / `Z8CTMR` / `SNIOS`, `docs/review.py`, `.github/ci/package.py`,
`.github/ci/edits.py`, and Rev 4 packaging. Beyond CI, nothing has been tested
on Windows for a long time.

**Out of scope on Windows:** `run_board.py` (`board`, `board-rehearse`,
`test_board.py`) is Linux-only (`fcntl`, `lsblk`, `udisksctl`, `lrzsz`), and
`sanitize` is unsupported on MinGW GCC 4.9 (`windows_x86@1.2.0`).

## Automated suites and builds

1. Trigger `.github/workflows/native.yml` with `os=windows-latest` and
   `task=all` to refresh the CI baseline.
2. On a machine without a compiler on `PATH`, confirm `windows_x86@1.2.0`
   installs MinGW automatically (hosted runners cannot show this). Check venv
   activation in both PowerShell (`.\scratch\venv\Scripts\Activate.ps1`) and
   Command Prompt (`scratch\venv\Scripts\activate.bat`).
3. Run the local builds and suites:
   - `pio run -e rev6 -e rev4` (both AVR targets, including Rev 4).
   - `pio run -e host-win -t check` (all C mocks including `z80-rev34`, plus
     `test_module_sizes` and `test_avr_flags`).
   - `pio run -e host-win -t sd-card -t mtools` (verify Windows `mtools.exe`
     built with `firmware/scripts/mingw/` and incremental guest builds).
   - `pio run -e host-win -t romwbw` — verify the `python3.c` launcher
     (`Z80CTRL_PYTHON`, including a Python path with spaces if applicable),
     `BuildShared.cmd` (`CPNET/Build.cmd` → `mkndos3.py` → `cpn12z8c.lbr` /
     `cpn3z8c.lbr`), `BuildROM.cmd RCZ80 z80ctrl_ram RCZ80_z80ctrl_ram`, and
     `BuildImages.cmd` (`BuildDsk.ps1` mtime check).
   - `pio run -e host-win -t integration` and
     `pio run -e host-win -t integration-all` (seeds `0` and `42`, covering
     `Z8CDSK0:`, `Z8CRTC`, `Z8CTMR`, CP/NET, SIMH and redirected EOF), plus
     the [packaged integration suite] on an extracted `z80ctrl.zip` `sd_card`.

## Review, packaging and documentation tools

- `python -B -m unittest discover -s .github/ci` (`edits.py`, `package.py`,
  `plan.py` and `review.py` unit tests on Windows paths and line endings).
- `python -B docs/review.py check` (exercises `HOST="host-win"`, `rev6`/`rev4`,
  `check`, `integration`, `check_links.py`, `edits.py` and `git diff --check`).
- `python -B docs/review.py clients guest/build/sd-card scratch/win-clients`
  (exercises Windows `cpmtools/cpmcp.exe` extraction in `review.py` to compare
  installed and archived `SNIOS.SPR` and `NDOS3.COM`).
- `python -B docs/review.py size scratch/win-size` and
  `python -B firmware/scripts/module_sizes.py rev6` (checks `avr-gcc`,
  `avr-size` and `avr-objdump` invocation on Windows — note that
  `.github/ci/package.py` invokes `toolchain-atmelavr/bin/avr-gcc` without an
  `.exe` suffix).
- `python -B docs/review.py package scratch/win-release` (end-to-end local
  `z80ctrl.zip` creation, manifest check, client verification and extracted
  package integration at seeds 0 and 42).
- `pio run -e host-win -t check-links` (and if Doxygen and MkDocs are
  installed locally, `audit-doxygen` and `pages`, checking `-X utf8` and
  Windows paths in `build_pages.py`; optionally `guest-compare` if
  `sjasmplus.exe` is installed).

## Interactive console check

`test_terminal.py` is POSIX-only (`os.name == "posix"`), so Win32
`GetConsoleMode`/`SetConsoleMode`/`ReadConsoleInputA`/`CONOUT$` and
`interactive.py:seed()` (opening `image.open("xb")` while `mtools.exe` formats
and copies into the image) have no automated coverage on Windows.

Check the [interactive target] directly on Windows in both **Windows Terminal
(PowerShell)** and **classic Command Prompt (`cmd.exe`)**; record any
Mintty/Git Bash differences separately if tried. Set `Z80CTRL_CARD` to the
extracted `z80ctrl.zip` `sd_card` directory and `Z80CTRL_IMAGE` to a new file
outside that directory.

1. Edit `ls` with Backspace and check for a single echo. Follow the
   [debugger procedure] using `loadbin 1000 /EXAMPLES/GREET.PRG 6`.
2. Create a HEX fixture from GREET with `savehex 1000 100f IN.HEX`. Clear
   those bytes with `fill 1000 100f 0`, run `loadhex IN.HEX` and
   `savehex 1000 100f OUT.HEX`. Compare the records with `type IN.HEX` and
   `type OUT.HEX`. Both files should contain the same data and EOF records.
3. Pause at the RomWBW menu. Boot `1.0`, run `DIR` and check that Ctrl+C
   reaches CP/M. Press Ctrl+], run `ls`, boot `1.3` and run `DIR` again. Try
   a custom halt key. Each halt should leave one clean prompt.
4. Check that `quit` restores the terminal. Reopen the saved image and read
   back `OUT.HEX`. Quit, unset `Z80CTRL_IMAGE` and start a temporary session.
   The HEX files should be absent and the source card unchanged. Also check
   terminal recovery after interrupting the runner and after a failed mount.
5. Check post-`1129e1f` interactive workflows:
   - **RomWBW CP/NET, RTC and timer:** `share C /TESTS`, boot `1.0`, confirm
     `Z8CDSK0:`, run `CPNETLDR`, `NETWORK K:=C:[0]`, `DIR K:`, `TIMER` and
     `WDATE`, halt cleanly with Ctrl+], and run `unshare C`.
   - **SIMH AltairZ80:** `mount I: /SIMH/HD.DSK`, `boot /SIMH/CPM2.DSK`, run
     `R`/`W` and `PIP` to `I:`, then `boot /SIMH/CPM3.DSK` and `DIR` (exercises
     12-slot mounts and Windows `mtools` interactively).

If a live boot fails, keep the transcript, keystrokes, timing and the card or
saved image used to reproduce it. Try the corresponding [scripted boot] with
the same ROM and disk. Record the seed printed by the runner and keep the
trace showing the bank mapping and first fetch. Only scripted boots provide
those diagnostics.

## CP/M 3 disk builder

The [CP/M 3 disk builder] has never been run on Windows. Follow its
instructions with `host-win`, but write the result to a scratch file instead of
the packaged asset. The script should finish its own checks and leave both
source disks unchanged. Boot the new disk and run `DIR`. Record the mtools
build used and compare the disk's SHA-256 with `guest/assets/CPM3.DSK`. If they
differ, find out which files or timestamps changed.

## Serial upload and monitor (optional, with a board attached)

- Test `pio run -e rev6 -t upload` (and/or `rev4`) over a Windows `COM` port
  via AVRDUDE.
- Test `pio device monitor` (`monitor_eol = CR`, `monitor_raw = yes` in
  [avr.ini]) to confirm clean CR/CRLF handling and Ctrl+] passthrough on a
  Windows serial terminal.

[avr.ini]: ../../../../firmware/avr.ini
[CP/M 3 disk builder]: ../../guest-build.md#regenerate-the-packaged-cpm-3-disk
[debugger procedure]: ../../../guides/monitor.md#debugging
[interactive target]: ../../host-monitor.md#start-the-monitor
[packaged integration suite]: ../../host-integration.md#test-a-package-before-copying-it-to-a-card
[scripted boot]: ../../host-integration.md#replay-a-boot
