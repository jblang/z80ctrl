# macOS host checks

**Complete · 2026-12-17.** After three macOS PTY fixes (`f56fee1`, `ae2bccc`,
`0e1f745`), all automated host suites (`check`, `integration`, and the
[packaged integration suite] `integration-all`) plus a live interactive console
session passed locally on `galactica` (macOS 27.2.1, arm64).

## Outcome

### Fixes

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

### Recorded results

| Environment | Revision | Check | Result |
| --- | --- | --- | --- |
| Local `galactica` (macOS 27.2.1, arm64, Apple clang 21.0.0) | `932db28` | `pio run -e host -t check` | Passed in 7.92s (60 C host checks, ATmega1284P and AVR128DB64 AVR device header checks, and 15 host-tool Python unit tests). |
| Local `galactica` (macOS 27.2.1, arm64, Apple clang 21.0.0) | `932db28` | `Z80CTRL_CARD=... pio run -e host -t integration-all` (packaged Rev 6 `sd_card`, RomWBW `c58179c`) | Passed in 8.67s (monitor, redirected console, guests, 11 scripted RomWBW/CP/NET cases at seed 0, and all 5 PTY `test_terminal` sessions including CP/M 2.2, CP/M 3 and custom halt key). |
| Local `galactica` (macOS 27.2.1, arm64, `zsh`) | `932db28` | `Z80CTRL_CARD=... pio run -e host -t interactive` (packaged Rev 6 `sd_card`) | Passed manual spot check (see below). |
| Local `galactica` (macOS) | `0e1f745` | `pio run -e host -t integration` | Passed in 1.99s (required `SSL_CERT_FILE` from PlatformIO `penv`'s `certifi` bundle for initial `host_tools.py` archive downloads). |
| GitHub Actions `macos-latest` (`macos-26-arm64`) | `0e1f745` | `integration` (run `50228166936`, job `154911678635`) | Passed in 1m4s. |
| GitHub Actions `macos-latest` (`macos-26-arm64`) | `1129e1f` | `checks`, `guest`, `romwbw` (run #37, `50214346504`) | Passed (`checks` 57s, `guest` 65s, `romwbw` 137s). |

### Live interactive console session and deviations

The manual live session on `galactica` (`932db28`, packaged Rev 6 `sd_card`)
ran with a temporary image (`Z80CTRL_IMAGE` unset) and directly exercised:

- `ls`, `base 0`, `loadbin 1000 /EXAMPLES/GREET.PRG 2`, and `run 1000`.
- Debugger stop and watch flow: `break opfetch 1000`, `debug 1000`,
  `watch opfetch 1000 100f`, and `c`, tracing `1003h` (`ld hl, 13b8h`),
  `1006h` (`call 1081h`), greeting output, and `1009h` (`halt`).
- Intel HEX round trip: `fill 0 ffff asc`, `savehex 0 ff test.hex`,
  `fill 0 ffff 0`, `loadhex test.hex` (256 bytes reloaded), confirmed with
  `dump 0` (also confirmed error handling on missing `in.hex`).
- RomWBW boot menu (`romwbw`), booting slice `1.0` (CP/M 2.2), running `dir`,
  and returning cleanly to `z80ctrl:/>` with Ctrl+].

Compared to the original manual checklist below, Backspace editing,
`Z80CTRL_IMAGE` persistence/reopen, guest Ctrl+C, CP/M 3 (`1.3`) relaunch,
custom halt key (`^E`), `quit` terminal restoration, and source-card
immutability were not re-typed manually; all of them passed on `galactica`
under the automated macOS PTY sessions (`test_terminal.py`) in packaged
`integration-all` at `932db28`.

## Original interactive console checklist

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

[interactive target]: ../../../host-integration.md#start-the-monitor
[debugger procedure]: ../../../../guides/monitor.md#debugging
[packaged integration suite]: ../../../host-integration.md#test-a-package-before-copying-it-to-a-card
[scripted boot]: ../../../host-integration.md#replay-a-boot
