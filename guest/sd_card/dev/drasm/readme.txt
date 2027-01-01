/DEV/DRASM/ - Digital Research assembler suite
==============================================

Digital Research CP/M 3 Programmer's Utilities assembler toolchain for
Intel 8080 assembly, plus a starter 8080-syntax HELLO.ASM program.

Quick start
-----------
Relocating macro assembler and linker (RMAC, LINK):
  cd /DEV/DRASM
  RMAC HELLO
  LINK HELLO
  HELLO.COM                  (prints "Hello World from CP/M!")

Absolute macro assembler (MAC, with LOAD from /TOOLS/):
  MAC HELLO
  LOAD HELLO
  HELLO.COM

Use LIB to manage .REL/.IRL libraries and XREF to cross-reference MAC
and RMAC .PRN/.SYM output.

Note: ASM/LOAD and M80/L80 in /TOOLS/ also accept HELLO.ASM; see
"cat /TOOLS/README.TXT".

Files
-----
HELLO.ASM     Sample 8080-syntax program ("Hello World from CP/M!").
LIB.COM       Digital Research library manager for .REL/.IRL libraries.
LINK.COM      Digital Research linker (v1.31) for RMAC .REL files.
MAC.COM       Digital Research 8080 macro assembler (v2.0, .HEX output).
README.TXT    This file.
RMAC.COM      Digital Research relocating macro assembler (v1.1, .REL).
XREF.COM      Cross-reference utility for MAC and RMAC listings.

More information
----------------
CP/M 2.2 operating system manual:
  https://ftpmirror.infania.net/sites/www.gaby.de/cpm/manuals/archive/cpm22htm/index.htm

RomWBW CP/M manuals (Doc/CPM in the RomWBW repository):
  https://github.com/wwarthen/RomWBW/tree/master/Doc/CPM
