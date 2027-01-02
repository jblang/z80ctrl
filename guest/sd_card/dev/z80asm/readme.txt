/DEV/Z80ASM/ - SLR Systems Z80ASM toolchain
============================================

Relocating Zilog/Mostek Z80 macro assembler, linker, and librarian by
SLR Systems, with CP/M .COM sample programs. /AUTOEXEC.Z8C adds
/DEV/Z80ASM to the monitor search path so Z80ASM, SLRNK, and SLRIB are
runnable from any directory.

Quick start
-----------
Assemble and link HELLO.Z80 with Z80MAKE (also on the default path
from any directory):

  cd /DEV/Z80ASM
  z80make hello
  HELLO.COM

Or run the steps manually:

  Z80ASM HELLO/R
  SLRNK /P:100,HELLO,HELLO/N/E
  HELLO.COM

You should see "Hello from Z80ASM!" and the monitor prompt again.
TEST.Z80 and CLOCK.Z80 (reads the RTC using Z80CTRL.INC native GET_RTC)
build the same way. Use SLRIB to manage .REL object libraries.

For native z80ctrl .PRG examples and their .Z80 sources (rebuilt with
Z80ASM from /EXAMPLES/), see /EXAMPLES/README.TXT.

Note: M80 and L80 from /DEV/M80/ also build HELLO.Z80 with /Z
("M80 =HELLO.Z80/Z" then "L80 HELLO,HELLO/N/E"). TEST.Z80 uses ORG 100H
without ASEG, so link it with SLRNK rather than L80.

Files
-----
CLOCK.Z80     Reads RTC via Z80CTRL.INC, prints YYYY-MM-DD HH:MM:SS.
HELLO.Z80     Sample Z80-syntax "Hello from Z80ASM!" program.
README.TXT    This file.
SLRIB.COM     SLR Systems SuperLibrarian (v1.30) for .REL libraries.
SLRNK.COM     SLR Systems SuperLinker (v1.31) for SLR and MS .REL files.
TEST.Z80      Minimal Z80-syntax test program (prints '*' via BDOS).
Z80ASM.COM    SLR Systems Z80 relocating macro assembler (v1.32).
Z80CTRL.INC   z80ctrl control-interface constants (ports 05h/06h).
Z80MAKE.Z8C   Build script: runs Z80ASM /R and SLRNK on <name>.Z80.

More information
----------------
RomWBW manuals (z80asm (SLR Systems).pdf, SLRNK (SLR Systems 1984).pdf):
  https://github.com/wwarthen/RomWBW/tree/master/Doc/Language

Z80ASM tutorial:
  https://8bitlabs.ca/Posts/2023/05/20/learning-z80-asm

Modular Z80 assembly with Z80ASM and SLRNK:
  https://pollmyfinger.wordpress.com/2022/01/10/modular-retro-z80-assembly-language-programming-using-slr-systems-z80asm-and-srlnk/
