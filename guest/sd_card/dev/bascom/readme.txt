/DEV/BASCOM/ - Microsoft BASIC-80 Compiler 5.30a
================================================

Compiles BASIC-80 source files to .REL object modules for linking with
/DEV/M80/L80.COM. MBASIC.COM is in /TOOLS/ for interactive use.

Quick start
-----------
At the monitor prompt, compile and link the sample. Pass the filename
stem in UPPERCASE (BASCOM rejects lowercase).

  cd /DEV/BASCOM
  basmake HELLO
  HELLO.COM

Or run the steps manually:

  BASCOM =HELLO
  /DEV/M80/L80 HELLO,BASLIB/S,HELLO/N/E
  HELLO.COM

HELLO.COM prints ten numbered greetings and returns to the monitor.
Replace HELLO with CLOCK to compile CLOCK.BAS, or run it in the
MBASIC interpreter from /TOOLS/:

  MBASIC CLOCK.BAS

Files
-----
BASCOM.COM    Microsoft BASIC-80 compiler (v5.30a).
BASCOM.HLP    BASIC-80 compiler help text file.
BASCOM2.HLP   Additional BASIC-80 compiler help text file.
BASLIB.REL    Standard static runtime library for compiled programs.
BASMAKE.Z8C   Build script: runs BASCOM and L80 (uppercase <NAME>).
BCLOAD        Compiler overlay/loader data used by BASCOM.COM.
BRUN.COM      Shared runtime module for smaller compiled executables.
CLOCK.BAS     Reads z80ctrl's RTC via ports 05h/06h (YYYY-MM-DD HH:MM:SS).
HELLO.BAS     Sample BASIC program (prints 10 lines).
OBSLIB.REL    Supplemental runtime library for BASIC-80 programs.
README.TXT    This file.
SAMPLE.BAS    Minimal one-line BASIC-80 example.

More information
----------------
Clock and timer from BASIC and Pascal:
  https://jblang.github.io/z80ctrl/docs/guides/basic-and-pascal.html

RomWBW manual (Microsoft Basic-80 Reference Manual v5.0.pdf):
  https://github.com/wwarthen/RomWBW/tree/master/Doc/Language
