# Native z80ctrl programming

If you're writing a program especially for z80ctrl, you can choose where it
loads in memory and call the board's services directly from assembly. For
example, a CP/M program reads files in 128-byte records. A native program can
open a file anywhere on the SD card, seek to a particular byte, and read just
the bytes it needs.

The routines for doing this are in [z80ctrl.asm]. The same library gives you
access to the I/O expander, the real-time clock, and the 50 Hz timer. Reading
the timer takes a single `call z8c_tmr_get`.

## Write a first program

[greet.asm] prints a zero-terminated string on the monitor console. The only
library routine it needs is `z8c_con_puts`, which takes the address of the
string in `HL`.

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

The program starts at `1000h`, so why does the source say `org 0ffeh`? The `dw`
puts a two-byte load address at the start of the file. Setting the origin two
bytes early means the assembler puts the first instruction at `1000h` and
calculates the address of `greeting` accordingly. The monitor reads the load
address, copies the rest of the file there, and starts the Z80. The program
sets up its stack, prints the string and, with the default monitor settings,
returns to the prompt on `halt`.

If your program uses DMA, call `z8c_dma_require` at startup to check the
firmware ABI. You can set `SP` to `z8c_mb` so the stack grows down from the
default mailbox. To put the mailbox somewhere else, see the [raw DMA calls].

## Build native z80ctrl programs

To try the examples as supplied, copy the contents of `sd_card/` from the
[Rev 6 package] to the root of your card. To build them from source with
PlatformIO, run this from the repository root. Use `host-win` on Windows.

```sh
pio run -e host -t guest
```

The build puts `greet.prg` and the other examples in `guest/build/platformio/`.
Copy the examples you want to try to `/EXAMPLES` on the card. At the monitor,
change to that directory and type `greet`.

```text
z80ctrl:/>cd /EXAMPLES
z80ctrl:/EXAMPLES>greet
Hello from my program!
z80ctrl:/EXAMPLES>
```

To assemble your own program, save the example above as `hello.asm` in the
repository root. The build also produced z80asm. Point it at `guest/` so it
can find `z80ctrl.asm`.

```sh
firmware/.pio/build/host/z80asm/z80asm -I guest -o hello.prg hello.asm
```

On Windows the executable is `firmware/.pio/build/host-win/z80asm/z80asm.exe`.
Copy `hello.prg` to the same directory on the card and type `hello` to run it.
See the [guest README] to build and stage the whole card from source.

## Try the examples

Run the examples below from `/EXAMPLES` at the monitor.

### Reading command-line arguments

The monitor passes arguments to a `.PRG` as a list of zero-terminated strings.
The [args example] prints up to ten arguments, numbered 0 through 9. The count
excludes the program name and is capped at ten.

```text
z80ctrl:/EXAMPLES>args one two three
Args: 3
0: one
1: two
2: three
z80ctrl:/EXAMPLES>
```

The program calls `z8c_sys_args` to copy the arguments into a buffer. The count
in `B` includes the program name, and `DE` points to that name. The example
subtracts one from the count and uses `z8c_arg_next` to skip the program name.
It then prints each argument, advancing `DE` to the next string until the count
runs out. With no arguments, it prints `Args: 0` and returns to the monitor.

### Reading a file from the SD card

[cat.asm] uses the same routine to get a filename from the command line.
Its file calls require `FEAT_NATIVE_FAT`, enabled in stock firmware.

On your computer, make a text file called `NOTE.TXT` with the line “Hello
from the SD card.” in it. Save it alongside `cat.prg` in `/EXAMPLES`. Put
the card back in the board, change to `/EXAMPLES` and read the file from
the Z80.

```text
z80ctrl:/EXAMPLES>cat.prg NOTE.TXT
Hello from the SD card.
z80ctrl:/EXAMPLES>
```

Include `.prg` to run the Z80 example. With just `cat`, the monitor displays
the file itself.

`cat.prg` passes the filename to `z8c_fat_open`. A name like `NOTE.TXT` starts
in the monitor's current directory. A path beginning with `/` starts at the
root of the card. Once the file is open, `cat.prg` passes its handle in `A`,
the buffer address in `HL`, and the buffer size in `DE` to `z8c_fat_read`. On
success, `BC` holds the number of bytes read. A short read is valid, and a
count of zero marks the end of the file.

### Measuring elapsed time

The board timer counts 50 ticks per second. The [ticks example] prints the
counter in hexadecimal, waits until at least 50 more ticks have passed, and
prints it again. The numbers you see depend on how long the timer has been
running.

The program selects `Z8C_TMR_TICK0` on port 5 once before the polling loop.
Each `in a, (Z8C_CTRL_DAT)` reads the low byte and captures the upper three
bytes for printing. Eight-bit subtraction handles a low-byte rollover during
the wait. See [timer port access].

```text
z80ctrl:/EXAMPLES>ticks
Ticks: 00000000
waiting approx 1 second
Ticks: 00000032
z80ctrl:/EXAMPLES>
```

### Reading the real-time clock

If you have a real-time clock fitted, your program can read the same date and
time you see when you type `date` at the monitor. Try `clock.prg` on your
board.

```text
z80ctrl:/EXAMPLES>clock.prg
26-12-06 20:30:00
z80ctrl:/EXAMPLES>
```

The example checks for the SIMH pseudo-device on port FEh, then calls
`z8c_simh_get_zsdos_clock` with HL pointing at a six-byte buffer. One
snapshot supplies the date and time, even if the clock passes midnight
during the read. Each byte contains two decimal digits. The program
prints the upper four bits first, then the lower four.

A zero month means the clock is unavailable or the year falls outside
2000–2077. To set the board clock, use `date` at the monitor or call
`z8c_simh_set_zsdos_clock` with HL pointing at a record in the same format.
The new time also applies to other programs and FAT timestamps. Read the
clock back to check the change.

- [clock.asm]
- [SIMH clock calls]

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
z80ctrl:/>cd /EXAMPLES
z80ctrl:/EXAMPLES>iox.prg
A0: 0, A1: 0
A0: 1, A1: 1
z80ctrl:/EXAMPLES>
```

The jumper lets you see the output on A0 by reading it back on A1. The program
first checks `Z8C_FEAT_CTRL`, then selects chip 1 by writing 1 to GPIOSEL
(`20h`). It writes zero to GPIOA (`23h`) while the pins are still inputs, so A0
will start low. Writing `01h` to DDRA (`21h`) turns just A0 into an output.

Now the program writes zero and then one to GPIOA. After each write it reads
the same selector and checks bit 1. With the jumper in place, A1 should follow
A0 as in the listing above. Finally the program clears DDRA to make A0 an input
again.

- [iox.asm]
- [GPIO port routines]

[z80ctrl.asm]: ../../guest/z80ctrl.asm
[greet.asm]: ../../guest/greet.asm
[raw DMA calls]: ../reference/guest-assembly.md#raw-dma-calls
[Rev 6 package]: ../../README.md#latest-development-build
[guest README]: ../../guest/README.md#stage-an-sd-card
[args example]: ../../guest/args.asm
[cat.asm]: ../../guest/cat.asm
[ticks example]: ../../guest/ticks.asm
[timer port access]: ../reference/dma-and-byte-io.md#timer-port-access
[clock.asm]: ../../guest/clock.asm
[SIMH clock calls]: ../reference/guest-assembly.md#simh-pseudo-device
[I/O expander board assembly and hardware details]: ../hardware/io-expander.md
[iox.asm]: ../../guest/iox.asm
[GPIO port routines]: ../reference/guest-assembly.md#console-and-byte-io
