/DEV/HITECHC/ - HI-TECH Z80 C compiler 3.09-21
==============================================

Unbanked CP/M 2.2 build of HI-TECH Z80 C V3.09-21 (from RomWBW
Source/Images/d_hitechc/u0/). Runs directly from the monitor without
HBIOS.

Quick start
-----------
Bare "c" invokes the monitor debugger alias, so invoke the compiler as
C.COM or C309. At the monitor prompt, compile and run the sample.

  cd /DEV/HITECHC
  cmake hello
  HELLO.COM

Or run "C.COM -V HELLO.C" directly. The compiler lists its passes.
HELLO.COM prints ten numbered greetings.

Build and run the z80ctrl control-interface sample (uses Z80CTRL.H and
LIBZ8C.LIB):

  cmake sysinfo -lz8c
  SYSINFO.COM

Rebuild LIBZ8C.LIB from Z80CTRL.C with "z8clib".

Compiler driver, passes, and tools
----------------------------------
$EXEC.COM     Command-list executor used by C.COM to chain passes.
C.COM         HI-TECH C compiler driver (alias of C309.COM).
C309.COM      HI-TECH C 3.09-21 compiler driver.
CGEN.COM      Code generator pass.
CPP.COM       C preprocessor pass.
CREF.COM      Cross-reference utility.
DEBUG.COM     HI-TECH symbolic debugger.
LIBR.COM      Object library manager.
LINQ.COM      HI-TECH object linker.
OBJTOHEX.COM  Converts object files to .COM or Intel HEX output.
OPTIM.COM     Peephole optimizer pass.
OPTIONS       Compiler option summary displayed by C.COM -H.
P1.COM        C parser pass.
SYMTOAS.COM   Converts symbol tables to assembler source.
ZAS.COM       HI-TECH Z80 assembler pass.

Startup objects and libraries
-----------------------------
CRTCPM.OBJ    Standard CP/M C startup object.
DRTCPM.OBJ    CP/M startup object variant for debugging/alternate builds.
NRTCPM.OBJ    Minimal CP/M startup object (-N, reduced _getargs()).
RRTCPM.OBJ    Self-relocating CP/M startup object (-A).
LIB9511.LIB   AMD Am9511 math library.
LIBC.LIB      Standard C runtime library.
LIBF.LIB      Software floating-point library (-LF).
LIBOVR.LIB    Overlay support library.
LIBZ8C.LIB    z80ctrl control-interface library (-LZ8C, from Z80CTRL.C).

Header files (.H)
-----------------
AM9511.H      Am9511 math declarations (log2, exp2, exp10, pi).
ASSERT.H      Assertion macro (assert).
CONIO.H       Low-level console I/O declarations.
CPM.H         CP/M BDOS/system routine declarations.
CTYPE.H       Character classification and conversion macros.
EXEC.H        EXEC command-list definitions.
FLOAT.H       Floating-point limits and constants.
HITECH.H      Standard HI-TECH C type definitions.
LIMITS.H      Integer type limits.
MATH.H        Mathematical function declarations.
OVERLAY.H     Overlay loader declaration (ovrload).
SETJMP.H      Non-local jump declarations (setjmp, longjmp).
SIGNAL.H      Signal handling definitions.
STAT.H        File status structure (struct stat).
STDARG.H      Variable argument list macros.
STDDEF.H      Standard definitions (size_t, ptrdiff_t, NULL).
STDINT.H      Fixed-width integer types.
STDIO.H       Standard buffered I/O declarations.
STDLIB.H      General utilities (memory, conversion, exit).
STRING.H      String and memory function declarations.
SYS.H         System-dependent function declarations.
TIME.H        Date and time declarations.
UNIXIO.H      Unix-style low-level file I/O declarations.
Z80CTRL.H     z80ctrl control-interface declarations (ports 05h/06h).

Samples and scripts
-------------------
CMAKE.Z8C     Build script: runs C.COM -V <name>.C [flags...].
HELLO.C       Sample C program (prints 10 lines with printf).
SYSINFO.C     Probes z80ctrl via LIBZ8C.LIB and prints capabilities.
Z80CTRL.C     Source for LIBZ8C.LIB (control-interface client library).
Z8CLIB.Z8C    Build script: compiles Z80CTRL.C and updates LIBZ8C.LIB.
README.TXT    This file.

More information
----------------
Maintained HI-TECH Z80 C repository:
  https://github.com/agn453/HI-TECH-Z80-C

Installing HI-TECH Z80 C on CP/M (TechTinkering):
  https://techtinkering.com/2008/10/22/installing-the-hi-tech-z80-c-compiler-for-cpm/

RomWBW manuals (HI-TECH Z80 C Compiler Manual.txt):
  https://github.com/wwarthen/RomWBW/tree/master/Doc/Language
