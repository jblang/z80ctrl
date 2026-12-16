# z80ctrl developer guide

To build the Rev 6 firmware and run the host unit tests, run these commands
from the repository root. On Windows, use `host-win` in place of `host`.

```sh
pio run -e rev6
pio run -e host -t check
```

- [Firmware architecture](firmware-architecture.md) — [source map](firmware-architecture.md#source-map) and [handlers and matching tests](firmware-architecture.md#handlers-and-matching-tests)
- [Firmware builds and unit tests](firmware-build.md) — see also [guest builds](../../guest/README.md#build-the-guest-software) and [RomWBW builds](romwbw-port.md#build-the-rom-and-disk-image)
- [RomWBW port](romwbw-port.md)
- [Standalone ZSDOS runtime](zsdos-runtime.md)
- [Host integration tests](host-integration.md)
- [Rev 6 hardware checks](hardware-validation.md)
- [Guest test suites](guest-tests.md)
- [Documentation builds](build-docs.md)
- [CI and release packaging](ci-and-releases.md)
- [Style guide](style-guide.md)
- [Open plans](plans/README.md) and [completed plans](plans/complete/README.md)
