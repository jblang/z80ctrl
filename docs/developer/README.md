# z80ctrl developer guide

To build the Rev 6 firmware and run the host unit tests, run these commands
from the repository root. On Windows, use `host-win` in place of `host`.

```sh
pio run -e rev6
pio run -e host -t check
```

## Firmware and guest software

- Follow the [coding conventions](coding-style.md) for C and Z80 assembly.
- [Firmware architecture](firmware-architecture.md) explains how the AVR
  and Z80 share the bus. Start with the [source map](firmware-architecture.md#source-map)
  to find a subsystem or look up the [AVR driver interfaces](../../firmware/lib/avr/README.md).
- [Monitor implementation](monitor-implementation.md) covers command dispatch,
  memory access, [floppy boot](monitor-implementation.md#altairz80-floppy-boot),
  the [disassembler](monitor-implementation.md#z80-disassembler) and ZMODEM.
- [Standalone ZSDOS runtime](zsdos-runtime.md) follows a COM program from
  launch through CALL 5 to a [BDOS mailbox request](zsdos-runtime.md#bdos-mailbox-layout).
- [RomWBW port](romwbw-port.md) covers bank switching, HBIOS drivers and
  [file copies between local and CP/NET drives](romwbw-port.md#copy-between-local-and-mapped-drives).

## Build and test

| Change | Build | Verify |
| --- | --- | --- |
| AVR firmware | [Build Rev 6](firmware-build.md#build-rev-6) | [Find the handler and its tests](firmware-build.md#handlers-and-matching-tests) and [run the host checks](firmware-build.md#run-the-host-tests). |
| Z80 disassembler | [Opcode map and decoder](monitor-implementation.md#z80-disassembler) | [Compare with an assembler listing](host-integration.md#check-the-assembler-listing) and [check indexed CB stepping on Rev 6](hardware-validation.md#check-indexed-cb-stepping-on-rev-6). |
| Guest programs | [Assemble the guests](../../guest/README.md#build-the-guest-software) and [stage a card](../../guest/README.md#stage-an-sd-card) | [Compare all 13 binaries with SjASMPlus](../../guest/README.md#check-compatibility-with-sjasmplus) and [run the guest suites](guest-tests.md). |
| RomWBW and CP/NET | [Build the ROM, disk and clients](romwbw-port.md#build-the-rom-and-disk-image) | [Replay a boot](host-integration.md#replay-a-boot) and [test the packaged clients](romwbw-port.md#verify-a-change). |

Use the [host integration tests](host-integration.md) to run monitor commands
and guest programs on an emulated Z80. For timing, peripherals and writes
to physical media, use the [Rev 6 hardware checks](hardware-validation.md).

## Documentation

Use the [documentation style guide](style-guide.md) to choose where a
topic belongs and the [handwritten samples](writing-samples.md) for tone.
The [coding agent instructions](../../AGENTS.md) list the checks for each change.

- [Check links](build-docs.md#check-documentation-changes) and
  [preview the site locally](build-docs.md#preview-the-site-locally).
- [Add a page to the site](build-docs.md#add-pages-to-the-site) or
  [publish a blog post](build-docs.md#publish-a-blog-post).
- [Generate the firmware reference](build-docs.md#generate-the-firmware-reference)
  and [audit conditional builds](build-docs.md#audit-conditional-code).

## Project maintenance

- [Agent workflow](agent-workflow.md) covers scope checks, when to plan
  and how to run PlatformIO in the sandbox.
- [CI and release packaging](ci-and-releases.md) describes how the workflows
  select jobs and publish the Rev 6 package. Before release, [test the ZIP](host-integration.md#test-a-package-before-copying-it-to-a-card)
  and [verify the guest files](ci-and-releases.md#verify-a-guest-release).
- [Open plans](plans/README.md) cover work in progress, including the
  [next-generation board](plans/nextgen-design.md), [SIMH file transfers](plans/simh-pseudo-device.md)
  and the [interactive host console](plans/guest-service-integration-testing.md).
- [Completed plans](plans/complete/README.md) record design decisions,
  measurements and test results.
