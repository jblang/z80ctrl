# macOS host checks

**Complete · 2026-12-17.** Three fixes to pseudoterminal (PTY) handling got the
interactive terminal tests (`test_terminal`) working on macOS. Afterward
`check`, `integration` and the [packaged integration suite] passed, along with
a live console session.

## Outcome

| Commit | Problem | Fix |
| --- | --- | --- |
| `f56fee1` | `test_terminal` hung. | Open PTYs with `O_NOCTTY` and use nonblocking I/O in `Console.expect()`. Added `faulthandler` diagnostics and a guard for `ProcessLookupError`. |
| `ae2bccc` | Jobs started by `launchd` ignore SIGINT, so an interrupt did not restore the terminal cleanly. | Catch SIGINT alongside SIGTERM in `interactive.py`. |
| `0e1f745` | The kernel's temporary `PENDIN` bit made restored settings look different. | Mask the bit when comparing terminal settings. |

### Recorded results

Local runs used `galactica` with macOS 27.2.1 on arm64 and Apple clang
21.0.0. The package was the extracted Rev 6 `sd_card` with RomWBW `c58179c`.

| Where | Revision | Check | Result |
| --- | --- | --- | --- |
| Local | `932db28` | `check` | 7.92 s. 60 C host checks, both AVR header checks and 15 Python tests. |
| Local | `932db28` | `integration-all` | 8.67 s. Monitor, guests, 11 RomWBW and CP/NET cases at seed 0 and five PTY sessions. |
| Local | `932db28` | `interactive` | Passed the session below. |
| Local | `0e1f745` | `integration` | 1.99 s. The first tool download needed `SSL_CERT_FILE` set to PlatformIO's `certifi` bundle. |
| GitHub `macos-26-arm64` | `0e1f745` | `integration` | 1 min 4 s, run `50228166936`, job `154911678635`. |
| GitHub `macos-26-arm64` | `1129e1f` | `checks`, `guest`, `romwbw` | 57 s, 65 s and 137 s, run #37 (`50214346504`), before the three fixes. |

### Live console session

The session used the packaged card and a temporary image.

- Loaded and ran GREET, then stopped at 1000h and watched it step through
  1003h, 1006h and 1009h.
- Saved, cleared and reloaded 256 bytes of Intel HEX. A missing file gave
  an error and left the prompt usable.
- Booted CP/M 2.2 from slice `1.0`, ran `dir` and returned to the monitor
  with Ctrl+].

## Original plan

Check the [interactive console] by hand on macOS with the packaged card and
a persistent image. The checklist covered line editing, the [debugger],
Intel HEX files, both CP/M versions, a custom halt key and terminal recovery.
The [full plan] has each step, and the [Windows checks] use a similar list.

We left these steps to the automated PTY sessions, which passed at `932db28`.

- Backspace editing and Ctrl+C in a guest
- CP/M 3 after CP/M 2.2, and the custom halt key
- Reopening a saved image and restoring the terminal on `quit`
- Leaving the source card unchanged

[packaged integration suite]: ../../../host-integration.md#test-a-package-before-copying-it-to-a-card
[interactive console]: ../../../host-monitor.md#start-the-monitor
[debugger]: ../../../../guides/monitor.md#debugging
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/builds-tests-and-documentation/macos-host-checks.md
[Windows checks]: ../../builds-tests-and-documentation/windows-host-checks.md
