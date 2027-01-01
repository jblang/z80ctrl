# Run the monitor on your computer

You can try the z80ctrl monitor, step through your own Z80 programs and boot
CP/M without a board. This page is for anyone with a [source checkout and the
development tools]. The monitor is the same code that runs on the AVR,
connected to an emulated Z80, 512 KiB of banked RAM and a FAT disk image.

Run PlatformIO from the repository root. Use `host` with Clang or GCC on macOS
and Linux, or `host-win` with PlatformIO's MinGW on Windows. To test a change
with scripted sessions, see [Host integration tests].

## Start the monitor

```sh
git submodule update --init guest/RomWBW
pio run -e host -t interactive
```

The `interactive` target assembles the guests and stages them in
`guest/build/sd-card/`. Staging requires the RomWBW submodule for the
ZSDOS license. To boot RomWBW, [build the ROM and disk image] separately
or supply the `sd_card` directory from the [release package].

The [launcher] runs the monitor in the current terminal. The monitor
executes `/AUTOEXEC.Z8C` at startup if present. Live sessions have no
cycle or time limit.

At the `z80ctrl:/>` prompt, change to the directory containing the sample
programs and run the greeting example. Enter `quit` to leave the monitor.

```text
z80ctrl:/>cd /examples
z80ctrl:/EXAMPLES>greet
Hello from my program!
z80ctrl:/EXAMPLES>quit
```

- At the prompt, **Ctrl+C** cancels the current line. During a listing
  such as `dump`, the host leaves the key queued until the next prompt.
- While the Z80 runs, **Ctrl+C** goes to the guest. **Ctrl+]** or the
  configured halt key returns to the monitor.
- At the monitor prompt, `quit` closes the image and exits. The launcher
  restores the terminal settings.

The [monitor guide] shows how to load programs, manage files and use the
debugger. The host build has no video or serial file transfers. See [how the
host runs a guest] for the other differences from a board.

## Select the card and image

The launcher copies the source directory into a writable 128 MiB FAT image.
Writes leave the source directory untouched. By default the launcher
discards the image on exit.

| Variable | Effect |
| --- | --- |
| `Z80CTRL_CARD` | Use an existing directory as the card root and skip guest assembly and staging. |
| `Z80CTRL_IMAGE` | Create or reopen a persistent image at this path outside the source directory. |

```sh
Z80CTRL_CARD=sd_card Z80CTRL_IMAGE=session.img pio run -e host -t interactive
```

An existing image takes precedence over `Z80CTRL_CARD`. Reopening it
preserves disk contents and starts the Z80 with fresh RAM. Only one
monitor can open an image at a time. Use `quit` to release it or choose
a different image for each session.

After rebuilding guests or switching cards, omit `Z80CTRL_IMAGE` or
choose a new filename to pick up the changed files.

[launcher]: ../../firmware/test/integration/interactive.py
[release package]: ../../README.md#latest-development-build
[build the ROM and disk image]: romwbw-port.md#build-the-rom-and-disk-image
[source checkout and the development tools]: README.md#set-up-a-fresh-checkout
[Host integration tests]: host-integration.md
[monitor guide]: ../guides/monitor.md
[how the host runs a guest]: host-integration.md#how-the-host-runs-a-guest
