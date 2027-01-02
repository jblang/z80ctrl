/DEV/M80/ - Microsoft MACRO-80 toolchain
========================================

Microsoft MACRO-80 relocating assembler, Link-80 linker, librarian, and
cross-reference generator (v3.44), plus starter .MAC samples.

Quick start
-----------
Assemble and link HELLO.MAC (prints "Hello from M80!"):

  cd /DEV/M80
  m80make hello
  HELLO.COM

Build CLOCK.MAC (reads the RTC using 6-character symbols from
Z80CTRL.MAC):

  m80make clock
  CLOCK.COM

Or run the steps manually:

  M80 =HELLO
  L80 HELLO,HELLO/N/E
  HELLO.COM

M80 accepts both 8080 and Z80 syntax (add /Z for Z80 files without a
.Z80 directive, e.g. "M80 =HELLO.Z80/Z"). Use LIB80 to manage .REL
libraries and CREF80 for cross-references.

Note: /DEV/M80/L80 also links Microsoft BASCOM .REL files from
/DEV/BASCOM/ (SLRNK cannot link BASCOM output).

Files
-----
CLOCK.MAC     Reads RTC via Z80CTRL.MAC, prints YYYY-MM-DD HH:MM:SS.
CREF80.COM    Microsoft cross-reference generator (v3.44).
HELLO.MAC     Sample Z80-syntax program ("Hello from M80!").
L80.COM       Microsoft Link-80 linker (v3.44) for .REL object files.
LIB80.COM     Microsoft .REL object librarian (v3.44).
M80.COM       Microsoft MACRO-80 assembler (v3.44, 8080 and Z80 syntax).
M80MAKE.Z8C   Build script: runs M80 and L80 on <name>.MAC.
README.TXT    This file.
Z80CTRL.MAC   z80ctrl control-interface constants (6-char symbols).

More information
----------------
RomWBW manuals (Doc/Language in the RomWBW repository):
  https://github.com/wwarthen/RomWBW/tree/master/Doc/Language
