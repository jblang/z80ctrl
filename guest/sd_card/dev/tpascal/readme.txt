/DEV/TPASCAL/ - Borland Turbo Pascal 3.01A
============================================

Borland Turbo Pascal 3.01A integrated editor and compiler, already
configured for an ANSI/VT100 terminal in RomWBW.

Quick start
-----------
Start Turbo Pascal at the monitor prompt.

  cd /DEV/TPASCAL
  TURBO

1. Answer N to "Include error messages (Y/N)?".
2. Press W and enter HELLO.PAS as the work file.
3. Press R to run it. You should see ten numbered greetings.
4. Press Q to return to the monitor.

To try the clock (using Z80CTRL.INC native GET_RTC) or the art viewer,
choose CLOCK.PAS or SA.PAS in step 2. Run TINST to reconfigure Turbo
Pascal for another terminal.

Files
-----
ART.TXT       ASCII art data file displayed by SA.PAS.
CLOCK.PAS     Reads z80ctrl's RTC via Z80CTRL.INC native GET_RTC.
HELLO.PAS     Sample program (clears screen and prints 10 lines).
README.TXT    This file.
SA.PAS        Sample ANSI screen art viewer (reads ART.TXT).
TINST.COM     Turbo Pascal terminal/screen installation tool.
TINST.DTA     Terminal definition data used by TINST.COM.
TINST.MSG     Message file used by TINST.COM.
TURBO.COM     Turbo Pascal 3.01A IDE and compiler.
TURBO.MSG     Compiler error message text file.
TURBO.OVR     Compiler overlay file.
TURBOMSG.OVR  Message overlay file for TURBO.COM.
Z80CTRL.INC   Native z80ctrl control-interface include (ports 05h/06h).

More information
----------------
Clock and timer from BASIC and Pascal:
  https://jblang.github.io/z80ctrl/docs/guides/basic-and-pascal.html

Turbo Pascal on CP/M overview (TechTinkering):
  https://techtinkering.com/2013/03/05/turbo-pascal-a-great-choice-for-programming-under-cpm/

RomWBW manual (Turbo_Pascal_Version_3.0_Reference_Manual_1986.pdf):
  https://github.com/wwarthen/RomWBW/tree/master/Doc/Language
