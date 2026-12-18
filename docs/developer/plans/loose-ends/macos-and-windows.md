# macOS and Windows host checks

**Open · 2026-12-17.** Run the native console and Intel HEX checks on macOS
and verify the full host suite and live console on Windows. Record the OS,
terminal and revision with each result.

The earlier PlatformIO tests ran on macOS, while the new console and Intel
HEX tests still need a native run there. The MinGW cross-build linked on
Linux, and Windows has yet to run the local tests or the live console.

## Automated suites

Run `check`, `integration` and the [packaged integration suite] on each
system. Use `host` on macOS and `host-win` on Windows. The redirected input
tests cover EOF at the prompt and during guest execution. On macOS the
pseudoterminal tests also check terminal recovery after an interrupt and a
failed mount.

## Interactive console check

Check the [interactive target] directly on each system. Set `Z80CTRL_CARD`
to the extracted Rev 6 `sd_card` directory and `Z80CTRL_IMAGE` to a new
file outside that directory.

1. Edit `ls` with Backspace and check for a single echo. Follow the
   [debugger procedure] using `loadbin 1000 /EXAMPLES/GREET.PRG 2`.
2. Create a HEX fixture from GREET with `savehex 1000 100f IN.HEX`.
   Clear those bytes with `fill 1000 100f 0`, run `loadhex IN.HEX` and
   `savehex 1000 100f OUT.HEX`. Compare the records with `type IN.HEX`
   and `type OUT.HEX`. Both files should contain the same data and EOF
   records.
3. Pause at the RomWBW menu. Boot `1.0`, run `DIR` and check that
   Ctrl+C reaches CP/M. Press Ctrl+], run `ls`, boot `1.3` and run
   `DIR` again. Try a custom halt key. Each halt should leave one
   clean prompt.
4. Check that `quit` restores the terminal. Reopen the saved image and
   read back `OUT.HEX`. Quit, unset `Z80CTRL_IMAGE` and start a temporary
   session. The HEX files should be absent and the source card unchanged.
   On Windows, also check terminal recovery after interrupting the
   runner and after a failed mount.

If a live boot fails, keep the transcript, keystrokes, timing and the
card or saved image used to reproduce it. Try the corresponding
[scripted boot] with the same ROM and disk. Record the seed printed by
the runner and keep the trace showing the bank mapping and first fetch.
Only scripted boots provide those diagnostics.

[interactive target]: ../../host-integration.md#start-the-monitor
[debugger procedure]: ../../../guides/monitor.md#debugging
[packaged integration suite]: ../../host-integration.md#test-a-package-before-copying-it-to-a-card
[scripted boot]: ../../host-integration.md#replay-a-boot
