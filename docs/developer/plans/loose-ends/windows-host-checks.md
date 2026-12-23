# Windows host checks

**Open · 2026-12-23.** Verify the full `host-win` suite locally, run the live
interactive console and rebuild the CP/M 3 disk on Windows. Record the OS,
terminal and revision with each result.

The MinGW cross-build linked on Linux, and GitHub Actions `windows-latest`
passed `firmware` (56s), `checks` (91s), `guest` (88s), `integration` (73s),
and `romwbw` (171s) at `1129e1f` (run #37, `50214346504`). Local Windows
verification and the live interactive console check remain open.

## Automated suites

On a machine without a compiler, check that PlatformIO installs one
automatically. Hosted runners can't show this. Then run `check`, `integration`
and the [packaged integration suite] with `host-win`. The redirected input
tests cover EOF at the prompt and during guest execution.

## Interactive console check

Check the [interactive target] directly on Windows. Set `Z80CTRL_CARD` to the
extracted Rev 6 `sd_card` directory and `Z80CTRL_IMAGE` to a new file outside
that directory.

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

[CP/M 3 disk builder]: ../../guest-build.md#regenerate-the-packaged-cpm-3-disk
[interactive target]: ../../host-monitor.md#start-the-monitor
[debugger procedure]: ../../../guides/monitor.md#debugging
[packaged integration suite]: ../../host-integration.md#test-a-package-before-copying-it-to-a-card
[scripted boot]: ../../host-integration.md#replay-a-boot
