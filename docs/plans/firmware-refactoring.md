# Firmware refactoring plan

This draft collects ideas for future z80ctrl firmware refactoring. Before implementation, expand each selected item into reviewable changes and identify the regression tests that protect the affected behavior.

## Consolidate firmware abstractions

- Keep command names, usage, handlers, and argument constraints together in `firmware/src/cli_commands.h`. Preserve aliases and conditional compilation when changing the table.
- Consider a count-based memory-transfer iterator that handles page and bank boundaries centrally. Preserve program-memory reads, bus ownership requirements, and intentional guest-address wrapping. Use byte-pointer arithmetic.
- Reuse bounded numeric parsing, string construction, and complete-write helpers where they eliminate duplicated validation. Keep error presentation in CLI code where practical.
- Build the firmware for the Rev 6 board using the PlatformIO `rev6` environment before and after refactoring. Use clean builds to measure flash and static RAM changes. Avoid dynamic allocation and heavyweight generic interfaces.
- Preserve the File DMA protocol and its raw FatFs object exchange. This was the pre-RomWBW compatibility condition. The later port introduced firmware-owned handles on port `0x07`. See the [native SD file API](../reference/guest-assembly.md#native-sd-files).

The refactoring is complete when it preserves tested behavior and public interfaces, reduces duplicated rules, and records changes in flash and static RAM.

## Command-table baseline

Generating the command tables from `firmware/src/cli_commands.h` produced a byte-for-byte identical firmware image for the Rev 6 board. AVR object comparisons also matched the packed strings and handler references with optional features disabled, with benchmark and flash commands enabled, and with `BANK_BASE` defined. These configurations provide a starting point for later command-table checks.
