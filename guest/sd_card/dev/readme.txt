/DEV/ - Compilers, assemblers, and samples
==========================================

Self-contained language toolchains and assembler suites. Run each
toolchain from its own directory so overlays, headers, and libraries are
found locally.

Quick start
-----------
At the monitor prompt, choose a language and read its build instructions.

  cat /DEV/Z80ASM/README.TXT    Z80 assembly
  cat /DEV/DRASM/README.TXT     8080 assembly
  cat /DEV/HITECHC/README.TXT   C
  cat /DEV/TPASCAL/README.TXT   Pascal
  cat /DEV/BASCOM/README.TXT    BASIC

Each directory has a HELLO sample. Build it in that directory so the
compiler can find its files. The prepared card puts /TOOLS on the path.

Directories and files
---------------------
BASCOM/       Microsoft BASIC-80 Compiler 5.30a and sample .BAS files.
DRASM/        Digital Research MAC, RMAC, LINK, LIB, XREF + HELLO.ASM.
HITECHC/      HI-TECH Z80 C 3.09-21 (unbanked CP/M 2.2 build) + HELLO.C.
README.TXT    This file.
TPASCAL/      Borland Turbo Pascal 3.01A (ANSI/VT100) + .PAS samples.
Z80ASM/       SLR Systems Z80ASM 1.32, SLRNK, SLRIB + .Z80 samples.

More information
----------------
SD card guide and compatibility table:
  https://jblang.github.io/z80ctrl/docs/guides/sd-card.html

Clock and timer from BASIC and Pascal:
  https://jblang.github.io/z80ctrl/docs/guides/basic-and-pascal.html
