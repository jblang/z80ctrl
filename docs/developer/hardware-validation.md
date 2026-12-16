# Rev 6 hardware checks

Follow the [firmware installation guide](../guides/firmware-installation.md#build-and-upload-on-rev-6)
to upload the build before running board checks. Use a disposable FAT32 card
or a backup copy of your card. Keep a pristine copy of every disk image
used in a write test. Use `unmount` before removing an image used by the
firmware. Open the monitor at 115200 baud and check that `dir` lists the
card. Choose the checks below for the code you changed. For DMA and guest
services, also run the [guest test suites](guest-tests.md). For standalone
BDOS changes, use the [direct CP/M launch check](guest-tests.md#direct-cpm-launch).

## Disk writes across a reboot

1. Put `SIMHBOOT.BIN` in the card root. At the monitor, run
   `boot CPMTEST.DSK` with a writable copy of a known-good AltairZ80
   CP/M image.
2. In CP/M, run `PIP CHECK.TXT=SOURCE.TXT`, using an existing text file
   as the source. Wait for the CP/M prompt, then press **Ctrl+]**.
3. At the monitor, run `unmount 0` and boot the same image again. In
   CP/M, `TYPE CHECK.TXT` should show the original contents.
4. With a second writable image mounted as drive B, repeat the copy
   with `PIP B:CHECK.TXT=A:SOURCE.TXT`. Unmount and remount unit 1
   before verifying the copy on B.

### Rebuild a program on the second disk

For a write test that also exercises the compiler and linker, boot the
[AltairZ80 CP/M 2.2 disks] with a disposable copy of `app.dsk` on `B:`.
Run `B:FAC` with input `5` to check the supplied binary. It should print
`120`. Press **Ctrl+C** to return to CP/M.

The application disk includes the [SPL] compiler, the factorial source and
the language manual. To inspect them, enter `WM B:FAC.SPL` or `WM B:SPL.TXT`
at the `A>` prompt. In WordMaster, **Ctrl+C** pages forward and **Ctrl+R**
pages back. Press **Esc**, then **Q** and **Y** to quit without saving.

Build a second copy under a new name so the original stays intact.
`SPL` writes `FAC.REL` on `B:`, and Link-80 on `A:` links it into
`B:FACNEW.COM`.

```text
A>B:
B>SPL FAC
...
No errors. Code = 848. Free memory = 29093.

B>A:L80 FAC,FACNEW/N/E
...
B>
```

Return to the monitor with **Ctrl+]**, unmount both disks, then repeat
the mount and boot sequence. Run `B:FACNEW` from the `A>` prompt and
confirm that `5` still gives `120`.

## Time a CP/M file copy

