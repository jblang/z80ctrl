/EXAMPLES/ - Native z80ctrl .PRG examples
=========================================

Native Z80 programs using z80ctrl's control interface (CTRL/DATA ports
05h/06h) and guest assembly library (guest/lib/z80ctrl.asm). Run them
directly from the monitor prompt.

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

Files
-----
ARGS.PRG      Prints up to ten command-line arguments.
CAT.PRG       Reads and prints a file via native FAT calls. Invoke as
              "CAT.PRG FILE" (bare "cat" runs the monitor command).
CLOCK.PRG     Reads and displays the RTC date and time.
GREET.PRG     Prints a greeting via the monitor console routine.
IOX.PRG       Toggles and reads back MCP23S17 GPIO A0/A1 (jumper needed).
README.TXT    This file.
TICKS.PRG     Measures ~1 second using the monotonic millisecond timer.

More information
----------------
Native z80ctrl programming guide:
  https://jblang.github.io/z80ctrl/docs/guides/native-programming.html

Guest assembly source files:
  https://github.com/jblang/z80ctrl/tree/master/guest/examples
