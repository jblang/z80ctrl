# macOS host checks

**Open · 2026-12-17.** The automated `integration` suite (monitor, Intel HEX
and redirected input, disassembler, guests, and all five `test_terminal` PTY
checks) passed on macOS at `0e1f745` both locally (`galactica`, 1.99s) and on
GitHub Actions (`macos-latest`, run `50228166936`, 1m4s). Local `check`,
packaged `integration-all`, and the manual live interactive console check remain
open. Record the OS, terminal and revision with each remaining result.

## Recorded results

Three macOS-specific fixes resolved the `test_terminal` PTY hang and failures:

- `f56fee1`: Opened PTYs with `O_NOCTTY` in `open_pty()` and `interactive.py`,
  switched `Console.expect()` to non-blocking PTY master I/O, and added
  `faulthandler` diagnostics and a `ProcessLookupError` guard in
  `test_terminal.py`.
- `ae2bccc`: Caught `SIGINT` alongside `SIGTERM` in `interactive.py` so
  headless macOS `launchd` runners (which start jobs with `SIGINT = SIG_IGN`)
  interrupt and restore the terminal cleanly.
- `0e1f745`: Masked the transient macOS/BSD kernel `termios.PENDIN` bit in
  `test_terminal.py` when comparing saved and restored `lflag` values after
  returning from raw mode to `ICANON`.

| Environment | Revision | Check | Result |
| --- | --- | --- | --- |
| Local `galactica` (macOS) | `0e1f745` | `pio run -e host -t integration` | Passed in 1.99s (required `SSL_CERT_FILE` from PlatformIO `penv`'s `certifi` bundle for initial `host_tools.py` archive downloads). |
| GitHub Actions `macos-latest` (`macos-26-arm64`) | `0e1f745` | `integration` (run `50228166936`, job `154911678635`) | Passed in 1m4s. |
| GitHub Actions `macos-latest` (`macos-26-arm64`) | `1129e1f` | `checks`, `guest`, `romwbw` (run #37, `50214346504`) | Passed (`checks` 57s, `guest` 65s, `romwbw` 137s). |

## Remaining automated suites

Run `check` and the [packaged integration suite] locally with `host`. The
redirected input tests cover EOF at the prompt and during guest execution, and
the pseudoterminal tests check terminal recovery after an interrupt and a
failed mount.

## Interactive console check

Check the [interactive target] directly on macOS. Set `Z80CTRL_CARD` to the
extracted Rev 6 `sd_card` directory and `Z80CTRL_IMAGE` to a new file outside
that directory.

1. Edit `ls` with Backspace and check for a single echo. Follow the
   [debugger procedure] using `loadbin 1000 /EXAMPLES/GREET.PRG 2`.
2. Create a HEX fixture from GREET with `savehex 1000 100f IN.HEX`. Clear
   those bytes with `fill 1000 100f 0`, run `loadhex IN.HEX` and
   `savehex 1000 100f OUT.HEX`. Compare the records with `type IN.HEX` and
   `type OUT.HEX`. Both files should contain the same data and EOF records.
3. Pause at the RomWBW menu. Boot `1.0`, run `DIR` and check that Ctrl+C
   reaches CP/M. Press Ctrl+], run `ls`, boot `1.3` and run `DIR` again. Try
   a custom halt key. Each halt should leave one clean prompt.
4. Check that `quit` restores the terminal. Reopen the saved image and read
   back `OUT.HEX`. Quit, unset `Z80CTRL_IMAGE` and start a temporary session.
   The HEX files should be absent and the source card unchanged.

If a live boot fails, keep the transcript, keystrokes, timing and the card or
saved image used to reproduce it. Try the corresponding [scripted boot] with
the same ROM and disk. Record the seed printed by the runner and keep the
trace showing the bank mapping and first fetch. Only scripted boots provide
those diagnostics.

[interactive target]: ../../host-integration.md#start-the-monitor
[debugger procedure]: ../../../guides/monitor.md#debugging
[packaged integration suite]: ../../host-integration.md#test-a-package-before-copying-it-to-a-card
[scripted boot]: ../../host-integration.md#replay-a-boot
