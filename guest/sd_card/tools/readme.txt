/TOOLS/ - Core CP/M tools on default path
=========================================

/AUTOEXEC.Z8C adds /TOOLS and /DEV/Z80ASM to the monitor search path so
these utilities are runnable from any directory. Support files found via
the monitor search path open read-only.

Quick start
-----------
Edit files with ZDE (Ctrl+Q A opens Find/Replace; Ctrl+K X saves/exits):
  ZDE HELLO.ASM
  Run ZDENST from /TOOLS/ to reconfigure ZDE for another terminal.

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

For assemblers, see /DEV/Z80ASM/README.TXT (on path),
/DEV/M80/README.TXT, and /DEV/DRASM/README.TXT.

Files
-----
DDT.COM       Digital Research 8080 debugger (v2.2, RST 6 patched).
LBREXT.COM    .LBR extractor (v3.6); extracts compressed members and
              restores ZSDOS timestamps.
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
