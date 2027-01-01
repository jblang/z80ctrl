/TOOLS/ - Core CP/M tools on default path
=========================================

/AUTOEXEC.Z8C adds /TOOLS to the monitor search path so these utilities
are runnable from any directory at the monitor. Support files found via
the monitor search path open read-only.

Quick start
-----------
Edit, assemble, and run (ZDE, ASM, LOAD):
  cd /DEV/DRASM
  ASM HELLO
  LOAD HELLO
  HELLO.COM                  (prints "Hello World from CP/M!")

  Edit with ZDE (Ctrl+Q A opens Find/Replace; Ctrl+K X saves and exits):
  ZDE HELLO.ASM
  Find: World    Change to: z80ctrl    Chg? Y
  ASM HELLO
  LOAD HELLO
  HELLO.COM                  (prints "Hello z80ctrl from CP/M!")

  Run ZDENST from /TOOLS/ to reconfigure ZDE for another terminal.

Microsoft macro assembler and linker (M80, L80, LIB80, CREF80):
  M80 =HELLO.ASM             (add /Z for Z80 syntax, e.g. HELLO.Z80/Z)
  L80 HELLO,HELLO/N/E
  HELLO.COM

  Use LIB80 to manage .REL libraries and CREF80 for cross-references.

Debuggers (ZSID, DDT):
  ZSID HELLO.COM             (Z80 mnemonics)
  DDT HELLO.COM              (8080 mnemonics)

  Enter L100 to disassemble, G to run, or Ctrl+C (G0) to exit.

Interactive BASIC (MBASIC):
  MBASIC
  PRINT 6*7                  (prints 42)
  SYSTEM                     (returns to the monitor)

Archive extractors (LBREXT, UNCR, UNARC, UNZIP):
  LBREXT ARCHIVE.LBR *.*
  UNCR FILE.?Z?
  UNARC ARCHIVE.ARC
  UNZIP ARCHIVE.ZIP

Files
-----
ASM.COM       Digital Research CP/M 2.2 8080 assembler (outputs .HEX).
CREF80.COM    Microsoft cross-reference generator (v3.44).
DDT.COM       Digital Research 8080 debugger (v2.2, RST 6 patched).
L80.COM       Microsoft Link-80 linker (v3.44) for .REL object files.
LBREXT.COM    .LBR extractor (v3.6); extracts compressed members and
              restores ZSDOS timestamps.
LIB80.COM     Microsoft .REL object librarian (v3.44).
LOAD.COM      Digital Research loader (converts .HEX output to .COM).
M80.COM       Microsoft MACRO-80 assembler (v3.44, 8080 and Z80 syntax).
MBASIC.COM    Microsoft BASIC-80 interpreter (Rev. 5.21).
README.TXT    This file.
UNARC.COM     .ARC and .ARK archive extractor (v1.1).
UNCR.COM      Decompresses crunched (.?Z?) CP/M files.
UNZIP.COM     Extracts MS-DOS .ZIP archives on CP/M (v0.4-1).
ZDE.COM       Z-System Display Editor (v1.9, pre-configured ANSI/VT100).
ZDENST.COM    Configuration utility for ZDE (run from /TOOLS/).
ZSID.COM      Digital Research Z80 symbolic debugger (v1.4, RST 6).

More information
----------------
Run CP/M programs on FAT:
  https://jblang.github.io/z80ctrl/docs/guides/cpm-on-fat.html

CP/M 2.2 operating system manual:
  https://ftpmirror.infania.net/sites/www.gaby.de/cpm/manuals/archive/cpm22htm/index.htm

ZDE source repository:
  https://github.com/mecparts/zde

RomWBW manuals (Doc/CPM and Doc/Language in the RomWBW repository):
  https://github.com/wwarthen/RomWBW/tree/master/Doc
