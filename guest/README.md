# z80ctrl guest software

Use the [guest programming guide](../docs/guides/guest-programming.md) to
assemble and run your first native program.

- [z80ctrl.asm](z80ctrl.asm) and the [assembly reference](REFERENCE.md)
  provide native console, disk, FAT, RTC, and other firmware calls.
- [hello.asm](hello.asm) prints a greeting and the first monitor argument.
- [cat.asm](cat.asm) streams a text file from the SD card.
- [ticks.asm](ticks.asm) reads the 50 Hz timer.
- [bdos.asm](bdos.asm) and [cpmhello.asm](cpmhello.asm) provide the standalone
  CP/M runtime and an example. See the [CP/M guide](../docs/guides/cpm-and-storage.md).
- [TESTS.md](TESTS.md) describes the suites and fixtures.
- The [Makefile](Makefile) builds the examples and suites with z80asm or
  SjASMPlus. See the [build procedures](../docs/development/build-and-test.md#build-the-guest-programs).
