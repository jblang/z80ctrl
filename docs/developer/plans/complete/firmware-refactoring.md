# Firmware refactoring plan

**Complete.** The command table landed in `44f2617`. The subsequent
helper and module changes are documented in the
[developer guide](../../firmware-architecture.md#monitor-and-memory-helpers). The project
retired this plan in `90899f6`.

## Original scope

- Keep command names, usage, handlers, and argument constraints together in `firmware/src/cli_commands.h`. Preserve aliases and conditional compilation when changing the table.
- Consider a count-based memory-transfer iterator that handles page and bank boundaries centrally. Preserve program-memory reads, bus ownership requirements, and intentional guest-address wrapping. Use byte-pointer arithmetic.
- Reuse bounded numeric parsing, string construction, and complete-write helpers where they eliminate duplicated validation. Keep error presentation in CLI code where practical.
- Build the firmware for the Rev 6 board using the PlatformIO `rev6` environment before and after refactoring. Use clean builds to measure flash and static RAM changes. Avoid dynamic allocation and heavyweight generic interfaces.
- Preserve the File DMA protocol and its raw FatFs object exchange. This was the pre-RomWBW compatibility condition. The later port introduced firmware-owned handles on port `0x07`. See the [native SD file API](../../../reference/guest-assembly.md#native-sd-files).

The acceptance criteria were to preserve tested behavior and public interfaces,
reduce duplicated rules and record changes in flash and static RAM.

## Command-table baseline

Generating the command tables from `firmware/src/cli_commands.h` produced a byte-for-byte identical firmware image for the Rev 6 board. AVR object comparisons also matched the packed strings and handler references with optional features disabled, with benchmark and flash commands enabled, and with `BANK_BASE` defined. These configurations provide a starting point for later command-table checks.
