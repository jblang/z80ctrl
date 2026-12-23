# Firmware refactoring

**Complete · 2026-12-12.** Commit `44f2617` generated the monitor's command
tables from one list. Later changes added shared helpers, and `90899f6` retired
the plan.

See [Command dispatch] for the current design. This work began as stage 11 of
the [code review].

## Outcome

Command names, usage, handlers and argument limits live together in
`firmware/src/cli_commands.h`. The generated tables produced a byte-for-byte
identical Rev 6 image, so the change cost no flash or SRAM.

AVR object comparisons also matched the packed strings and handler references
with optional features disabled, with the benchmark and flash commands enabled
and with `BANK_BASE` defined. Use similar configurations to check later table
changes.

The review's fixes had already added shared parsing, bounded strings and
complete-write helpers. This plan did not record separate size changes for the
other items.

## Original plan

Preserve tested behavior and public interfaces, reduce duplicated rules and
record any change in flash and static SRAM. Avoid dynamic allocation and
heavyweight generic interfaces.

- Keep command metadata together, including aliases and conditional commands.
- Consider one memory-transfer iterator to handle page and bank boundaries.
  Preserve program-memory reads, bus ownership and intentional address
  wrapping.
- Reuse the numeric parsing, string and complete-write helpers. Keep error
  messages in the command code where practical.
- Preserve the File DMA protocol and its raw FatFs objects. Replacing them
  needed a versioned protocol and coordinated guest updates. The RomWBW port
  later moved to handles owned by the firmware. See [Native SD files].

[Command dispatch]: ../../../monitor-implementation.md#command-dispatch
[code review]: firmware-code-review.md
[Native SD files]: ../../../../reference/guest-assembly.md#native-sd-files