Use the [RomWBW local and mapped drives](romwbw-port.md#copy-between-local-and-mapped-drives)
to time PIP in both directions with a 130-record binary file (16,640 bytes).
Keep the board, card, Z80 clock and source file the same between runs.
Time each copy until the CP/M prompt returns so the measurement includes
the final close. Compare the returned file with the source byte for byte.
The [Rev 6 board results](plans/guest-service-board-tests.md#hardware-run-on-2026-12-11)
give timings for this workload on CP/M 2.2 and CP/M 3.

## Bank boundary and guest launch

With banked RAM fitted, use a scratch area spanning addresses `0FFFD` to
`10003`. Run these commands at the monitor.

```text
z80ctrl:/>base 0
z80ctrl:/>poke fffd 55
z80ctrl:/>poke 10003 66
z80ctrl:/>fill fffe 10002 aa
z80ctrl:/>dump fffd 10003
...
z80ctrl:/>
```

Expect `55 AA AA AA AA AA 66`. The five fill bytes cross the bank
boundary and the bytes on either side retain their original values.

On the 512 KiB companion board, check the first opcode after reset.
Use scratch RAM at `20000h` and `30000h` with the default HALT break
enabled and signal watches off.

```text
z80ctrl:/>base 20000
z80ctrl:/>poke 0 3e 4b d3 01 76
z80ctrl:/>poke 10000 76
z80ctrl:/>run 0
Kz80ctrl:/>base 0
z80ctrl:/>
```

The first program prints `K` and halts. The second `poke` leaves a
different bank selected with a HALT at address zero. If the monitor
restores the base bank too late, the first fetch gets that HALT and
the prompt returns without the `K`.

## Check indexed CB stepping on Rev 6

Use scratch guest RAM. This check overwrites the reset vector so the
[debugger](../../firmware/lib/bus/z80.c) can start at the test instruction.

1. Place `DD CB 05 46 00` at 0000h. This tests bit 0 at `(ix+5)`
   and puts a NOP at 0004h.
2. Follow the [debugger procedure](../guides/monitor.md#debugging) to set
   `break opfetch` and `watch opfetch 0 4`.
3. Enter `debug 0`. The first stop should show `bit 0, (ix+5)` at 0000h.
4. Enter `step` once. Expect `nop` and a stop at 0004h. Clear the test
   breakpoint and watch when done.

The [simulated stepping comparison](plans/complete/disassembler-size.md#verification)
covers the same boundary. Board timing and peak stack use remain
unmeasured.

## Serial file transfers

After each transfer, check that the monitor prompt reappears without
pressing Enter. In particular, watch for a missing prompt when Minicom
returns to the terminal after `sz` or `rx`.

For ZMODEM, [set up Minicom](../guides/monitor.md#send-from-minicom-with-zmodem)
with `sz -vv -b -w 1024` at 115200 baud. With an empty monitor prompt,
send a batch containing an empty file, a 1,024-byte file and a 65,539-byte
binary file with all 256 byte values. Verify the exact lengths and contents
on the disposable card. Change the source files and send them again to
check that the originals stay intact.

Use an empty Minicom download directory and [send the three files
back](../guides/monitor.md#send-to-minicom-with-zmodem) with one `sz` command.
Check that Minicom starts receiving automatically and compare the
downloads byte for byte with the originals. For the buffer sizes and UART
handoff, see [ZMODEM transfers](monitor-implementation.md#zmodem-transfers).

For the following checks, [enable `FEAT_XYMODEM=1`](../guides/firmware-installation.md#select-firmware-features)
and use a terminal with XMODEM and YMODEM support. At the monitor, run
`rx RX128.BIN` and send a 33,792-byte file in XMODEM 128-byte mode.
Repeat with `rx RX1K.BIN` and a 263,168-byte file in XMODEM-1K mode.
These sizes force packet numbers through 255, 0, and 1. Send each file
back with `sx RX128.BIN` or `sx RX1K.BIN` and use XMODEM receive
on the host. Save the returned files under new names and compare them
byte for byte with the originals. Both sizes are multiples of 1,024,
so padding cannot account for a difference.

For a YMODEM batch, run `rx` without a filename and send `YMDATA.BIN`
(1,024 bytes) and `EMPTY.BIN` (zero bytes). Check both names with `dir`.
Send each back with `sx` and XMODEM receive. Compare the data file
with the original and confirm that the returned empty file is zero bytes.

## Check one SPI transaction

[Reserve the SPI header] and check the idle select before connecting the
MCP3008. The firmware preloads the reserved pins high once the expanders
respond to individual addresses, then makes the pins outputs. If the select
glitches at startup, check the latch and direction writes against the
[MCP23S17 register definitions].

For an MCP3008 on SPI1 at U2 address 1, use the [`z8c_spi_xfer`
example][z8c_spi_xfer-example]. Send `01 80 00` at the slow clock in one [DMA
request]. Check the status before reading the reply from the same buffer.
Discard the first byte. The low two bits of the second and all eight bits of
the third form the channel 0 sample.

Check for one active select spanning 24 clock cycles per sample, including with
the guest timer running. Expect readings near 0 at ground and 1023 at the
reference voltage. See [MCP3008 Figure 6-1].

## RTC, video, and bus timing

- With a DS1302 fitted, set the clock with `date yy mm dd wd hh mm ss`.
  Read it twice with `date` a few seconds apart. Check the fields and
  that the seconds advance. A retention check also requires a battery.
- With a TMS9918A fitted, temporarily change the startup call in
  [z80ctrl.c](../../firmware/src/z80ctrl.c) to `tms_init(TMS_MULTICOLOR)`
  and upload that build. Run `tmsdump 3800 3aff`. Expect six groups of
  four identical 32-byte rows. The first group repeats `00`–`1f` and
  the last repeats `a0`–`bf`. Restore the normal startup call and firmware.
- On a Rev 6 with a 20 MHz AVR, set `clkdiv 10` and check for a 2 MHz
  Z80 clock during execution. With a scope or logic analyzer, watch the signals shown on the
  [Rev 6 schematic](../../hardware/rev6/z80ctrl_schematic_REV6.pdf). Probe
  `/BUSREQ`, `/BUSACK`, and the memory strobes during a monitor memory
  operation. The Z80 should release the bus before the AVR asserts a
  memory strobe.

[AltairZ80 CP/M 2.2 disks]:
  ../guides/altairz80-disk-images.md#boot-an-altairz80-image
[SPL]: https://github.com/jblang/spl
[Reserve the SPI header]: ../hardware/io-expander.md#reserve-populated-spi-headers
[z8c_spi_xfer-example]: ../reference/guest-assembly.md#iox-spi
[DMA request]: ../reference/dma-and-byte-io.md#iox-spi-transfer-0x26
[MCP3008 Figure 6-1]:
https://ww1.microchip.com/downloads/aemDocuments/documents/MSLD/ProductDocuments/DataSheets/MCP3004-MCP3008-Data-Sheet-DS20001295.pdf#page=21
[MCP23S17 register definitions]: ../../firmware/lib/iox/mcp23s17.h
