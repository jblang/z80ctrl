# Native z80ctrl programming

If you're writing a program especially for z80ctrl, you can choose where it
loads in memory and call the board's services directly from assembly. For
example, a CP/M program reads files in 128-byte records. A native program can
open a file anywhere on the SD card, seek to a particular byte, and read just
the bytes it needs.

The routines for doing this are in [z80ctrl.asm]. The same library gives you
access to the I/O expander, the real-time clock, and the millisecond timer.

## Write a first program

[greet.asm] prints a zero-terminated string on the monitor console. The only
library routine it needs is `z8c_con_puts`, which takes the address of the
string in `HL`.

```asm
        org     0ffah
        db      Z8C_PRG_MAGIC, Z8C_PRG_BANKS
        dw      1000h, 0

        ld      sp, 0ffffh
        ld      hl, greeting
        call    z8c_con_puts
        halt

        include "z80ctrl.asm"

greeting: db    "Hello from my program!", 0dh, 0ah, 0
```

The six-byte [PRG header] begins at `0FFAh` so the first instruction
assembles at `1000h`. The library constants identify the file format
and select the first two RAM pages. The two words give the load address
and argument address. Zero in the second word omits the argument area.
The monitor maps the requested banks, loads the payload and starts the
Z80. The program sets up its stack, prints the string and, with the
default monitor settings, returns to the prompt on `halt`.

If your program uses the control pair, call `z8c_dma_require` at startup
to check the firmware revision. You can use `Z8C_STACK` as the initial stack
pointer. See the [raw control calls] for the port sequence.

## Build native z80ctrl programs

To try the examples as supplied, copy the contents of `sd_card/` from the
[latest package] to the root of your card. To build them from source with
PlatformIO, run this from the repository root. Use `host-win` on Windows.

```sh
pio run -e host -t guest
```

The build puts `greet.prg` and the other examples in `guest/build/platformio/`.
Copy the examples you want to try to `/EXAMPLES` on the card (the prepared
card already puts them there). At the monitor, change to that directory and
type `greet`.

```text
Z:\>cd /EXAMPLES
Z:\EXAMPLES>greet
Hello from my program!
Z:\EXAMPLES>
```

The prepared card also places SLR-ready `.Z80` copies, `Z80CTRL.ASM`, and
`prgmake.z8c` in `/EXAMPLES`, so you can reassemble them on the board with SLR
`Z80ASM` (already on the default search path from `/DEV/Z80ASM`): run
`prgmake greet` (which runs `z80asm greet`, removes the old `greet.prg`, and
renames `greet.com` to `greet.prg`).

To assemble your own program, save the example above as `hello.asm` in the
repository root. The build also produced z80asm. Point it at `guest/lib/` so
it can find `z80ctrl.asm`.

```sh
firmware/.pio/build/host/z80asm/z80asm -I guest/lib -o hello.prg hello.asm
```

On Windows the executable is `firmware/.pio/build/host-win/z80asm/z80asm.exe`.
Copy `hello.prg` to the same directory on the card and type `hello` to run it.
To build and stage the whole card from source, see [Building the guest
software].

## Try the examples

Run the examples below from `/EXAMPLES` at the monitor.

### Reading command-line arguments

The monitor passes arguments to a `.PRG` as a list of zero-terminated strings.
The [args example] prints up to ten arguments, numbered 0 through 9. The count
excludes the program name and is capped at ten.

```text
Z:\EXAMPLES>args one two three
Args: 3
0: one
1: two
2: three
Z:\EXAMPLES>
```

The program declares the argument address in its header and reserves
`Z8C_ARG_SIZE` (257) bytes of RAM there. The monitor writes the count
followed by the strings before execution. The example reads the count
into `B` and points `DE` one byte past the count. It subtracts one from
the count and uses `z8c_arg_next` to skip the program name.
It then prints each argument, advancing `DE` to the next string until the count
runs out. With no arguments, it prints `Args: 0` and returns to the monitor.

### Reading a file from the SD card

[cat.asm] reads the filename from its launch argument buffer.
Its file calls require `FEAT_NATIVE_FAT`, enabled in stock firmware.

On your computer, make a text file called `NOTE.TXT` with the line “Hello
from the SD card.” in it. Save it alongside `cat.prg` in `/EXAMPLES`. Put
the card back in the board, change to `/EXAMPLES` and read the file from
the Z80.

```text
Z:\EXAMPLES>cat.prg NOTE.TXT
Hello from the SD card.
Z:\EXAMPLES>
```

Include `.prg` to run the Z80 example. With just `cat`, the monitor displays
the file itself.

`cat.prg` passes the filename to `z8c_fat_open`. A name like `NOTE.TXT` starts
in the monitor's current directory. A path beginning with `/` starts at the
root of the card. Once the file is open, `cat.prg` calls `z8c_fat_setup`
with the buffer address in HL and length in DE. The prepared read uses
these settings and the handle in A. On success, BC holds the number of
bytes read.
A short read is valid, and a count of zero marks the end of the file.

### Measuring elapsed time

The [ticks example] prints monotonic milliseconds in hexadecimal,
waits at least 1000 milliseconds and prints the counter again. The
numbers depend on how long the board has been running.

