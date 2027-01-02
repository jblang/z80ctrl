z80ctrl SD card
===============

Run Z80 programs and CP/M tools directly from the z80ctrl monitor, or
boot a complete CP/M system from a disk image on this FAT32 card.

Quick start
-----------
At the z80ctrl:/> prompt, run your first Z80 program.

  /EXAMPLES/GREET.PRG

You should see "Hello from my program!" and the monitor prompt again.
Type "help" to list commands or "dir /" to see what's on the card.

Choose what to try next. Enter the command on the left to read the guide.

  cat /EXAMPLES/README.TXT   Run or rebuild native .PRG examples.
  cat /TOOLS/README.TXT      Edit, debug, BASIC, and archive extractors.
  cat /DEV/README.TXT        Choose a compiler or assembler suite.
  cat /GAMES/README.TXT      Play classic BASIC and Infocom text games.
  cat /SIMH/README.TXT       Boot CP/M 2.2 or CP/M 3 from a floppy image.
  cat /ROMWBW/README.TXT     Boot CP/M from the RomWBW combo disk.
  cat /TESTS/README.TXT      Check the board and CP/M runtime.
  cat /DOCS/README.TXT       Read license notices and ZSDOS source.

Press Ctrl+C to stop a long listing.

Root files
----------
AUTOEXEC.Z8C  Startup monitor script (sets "path /TOOLS;/DEV/Z80ASM").
FONT.BIN      2,048-byte font for TMS9918A text and tile modes.
README.TXT    This file.
SIMHBOOT.BIN  256-byte bootstrap loader for AltairZ80 floppy images.
ZSDOS.BIN     Standalone ZSDOS/BDOS runtime for running .COM programs.

Directories
-----------
DEV/          Compilers, assembler suites, and language sample programs.
DOCS/         Third-party license notices and ZSDOS runtime source.
EXAMPLES/     Native z80ctrl .PRG examples, .Z80 sources, and Z80CTRL.ASM.
GAMES/        Classic CP/M games (Creative Computing BASIC, Infocom).
ROMWBW/       RomWBW ROM images and combo disk (HD0.IMG).
SIMH/         AltairZ80 system, application, and empty hard disk images.
TESTS/        Board and firmware verification programs.
TOOLS/        Core CP/M tools on the default monitor search path.

More information
----------------
z80ctrl documentation:
  https://jblang.github.io/z80ctrl/

Prepare or upgrade the SD card:
  https://jblang.github.io/z80ctrl/docs/guides/sd-card.html

Source repository:
  https://github.com/jblang/z80ctrl
