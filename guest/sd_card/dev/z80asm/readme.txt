/DEV/Z80ASM/ - SLR Systems Z80ASM toolchain
============================================

Relocating Zilog/Mostek Z80 macro assembler, linker, and librarian by
SLR Systems, with Z80-syntax sample programs.

Quick start
-----------
At the monitor prompt, assemble HELLO.Z80 with Z80ASM and link it
with SLRNK.

  cd /DEV/Z80ASM
  Z80ASM HELLO/R
  SLRNK /P:100,HELLO,HELLO/N/E
  HELLO.COM

You should see "Hello from Z80ASM!" and the monitor prompt again.
TEST.Z80 builds the same way (replace HELLO with TEST). Use SLRIB to
manage .REL object libraries.

Note: M80 and L80 from /TOOLS/ also build HELLO.Z80 with the /Z option
("M80 =HELLO.Z80/Z" then "L80 HELLO,HELLO/N/E"). TEST.Z80 uses ORG 100H
without ASEG, so link it with SLRNK rather than L80.

Files
-----
HELLO.Z80     Sample Z80-syntax "Hello from Z80ASM!" program.
README.TXT    This file.
SLRIB.COM     SLR Systems SuperLibrarian (v1.30) for .REL libraries.
SLRNK.COM     SLR Systems SuperLinker (v1.31) for SLR and MS .REL files.
TEST.Z80      Minimal Z80-syntax test program (prints '*' via BDOS).
Z80ASM.COM    SLR Systems Z80 relocating macro assembler (v1.32).

More information
----------------
RomWBW manuals (z80asm (SLR Systems).pdf, SLRNK (SLR Systems 1984).pdf):
  https://github.com/wwarthen/RomWBW/tree/master/Doc/Language

Z80ASM tutorial:
  https://8bitlabs.ca/Posts/2023/05/20/learning-z80-asm

Modular Z80 assembly with Z80ASM and SLRNK:
  https://pollmyfinger.wordpress.com/2022/01/10/modular-retro-z80-assembly-language-programming-using-slr-systems-z80asm-and-srlnk/