The program writes command 12h to CTRL before each sample and reads
four DATA bytes. Sixteen-bit subtraction handles a low-word rollover
during the wait. See [timer port access].

```text
Z:\EXAMPLES>ticks
Milliseconds: 00000000
waiting approx 1 second
Milliseconds: 000003E8
Z:\EXAMPLES>
```

### Reading the real-time clock

If you have a real-time clock fitted, your program can read the same date and
time you see when you type `date` at the monitor. Try `clock.prg` on your
board.

```text
Z:\EXAMPLES>clock.prg
26-12-06 20:30:00
Z:\EXAMPLES>
```

The example checks the control interface on ports `05h/06h`, then calls
`z8c_rtc_get` with HL pointing at a six-byte buffer. One
snapshot supplies the date and time, even if the clock passes midnight
during the read. Each byte contains two decimal digits. The program
prints the upper four bits first, then the lower four.

A zero month means the clock is unavailable or the year falls outside
2000–2077. To set the board clock, use `date` at the monitor or call
`z8c_rtc_set` with HL pointing at a record in the same format.
The new time also applies to other programs and FAT timestamps. Read the
clock back to check the change.

- [clock.asm]
- [RTC calls]

### Accessing the I/O expander

You can try this example if you have an I/O expander board. With the power off,
connect pins `0` and `1` on the unused GPIO A connector of the expander at
address `1`. The top row below is the one farther from the PCB.

```text
VCC 0 2 4 6 VCC
GND 1 3 5 7 GND
```

- [I/O expander board assembly and hardware details]

Power up the board, change to `/EXAMPLES`, and run `iox.prg`.

```text
Z:\>cd /EXAMPLES
Z:\EXAMPLES>iox.prg
A0: 0, A1: 0
A0: 1, A1: 1
Z:\EXAMPLES>
```

The jumper lets you see the output on A0 by reading it back on A1.
The program checks the control interface revision and writes zero to chip 1
bank A's latch (89h) while the pins are still inputs. Writing 01h to
its direction command (88h) turns just A0 into an output.

Then the program writes zero and one to the latch. After each write
it reads the pin levels with command 89h and checks bit 1. Finally
it clears the direction byte to make A0 an input again.

- [iox.asm]
- [GPIO port routines]

### Sampling an MCP3008

Reserve SPI1 on U2 at address 1 as described in the
[I/O expander board assembly and hardware details]. With the board
configured for a 5 V MCP3008 and a suitable reference, the following
routine reads channel 0. It assumes the shared library is included and
the caller owns CTRL and DATA until the response is complete.

```asm
sample_adc:
        call    z8c_probe
        jr      nz, no_control
        ld      b, 8            ; Skip the feature, route and baud fields
        ld      c, Z8C_CTRL_DAT
skip_header:
        in      a, (c)
        djnz    skip_header
        in      a, (c)          ; IOX1 reserved select mask
        and     10h             ; SPI1 on GPB4
        jr      z, no_adc

        ld      hl, adc_bytes
        ld      (hl), 01h
        inc     hl
        ld      (hl), 80h
        inc     hl
        ld      (hl), 00h
        ld      a, 03h
        out     (Z8C_CTRL_SEL), a
        ld      a, 1            ; Chip 1, SPI1, slow SPI clock
        out     (Z8C_CTRL_DAT), a
        ld      a, 3
        out     (Z8C_CTRL_DAT), a
        ld      hl, adc_bytes
        ld      a, l
        out     (Z8C_CTRL_DAT), a
        ld      a, h
        out     (Z8C_CTRL_DAT), a
        in      a, (Z8C_CTRL_DAT)
        or      a
        ret     nz
        ld      a, (adc_bytes+1)
        and     3
        ld      h, a
        ld      a, (adc_bytes+2)
        ld      l, a
        xor     a
        ret

no_adc: ld      a, 04h
        or      a
        ret
no_control:
        ld      a, 0ffh
        or      a
        ret

adc_bytes: db 0, 0, 0
```

On success A is zero and HL contains the ten-bit ADC sample. On error
A is nonzero and HL is undefined. Each call sends the three command
bytes and receives three bytes under one continuous select. Check for
samples near 0 with channel 0 at ground and near 1023 at the reference
voltage.

[z80ctrl.asm]: ../../guest/lib/z80ctrl.asm
[PRG header]: ../reference/control-interface.md#native-prg-abi
[greet.asm]: ../../guest/examples/greet.asm
[raw control calls]: ../reference/guest-assembly.md#raw-control-calls
[latest package]: ../../README.md#latest-development-build
[Building the guest software]: ../developer/guest-build.md#stage-an-sd-card
[args example]: ../../guest/examples/args.asm
[cat.asm]: ../../guest/examples/cat.asm
[ticks example]: ../../guest/examples/ticks.asm
[timer port access]: ../reference/control-interface.md#timer-and-rtc-commands-10h17h
[clock.asm]: ../../guest/examples/clock.asm
[RTC calls]: ../reference/guest-assembly.md#native-rtc-and-cpu-speed-calls
[I/O expander board assembly and hardware details]: ../hardware/io-expander.md
[iox.asm]: ../../guest/examples/iox.asm
[GPIO port routines]: ../reference/guest-assembly.md#console-and-byte-io
