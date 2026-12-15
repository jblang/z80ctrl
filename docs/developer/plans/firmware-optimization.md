# Rev 6 firmware optimization

Start with the stock build and the [hardware checklist](../hardware-validation.md).
At `4e01bf1`, Rev 6 used 81,496 bytes of flash and 3,863 bytes of static
SRAM. Repeat the baseline on the revision under test. Record the toolchain,
flags and enabled features so each comparison isolates one change.

## Measure peak stack use during ZMODEM reception

During a ZMODEM upload the [receiver](../../../firmware/lib/util/zmodem.c)
keeps two 1 KiB windows on the AVR stack. Neither shows up in the
static SRAM total printed by the build. How much room is left when
FatFs is writing one window to the card and the UART interrupt runs
to fill the other?

1. On a diagnostic build, mark unused SRAM at the idle monitor prompt
   and check the stack high-water mark after each run. Keep the active
   stack and heap intact. Account for heap growth and the measurement
   code itself. Report results after the transfer so UART 0 stays quiet.
2. Use a disposable card and repeat the [Minicom transfer checks](../hardware-validation.md#serial-file-transfers)
   at 115200 baud with `sz -vv -b -w 1024` and flow control off. Measure
   the idle prompt, a normal upload and a canceled upload separately.
   Confirm that the 65,539-byte binary exercises both windows and that
   the UART interrupt runs during an SD write.
3. Record peak stack use and the smallest observed gap between the stack
   and heap in bytes for each case. Verify successful files byte for byte,
   check cleanup after cancellation and confirm the prompt returns.

## Review large local buffers on Rev 6

Look for functions where a large local array makes AVR-GCC repeatedly
adjust the frame pointer to reach small variables. Try allocating the
array on the caller's stack and passing it to a `NOINLINE` helper, as in
[`zm_receive`](../../../firmware/lib/util/zmodem.c). In isolation, this change
across the four X/YMODEM and ZMODEM transfer paths reduced flash from
84,462 to 83,664 bytes (−798) against `036ba28`. Static SRAM stayed at
3,869 bytes (+0).

Check the generated instructions and measure each candidate with the
same toolchain, flags and features. Compare flash, static SRAM and peak
stack use including the extra call. Time frequent operations such as
sequential record I/O before keeping a change.

## AVR compiler and linker settings

The [stock build](../../../firmware/platformio.ini) enables shared call
prologues (`-mcall-prologues`) and relaxation (`-mrelax` and `-Wl,--relax`).
Compare stock with all three flags removed on the same board, card and
clock. Time [sequential record I/O](../firmware-architecture.md#follow-a-cpm-file-copy)
through final close and verify the copies. Repeat the [disassembler size
comparison](complete/disassembler-size.md#measurement-method) with
each pair of settings to see how much of the decoder saving remains.

On an earlier 101,316-byte baseline, linker relaxation saved 854 flash bytes,
shared call prologues saved 5,484 and the combined link saved 6,442. On
the 92,472-byte shared BDOS build, the combined link used 87,364 flash
bytes (−5,108) with static SRAM at 3,949 bytes in both builds.
