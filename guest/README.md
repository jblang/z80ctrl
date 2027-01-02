# z80ctrl guest software

The programs here run on the Z80. Use the firmware and guest programs from the
same package or source revision.

- To run them, [copy the packaged programs to an SD card].
- To change or assemble them, follow [Building the guest software].
- To write your own, start with [native programming] and look up routines in
  the [assembly library reference].

Directories:

- `lib/` — shared Z80 assembly library (`z80ctrl.asm`).
- `examples/` — native `.PRG` example programs.
- `test/` — guest test suites, `test_fixture.asm`, and `dskbench.asm`.
- `zsdos.asm` — standalone ZSDOS 1.1 runtime source.
- `assets/` — packaged binary assets and SIMH disk images.
- `sd_card/` — source files staged onto the SD card.

The standalone ZSDOS runtime adapts the ZSDOS 1.1 console and record routines
from [RomWBW revision `be6c5154`]. The staged card includes its source and GPL
license in `/DOCS/ZSDOS`.

[copy the packaged programs to an SD card]: ../docs/guides/sd-card.md
[Building the guest software]: ../docs/developer/guest-build.md
[native programming]: ../docs/guides/native-programming.md
[assembly library reference]: ../docs/reference/guest-assembly.md
[RomWBW revision `be6c5154`]:
  https://github.com/jblang/RomWBW/blob/be6c515459f5074bfda0ee293c3d31397cb5db44/Source/ZSDOS/zsdos.z80
