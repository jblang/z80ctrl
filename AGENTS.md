# Working on z80ctrl

Start at the [documentation index](docs/README.md) and
[developer guide](docs/developer/README.md).

Run builds, tests, and documentation checks from the repository root
inside the sandbox. Do not request elevated access for routine checks.
If PlatformIO cannot write to `~/.platformio`, set `PLATFORMIO_CORE_DIR`
to a fresh directory under `/tmp`. Copy the required cached platforms
and packages into its `platforms/` and `packages/` directories. You can
symlink the installed AVR toolchain into `packages/` to avoid copying it.

- Firmware changes use `pio run -e rev6` and `pio run -e host -t check`.
  Use `host-win` for PlatformIO host targets on Windows. Follow the
  [hardware checklist](docs/developer/hardware-validation.md)
  with disposable media for board and guest integration checks.
- Guest assembly changes use `pio run -e host -t guest` and
  `pio run -e host -t guest-compare` with SjASMPlus on the path to check
  all 13 binaries against the pinned z80asm build.
- Run `pio run -e host -t integration` for monitor and guest scenarios.
  For [packaged tests](docs/developer/host-integration.md), set `Z80CTRL_CARD`
  to the extracted `sd_card` directory and use `-t integration-all`.
- Monitor command changes need the handler in [firmware/src](firmware/src),
  [command table](firmware/src/cli_commands.h),
  [command reference](docs/reference/monitor-commands.md), and
  [dispatch mock](firmware/test/cli_mock_test.c) checked together.
- DMA layout changes need the [service header and handler](firmware/lib/emulation),
  [assembly library](guest/z80ctrl.asm), [wire reference](docs/reference/dma-and-byte-io.md),
  [guest call reference](docs/reference/guest-assembly.md),
  and affected [host mocks](firmware/test) and [guest suites](docs/developer/guest-tests.md)
  checked together. HBIOS changes belong in the `guest/RomWBW/` submodule.
  See the [RomWBW build guide](docs/developer/romwbw-port.md#build-the-rom-and-disk-image).
- Documentation changes use `pio run -e host -t check-links` or
  `python3 docs/check_links.py`. Use `-t audit-doxygen` for the firmware
  reference and `-t pages` for a local site preview.
  Verify changed examples with the equipment and inputs they name. Use
  serial port placeholders.
  Keep current procedures and reference material in the guides or references.
  Track [open plans](docs/developer/plans/README.md) under `docs/developer/plans/`.
  When a plan is complete, move it to
  [`docs/developer/plans/complete/`](docs/developer/plans/complete/README.md),
  keep the original plan and its outcome in the same document, and update both indexes.

## Compatibility and protocol changes

- Before public release, an unreleased z80ctrl interface can change incompatibly
  when the benefit justifies updating its callers. Favor a design worth supporting
  long term. Explain the tradeoff and update affected bundled callers and docs
  together. Once an interface ships publicly, preserve compatibility by default
  and account for how existing users will upgrade when considering a break.
- Before expanding a compatibility layer, name a representative application
  or workload and the observable result it needs. Use that case to decide
  which behavior to implement and to verify it.
- For protocol changes, exercise discovery and a representative request
  using the firmware and guest artifacts users install. If a client ships
  inside a disk image or archive, test the packaged copy. Check that an
  incremental rebuild replaces it when its source changes.

## Flash and SRAM

- For changes that affect the AVR firmware image, record the Rev 6 flash and
  static SRAM totals before and after the change. Use the same toolchain,
  flags, and enabled features. Name the baseline and report both totals and
  signed deltas in bytes. For a task in a dirty tree, use its starting state
  so the comparison measures that task's contribution.
- Keep size reviews within the requested feature or PR. Look first for
  redundant code, data, and buffers it introduces. When proposing a cut,
  give the measured saving and explain which application behavior or
  performance would change.
- Preserve correctness and prioritize speed on frequent operations such as
  sequential record I/O. Prefer simple code on uncommon paths. Justify extra
  flash or SRAM on a hot path with measurements. Static SRAM totals exclude
  the stack and heap, so call out changes that materially increase peak use.
