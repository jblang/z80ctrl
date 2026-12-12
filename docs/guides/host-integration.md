# Test the monitor and guest software without a board

You can run the monitor's file commands, try the bundled guest programs
and boot RomWBW on your computer. The integration tests compile the monitor
and firmware services for your host and run Z80 code on an emulated CPU.
The tests supply the commands and keystrokes automatically. There is no
interactive prompt, firmware upload or serial connection.

## Try the monitor first

Start in the root of a z80ctrl source checkout. You'll need Python 3.9 or
later, Clang or GCC, and the mtools commands `mformat`, `mmd`, `mcopy`,
`mdir` and `mtype` on your path. The monitor test needs no assembler or
SD card files.

```sh
python3 firmware/test/run_integration.py monitor --keep
```

Look for `Integration checks passed.` and the directory printed after
`Retained`. Open `monitor.log` there. The test changes to `/TESTS`, lists
both that directory and the root, then copies, moves and deletes files.
It checks the resulting `monitor.img` with mtools. For example, deleting
`/SAME.TXT` must leave `/TESTS/SAME.TXT` intact. Some commands deliberately
use invalid paths to check the error messages.

## Choose what to run

| Group | What it checks | Files needed |
| --- | --- | --- |
| `monitor` | File commands, image mounts and directory shares | The runner creates the files |
| `guests` | Native examples, a standalone CP/M program and the [guest suites](developer.md#guest-test-suites) | Fresh build or staged guest binaries |
| `both` (default) | Monitor and guests | Same as `guests` |
| `romwbw` | Boot menu, CP/M 2.2 and banked CP/M 3, including relaunches | Staged ROM and combo disk |
| `all` | All three groups | Guest binaries, ROM and combo disk |

For a fresh build, install [GNU Make and a guest assembler](../../guest/README.md#build-the-guest-software)
and initialize the RomWBW submodule for the ZSDOS license. Run the default
checks with z80asm using the following command. For SjASMPlus, add
`--assembler sjasmplus`.

```sh
python3 firmware/test/run_integration.py
```

## Test a package before copying it to a card

Use `--card` to read existing files. Give it the directory containing
`examples/`, `tests/`, `zsdos.bin` and `romwbw/`. The runner copies the
required files to disposable FAT images. Writes during a test stay in
those images. Each case starts fresh, except that a relaunch within a
case keeps the previous guest's RAM and disk state.

For a [locally staged card](../../guest/README.md#build-the-guest-software)
with [RomWBW built](romwbw.md#build-the-rom-and-disk-image), run

```sh
python3 firmware/test/run_integration.py all --card guest/build/sd-card --keep
```

For an [extracted Rev 6 package](../../guest/README.md#get-the-guest-binaries),
substitute the path to its `sd_card` directory. Using `--card` skips guest
assembly. The host C compiler and mtools are still required.

## Replay a boot

The RomWBW group defaults to `guest/build/sd-card/romwbw/romwbw.rom` and
`hd0.img` in the same directory. You can also pass `--card` as above.

```sh
python3 firmware/test/run_integration.py romwbw --seed 42 --keep
```

Compare `bare.log` with `ls.log` to see the effect of listing the directory
before boot. In `cpm3.log`, look for the boot menu, the selection `1.3`,
the CP/M prompt and a second boot menu. The runner sends Ctrl+Y to leave
CP/M and again to stop the second boot. Both halt-key messages are expected.

In `cpm3.trace`, `RX=19` is Ctrl+Y in hexadecimal. A value of `watch=1`
indicates a pending halt request. Check that the next `first fetch` has
`watch=0`. The seed controls the delay after prompts and the alternate
starting bank in the `banks` case. Use the same seed, binaries and source
revision to repeat a run. The default seed is 0.

## Investigate a failure

- Rerun the failing group with `--keep`. Otherwise the runner removes
  its temporary directory even on failure. Allow extra space for the
  RomWBW group, which makes several 64 MiB disk images.
- Read the case's `.log` for console output and `.trace` for diagnostics.
  The `.img` file contains the filesystem after the run. A successful
  monitor test can have an empty trace.
- In `aciatest-no-alias.log`, the expected `FAIL: uart_altair_map (FF)`
  confirms that ACIATEST detects a missing port. The short-floppy case
  checks that DSKTEST refuses the image and leaves its bytes unchanged.
  The runner reports a failure if either safeguard stops working.
- At 100 million guest cycles the runner reports recent instruction fetches,
  bank selections and available I/O details. A separate 90-second limit
  applies to each host process. A host timeout may leave a partial log.

For compiler settings and details of the emulated board, see the
[developer guide](developer.md#run-the-host-integration-tests).
Use the [hardware checks](developer.md#validate-on-hardware) for electrical
signals, interrupt timing and real SD media.
