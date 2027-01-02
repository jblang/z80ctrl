/EXAMPLES/ - Native z80ctrl .PRG examples
=========================================

Native Z80 programs using z80ctrl's control interface (CTRL/DATA ports
05h/06h) and shared library (Z80CTRL.ASM). Includes prebuilt .PRG
binaries and SLR-ready .Z80 sources that rebuild on the board.

Quick start
-----------
At the monitor prompt, run the greeting and pass two words to ARGS.PRG.

  /EXAMPLES/GREET.PRG
  /EXAMPLES/ARGS.PRG red blue

GREET.PRG prints "Hello from my program!" and returns to the monitor.
ARGS.PRG counts the words and numbers them starting at zero.

  Args: 2
  0: red
  1: blue

Also try CLOCK.PRG, TICKS.PRG, or "/EXAMPLES/CAT.PRG /README.TXT".

To edit and rebuild an example on the board (Z80ASM is already on the
default search path from /DEV/Z80ASM), run PRGMAKE:

  cd /EXAMPLES
  prgmake greet
  GREET.PRG

PRGMAKE runs Z80ASM on <name>.Z80, removes the old .PRG, and renames
the new .COM output to .PRG. ARGS, CAT, TICKS, CLOCK, and IOX rebuild
the same way.

Files
-----
ARGS.PRG      Prints up to ten command-line arguments (ARGS.Z80).
ARGS.Z80      SLR Z80ASM source for ARGS.PRG.
CAT.PRG       Reads and prints a file via native FAT calls (CAT.Z80).
              Invoke as "CAT.PRG FILE" (bare "cat" runs the monitor).
CAT.Z80       SLR Z80ASM source for CAT.PRG.
CLOCK.PRG     Reads and displays the RTC date and time (CLOCK.Z80).
CLOCK.Z80     SLR Z80ASM source for CLOCK.PRG.
GREET.PRG     Prints a greeting via the monitor console (GREET.Z80).
GREET.Z80     SLR Z80ASM source for GREET.PRG.
IOX.PRG       Toggles MCP23S17 GPIO A0/A1 (jumper needed; IOX.Z80).
IOX.Z80       SLR Z80ASM source for IOX.PRG.
PRGMAKE.Z8C   Build script: assembles <name>.Z80 to <name>.PRG.
README.TXT    This file.
TICKS.PRG     Measures ~1 second with the ms timer (TICKS.Z80).
TICKS.Z80     SLR Z80ASM source for TICKS.PRG.
Z80CTRL.ASM   Shared z80ctrl control-interface library for .Z80 files.

More information
----------------
Native z80ctrl programming guide:
  https://jblang.github.io/z80ctrl/docs/guides/native-programming.html

Guest assembly source files:
  https://github.com/jblang/z80ctrl/tree/master/guest/examples
