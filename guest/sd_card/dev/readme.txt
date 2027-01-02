/DEV/ - Compilers, assemblers, and samples
==========================================

Self-contained language toolchains and assembler suites. Run each
toolchain from its own directory so overlays, headers, and libraries are
found locally.

Quick start
-----------
At the monitor prompt, choose a language and read its build instructions.

  cat /DEV/Z80ASM/README.TXT    Z80 assembly (on default path)
  cat /DEV/M80/README.TXT       Microsoft M80/L80 assembly
  cat /DEV/DRASM/README.TXT     8080 assembly (ASM/LOAD/MAC/RMAC)
  cat /DEV/HITECHC/README.TXT   C
  cat /DEV/TPASCAL/README.TXT   Pascal
  cat /DEV/BASCOM/README.TXT    BASIC
  cat /DEV/BBCBASIC/README.TXT  BBC BASIC (Z80) v5.00 (native .PRG)

Each directory has a HELLO sample. Build it in that directory so the
compiler can find its files. The prepared card puts /TOOLS and
/DEV/Z80ASM on the path.

Directories and files
---------------------
BASCOM/       Microsoft BASIC-80 Compiler 5.30a and sample .BAS files.
BBCBASIC/     BBC BASIC (Z80) 5.00 native BBCBASIC.PRG and .BBC tests.
DRASM/        Digital Research ASM, LOAD, MAC, RMAC, LINK, LIB, XREF.
HITECHC/      HI-TECH Z80 C 3.09-21 (unbanked CP/M 2.2 build) + HELLO.C.
M80/          Microsoft M80, L80, LIB80, CREF80 + HELLO.MAC.
README.TXT    This file.
TPASCAL/      Borland Turbo Pascal 3.01A (ANSI/VT100) + .PAS samples.
Z80ASM/       SLR Z80ASM 1.32, SLRNK, SLRIB + .Z80 samples (on path).

More information
----------------
SD card guide and compatibility table:
  https://jblang.github.io/z80ctrl/docs/guides/sd-card.html

Clock and timer from BASIC and Pascal:
  https://jblang.github.io/z80ctrl/docs/guides/basic-and-pascal.html
