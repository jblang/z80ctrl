# Interactive host console

It would be handy to boot RomWBW on a computer, return to the monitor
and try a second boot by hand. The [host tests](complete/test-harness.md#outcome)
already do this in [PlatformIO](../host-integration.md) and [CI](../ci-and-releases.md),
but a script supplies every keystroke. The proposed console would let you
type monitor commands and run guest programs in the same terminal,
keeping RAM, bank selection and the mounted FAT image between commands.

You can already [replay a scripted session](../host-integration.md) to
investigate a failure. For checks that need a physical board, see the
[Rev 6 checklist](guest-service-board-tests.md).

Today the [host executable](../../../firmware/test/integration/main.c) sends
commands straight to `cli_dispatch`. The board model matches output prompts
and injects timed replies. A [boot experiment](complete/romwbw-boot-hang.md#silent-relaunch)
also passed scripted commands through UART0 and the firmware's cooked
terminal input. All eight trials reached the menu, including variations
with CR, LF, CRLF and a delayed LF. Live keyboard input is still missing.

## Proposed implementation

- Add a PlatformIO target such as `pio run -e host -t interactive`
  (`host-win` on Windows). Reuse the existing executable and
  [image fixtures](../../../firmware/test/integration/fixtures.py). Check that
  the child process can use the terminal directly on each platform.
- Seed a disposable writable FAT image from the staged card or the
  extracted `sd_card` selected by `Z80CTRL_CARD`. Leave the source files
  untouched. Allow an explicit choice to keep and reopen a session image.
- Use the [firmware terminal](../../../firmware/lib/util/term.c) for line
  editing and the [monitor](../../../firmware/src/cli.c) for command dispatch.
  Handle EOF explicitly since `cli_loop` repeats on EOF.
  Flush prompts even when they have no trailing newline.
- While the Z80 runs, poll the keyboard without blocking emulation. Feed
  bytes through `host_uart_rx(0, byte)` and the production receive interrupt.
  Let the guest handle echo and Ctrl+C. Pressing the configured halt key
  (**Ctrl+]** by default) should return to the monitor once,
  leaving the next command line clean. Choose a separate shortcut to exit
  the host process.
- Disable scripted replies, the 100 million cycle budget and the runner's
  90-second timeout only for interactive sessions. Restore terminal settings
  and flush and close the image on exit, EOF or error.

## Verify a session

1. At `z80ctrl:/>`, edit and run `ls`, launch a bundled guest and return
   to the prompt. Check that characters echo once and the guest keeps
   running while the keyboard is idle.
2. Run `romwbw` with the packaged card, select `1.0` for CP/M 2.2 and run
   `DIR`. Press **Ctrl+]**, run `ls`, then launch `romwbw` again and select
   `1.3` for banked CP/M 3. Check that both boots accept manual input.
3. Verify that a file written in the session survives reopening a saved
   image. Check terminal recovery on normal exit and after an error.
4. Repeat on Linux, macOS and Windows. Confirm that `integration` and
   `integration-all` still run unattended with their original limits.
   Document the verified launch, exit and image options in the
   [host integration guide](../host-integration.md).

If a relaunch fails, capture the input sequence and timing, RAM seed,
bank mapping and first instruction fetch for a [scripted replay](../host-integration.md#replay-a-boot).
Reset timing and UART noise still need confirmation on the Rev 6 board.
