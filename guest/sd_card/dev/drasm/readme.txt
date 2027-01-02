/DEV/DRASM/ - Digital Research assembler suite
==============================================

Digital Research CP/M 2.2 and CP/M 3 Programmer's Utilities assembler
toolchain for Intel 8080 assembly, plus starter .ASM samples.

Quick start
-----------
Edit, assemble, and run (ZDE from /TOOLS/, ASM, LOAD):
  cd /DEV/DRASM
  asmmake hello
  HELLO.COM                  (prints "Hello World from CP/M!")

  Edit with ZDE (Ctrl+Q A opens Find/Replace; Ctrl+K X saves/exits):
  ZDE HELLO.ASM
  Find: World    Change to: z80ctrl    Chg? Y
  asmmake hello
  HELLO.COM                  (prints "Hello z80ctrl from CP/M!")

Other DR build scripts:
  macmake hello              (MAC + LOAD)
  rmacmake hello             (RMAC + LINK)
  macmake clock              (MAC + LOAD using Z80CTRL.LIB)
  rmacmake clock             (RMAC + LINK using Z80CTRL.LIB)

Manual steps: "ASM HELLO" + "LOAD HELLO", "MAC HELLO" + "LOAD HELLO",
or "RMAC HELLO" + "LINK HELLO".

Use LIB to manage .REL/.IRL libraries and XREF to cross-reference MAC
and RMAC .PRN/.SYM output.

Note: M80/L80 in /DEV/M80/ also accept HELLO.ASM; see
"cat /DEV/M80/README.TXT".

Files
-----
ASM.COM       Digital Research CP/M 2.2 8080 assembler (outputs .HEX).
ASMMAKE.Z8C   Build script: runs ASM and LOAD on <name>.ASM.
CLOCK.ASM     Reads RTC via Z80CTRL.LIB, prints YYYY-MM-DD HH:MM:SS.
HELLO.ASM     Sample 8080-syntax program ("Hello World from CP/M!").
LIB.COM       Digital Research library manager for .REL/.IRL libraries.
LINK.COM      Digital Research linker (v1.31) for RMAC .REL files.
LOAD.COM      Digital Research loader (converts .HEX output to .COM).
MAC.COM       Digital Research 8080 macro assembler (v2.0, .HEX output).
MACMAKE.Z8C   Build script: runs MAC and LOAD on <name>.ASM.
README.TXT    This file.
RMAC.COM      Digital Research relocating macro assembler (v1.1, .REL).
RMACMAKE.Z8C  Build script: runs RMAC and LINK on <name>.ASM.
XREF.COM      Cross-reference utility for MAC and RMAC listings.
Z80CTRL.LIB   MACLIB constants for z80ctrl (uses $ instead of _).

More information
----------------
CP/M 2.2 operating system manual:
  https://ftpmirror.infania.net/sites/www.gaby.de/cpm/manuals/archive/cpm22htm/index.htm

RomWBW CP/M manuals (Doc/CPM in the RomWBW repository):
  https://github.com/wwarthen/RomWBW/tree/master/Doc/CPM
