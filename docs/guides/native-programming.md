# Native z80ctrl programming

If you're writing a native z80ctrl program, you can call the board's
services directly from assembly. CP/M emulation provides a standard
interface to the console and disk for legacy programs, but it can't
support directories natively and has no easy calls to access z80ctrl's
peripherals like 50 Hz timer, real-time clock, or I/O expander.

With the native API in `z80ctrl.asm`, reading the timer takes a single
`call z8c_tmr_get`. The file routines work directly with the FAT
filesystem on the SD card. You can open a file by its full path, seek
to a byte offset, and read or write as many bytes as you need. z80ctrl
programs can also start at any address, not just 100h.

## Write a first program

`greet` prints a zero-terminated string on the monitor console. The
only library routine it needs is `z8c_con_puts`, which takes the
address of the string in `HL`.

```asm
        org     0ffeh
        dw      1000h

        ld      sp, 0ffffh
        ld      hl, greeting
        call    z8c_con_puts
        halt

        include "z80ctrl.asm"

greeting: db    "Hello from my program!", 0dh, 0ah, 0
```

The first word of a `.PRG` is its load address. The monitor reads
`1000h` from the header and loads the rest of the file there. The
origin of `0FFEh` gives the header two bytes and places the first
instruction at `1000h`, where execution begins.
Your program supplies its own stack. With the default monitor settings,
`halt` returns you to the prompt.

- [greet.asm](../../guest/greet.asm)
- [Assembly library source](../../guest/z80ctrl.asm)

## Build native z80ctrl programs

Follow the [guest build instructions](../../guest/README.md#build-the-guest-software)
to install an assembler and build the examples. Make an `EXAMPLES`
directory at the root of your SD card and copy the `.prg` files from
the build directory into it. You can also use the prebuilt `.prg` files
in the repository's `guest` directory. At the monitor, change to
`/EXAMPLES` and try `greet`.

```text
z80ctrl:/>cd /EXAMPLES
z80ctrl:/EXAMPLES>greet
Hello from my program!
breaking due to halt signal
z80ctrl:/EXAMPLES>
```

- [Running your first program from the monitor](monitor.md#run-your-first-program)

## Try the examples

Run the examples below from `/EXAMPLES` at the monitor.

### Reading command-line arguments

The monitor passes arguments to a `.PRG` as a list of zero-terminated
strings. The `args` example prints up to ten arguments, numbered 0
through 9. The count excludes the program name and is capped at ten.

```text
z80ctrl:/EXAMPLES>args one two three
Args: 3
0: one
1: two
2: three
breaking due to halt signal
z80ctrl:/EXAMPLES>
```

The program calls `z8c_sys_args` to copy the arguments into a buffer.
The count in `B` includes the program name, and `DE` points to that
name. The example subtracts one from the count and uses `z8c_arg_next`
to skip the program name. It then prints each argument, advancing `DE`
to the next string until the count runs out. With no arguments, it
prints `Args: 0` and returns to the monitor.

- [args.asm](../../guest/args.asm)

### Reading a file from the SD card

`cat` uses the same routine to get a filename from the command line.
On your computer, make a text file called `NOTE.TXT` with the line
“Hello from the SD card.” in it. Save it alongside `cat.prg` in
`/EXAMPLES`. Put the card back in the board, change to `/EXAMPLES`,
and try reading the file from the Z80.

```text
z80ctrl:/EXAMPLES>cat.prg NOTE.TXT
Hello from the SD card.
breaking due to halt signal
z80ctrl:/EXAMPLES>
```

`cat` passes the filename to `z8c_fat_open`. A name like `NOTE.TXT`
starts in the monitor's current directory. A path beginning with `/`
starts at the root of the card. Once the file is open, `cat` passes its
handle in `A`, the buffer address in `HL`, and the buffer size in `DE`
to `z8c_fat_read`. On success, `BC` holds the number of bytes read.
A short read is valid, and a count of zero marks the end of the file.

- [cat.asm](../../guest/cat.asm)

### Measuring elapsed time

The board timer counts 50 ticks per second. The `ticks` example prints
the counter in hexadecimal, waits until at least 50 more ticks have
passed, and prints it again. The numbers you see depend on how long the
timer has been running.

```text
z80ctrl:/EXAMPLES>ticks
Ticks: 00000000
waiting approx 1 second
Ticks: 00000032
breaking due to halt signal
z80ctrl:/EXAMPLES>
```

- [ticks.asm](../../guest/ticks.asm)

### Reading the real-time clock

If you have a real-time clock fitted, your program can read the same
date and time you see when you type `date` at the monitor. Try
`clock.prg` on your board.

```text
z80ctrl:/EXAMPLES>clock.prg
26-12-06 20:30:00
breaking due to halt signal
z80ctrl:/EXAMPLES>
```

When `z8c_rtc_get` returns with Z set, the library's mailbox contains
the year, month, day, hour, minute, and second in six packed BCD bytes
starting at `z8c_mb + 1`. The example prints them in that order, with
the clock's two-digit year. If you need the
reading after another call that uses the mailbox, copy it first.

- [clock.asm](../../guest/clock.asm)
- [RTC calls and mailbox layout](../reference/guest-assembly.md#rtc-and-iox)

### Accessing the I/O expander

You can try this example if you have an I/O expander board. With the
power off, connect pins `0` and `1` on the unused GPIO A connector of
the expander at address `1`. The top row below is the one farther
from the PCB.

```text
VCC 0 2 4 6 VCC
GND 1 3 5 7 GND
```

- [I/O expander board assembly and hardware details](../hardware/io-expander.md)

Power up the board, change to `/EXAMPLES`, and run `iox.prg`.

```text
z80ctrl:/>cd /EXAMPLES
z80ctrl:/EXAMPLES>iox.prg
A0: 0, A1: 0
A0: 1, A1: 1
breaking due to halt signal
z80ctrl:/EXAMPLES>
```

The program sets A0 as an output and leaves A1 as an input. It drives
A0 low, then high, by writing to `OLATA`. After each write it reads
bit 1 of `GPIOA` to see what reached A1 through the jumper. When it
finishes, it returns A0 to input mode.

- [iox.asm](../../guest/iox.asm)
- [I/O expander channel routines](../reference/guest-assembly.md#console-and-byte-io)
