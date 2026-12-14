# Native z80ctrl programming

A native Z80 program can use the board's 50 Hz timer, real-time clock,
and I/O expander directly from assembly. It can also open files in any
directory on the SD card. These services go beyond the standard CP/M
console and disk calls.

With the native API in [z80ctrl.asm](../../guest/z80ctrl.asm), reading the timer takes a single
`call z8c_tmr_get`. The FAT file routines let you seek to a
byte offset and read or write as many bytes as you need. A native
program also chooses its own load address.

## Write a first program

[greet.asm](../../guest/greet.asm) prints a zero-terminated string on the monitor console. The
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
Your program supplies its own stack. DMA programs can set `SP` to `z8c_mb` so the stack grows below the default mailbox. For a different location, use the [raw DMA calls](../reference/guest-assembly.md#raw-dma-calls). Call `z8c_dma_require` at startup to check the firmware ABI. With the default monitor settings,
`halt` returns you to the prompt.

## Build native z80ctrl programs

Copy the [SD-card files](../../guest/README.md#get-the-guest-binaries) from
the Rev 6 package to the root of the card, or
[build the examples](../../guest/README.md#build-the-guest-software) and
copy the example `.prg` files to `/EXAMPLES`. At the monitor, change to
`/EXAMPLES` and try `greet`.

```text
z80ctrl:/>cd /EXAMPLES
z80ctrl:/EXAMPLES>greet
Hello from my program!
z80ctrl:/EXAMPLES>
```

- [Running your first program from the monitor](monitor.md#run-your-first-program)

## Try the examples

Run the examples below from `/EXAMPLES` at the monitor.

### Reading command-line arguments

The monitor passes arguments to a `.PRG` as a list of zero-terminated
strings. The [args example](../../guest/args.asm) prints up to ten arguments, numbered 0
through 9. The count excludes the program name and is capped at ten.

```text
z80ctrl:/EXAMPLES>args one two three
Args: 3
0: one
1: two
2: three
z80ctrl:/EXAMPLES>
```

The program calls `z8c_sys_args` to copy the arguments into a buffer.
The count in `B` includes the program name, and `DE` points to that
name. The example subtracts one from the count and uses `z8c_arg_next`
to skip the program name. It then prints each argument, advancing `DE`
to the next string until the count runs out. With no arguments, it
prints `Args: 0` and returns to the monitor.

### Reading a file from the SD card

[cat.asm](../../guest/cat.asm) uses the same routine to get a filename from the command line.
On your computer, make a text file called `NOTE.TXT` with the line
“Hello from the SD card.” in it. Save it alongside `cat.prg` in
`/EXAMPLES`. Put the card back in the board, change to `/EXAMPLES`,
and try reading the file from the Z80.

```text
z80ctrl:/EXAMPLES>cat.prg NOTE.TXT
Hello from the SD card.
z80ctrl:/EXAMPLES>
```

Include `.prg` to run the Z80 example. With just `cat`, the monitor
displays the file itself.

`cat.prg` passes the filename to `z8c_fat_open`. A name like `NOTE.TXT`
starts in the monitor's current directory. A path beginning with `/`
starts at the root of the card. Once the file is open, `cat.prg` passes its
handle in `A`, the buffer address in `HL`, and the buffer size in `DE`
to `z8c_fat_read`. On success, `BC` holds the number of bytes read.
A short read is valid, and a count of zero marks the end of the file.

### Measuring elapsed time

The board timer counts 50 ticks per second. The [ticks example](../../guest/ticks.asm) prints
the counter in hexadecimal, waits until at least 50 more ticks have
passed, and prints it again. The numbers you see depend on how long the
timer has been running.

The program selects `Z8C_TMR_TICK0` on port 5 once before the polling
loop. Each `in a, (Z8C_CTRL_DAT)` reads the low byte and captures the
upper three bytes for printing. Eight-bit subtraction handles a low-byte
rollover during the wait. See [timer port access](../reference/dma-and-byte-io.md#timer-port-access).

```text
z80ctrl:/EXAMPLES>ticks
Ticks: 00000000
waiting approx 1 second
Ticks: 00000032
z80ctrl:/EXAMPLES>
```

### Reading the real-time clock

If you have a real-time clock fitted, your program can read the same
date and time you see when you type `date` at the monitor. Try
`clock.prg` on your board.

```text
z80ctrl:/EXAMPLES>clock.prg
26-12-06 20:30:00
z80ctrl:/EXAMPLES>
```

The example reads selectors 0 through 5 in order with `z8c_ctrl_rd`.
Reading seconds captures the whole calendar. Minutes, hours, day, month
and year all come from that reading, even if the clock passes midnight.
The program stores the binary fields in reverse order so it can print
the year first. Read seconds again for a fresh date and time.

When setting the clock, **write seconds last**. Write weekday, year,
month, day, hour and minute, then write seconds to commit the full
calendar. Finish the write sequence before reading any calendar field.

- [clock.asm](../../guest/clock.asm)
- [RTC calls and mailbox layout](../reference/guest-assembly.md#rtc-and-nvram)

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
z80ctrl:/EXAMPLES>
```

The program checks `Z8C_FEAT_CTRL` and selects chip 1 by writing 1 to
GPIOSEL (`20h`). It writes zero to GPIOA (`23h`) to preload the latch,
then writes `01h` to DDRA (`21h`) to drive only A0. It writes zero and
one to GPIOA and reads bit 1 back from the same selector to check the
jumper. Finally it clears DDRA to return A0 to input mode.

- [iox.asm](../../guest/iox.asm)
- [GPIO port routines](../reference/guest-assembly.md#console-and-byte-io)
- [SPI DMA and ADC example](../reference/guest-assembly.md#iox-spi)
