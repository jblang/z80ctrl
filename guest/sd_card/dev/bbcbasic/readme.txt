/DEV/BBCBASIC/ - BBC BASIC (Z80) v5.00 (native .PRG)
===================================================

Native z80ctrl port of R. T. Russell's BBC BASIC (Z80) v5.00. Runs directly
from the z80ctrl monitor without ZSDOS (~42 KiB free RAM) with ACIA0
console I/O, native FatFs files/directories, native 50 Hz timer, and
ANSI/VT100 CLS and TAB(x,y).

Quick start
-----------
Start BBC BASIC interactively from this directory:

  cd /DEV/BBCBASIC
  bbcbasic.prg

Or pass a program name on the command line to auto-CHAIN it:

  bbcbasic.prg byreftst

At the > prompt, try:

  PRINT 6*7
  TIME=0 : FOR I=1 TO 2000 : NEXT : PRINT TIME
  CHAIN "BYREFTST"
  QUIT

QUIT (or *BYE) flushes open files and exits back to the monitor.

Star commands (native FatFs)
----------------------------
*DIR [path]   List directory (alias *.).
*CD <path>    Change working directory (alias *CHDIR).
*PWD          Print current working directory.
*MKDIR <dir>  Create a directory.
*ERA <name>   Delete a file or empty directory (aliases *ERASE, *DEL).
*REN <n>=<o>  Rename a file.
*TYPE <file>  Display a file.
*SAVE / *LOAD Save or load raw memory blocks.
*EXEC / *SPOOL  Read commands from or echo output to a file.

Files
-----
BBCBASIC.PRG  Native z80ctrl BBC BASIC (Z80) v5.00 executable.
LICENCE.TXT   R. T. Russell zlib license.
WHATSNEW.TXT  Summary of BBC BASIC v5.00 features.
*.BBC         9 test programs (ALLTESTS, ARRAYTST, BYREFTST, ERRORTST,
              EXITTEST, FILETEST, FORTEST, INT32TST, SLICETST).
README.TXT    This file.

More information
----------------
BBC BASIC (Z80) source and z80ctrl port:
  https://github.com/jblang/bbcbasic-z80ctrl

BBC BASIC (Z80) online manual:
  https://www.bbcbasic.co.uk/bbcbasic/mancpm/index.html

SD card guide and compatibility table:
  https://jblang.github.io/z80ctrl/docs/guides/sd-card.html
