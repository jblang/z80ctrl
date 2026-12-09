# Working on z80ctrl

Start at the [documentation index](docs/README.md) and
[developer guide](docs/guides/developer.md). Run these checks
from the repository root.

- Firmware changes use `pio run -e rev6` and
  `python3 firmware/test/run_host_tests.py`. Follow the
  [hardware checklist](docs/guides/developer.md#validate-on-hardware)
  with disposable media for board and guest integration checks.
- Guest assembly changes use `make -C guest ASSEMBLER=z80asm` and
  `make -C guest ASSEMBLER=sjasmplus`. Compare ignored outputs under
  `guest/build/` with the tracked `.prg`, `cpmhello.com`, and `bdos.bin` in
  `guest/`. Keep affected tracked binaries in sync with their sources.
- Monitor command changes need the handler in [firmware/src](firmware/src),
  [command table](firmware/src/cli_commands.h),
  [command reference](docs/reference/monitor-commands.md), and
  [dispatch mock](firmware/test/cli_mock_test.c) checked together.
- DMA layout changes need the [service header and handler](firmware/lib/emulation),
  [assembly library](guest/z80ctrl.asm), [wire reference](docs/reference/dma-and-byte-io.md),
  [guest call reference](docs/reference/guest-assembly.md),
  and affected [host mocks](firmware/test) and [guest suites](docs/guides/developer.md#guest-test-suites)
  checked together. HBIOS changes belong in the separate `guest/RomWBW/`
  checkout. See the [RomWBW build guide](docs/guides/romwbw.md#build-the-rom-and-disk-image).
- Documentation changes use `python3 docs/check_links.py`.
  Verify changed examples with the equipment and inputs they name. Use
  serial port placeholders.
  Keep procedures and reference material in the guides or references so
  completed plans can be removed without breaking documentation links.
