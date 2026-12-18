# SIMH AltairZ80 pseudo-device on Rev 6

The first thing to get working is a file copy you can do entirely
from the CP/M 2.2 prompt. Use `R.COM` to bring a file in from the SD
card and `W.COM` to write a copy back out. That round trip is worth
delivering on its own. The simpler FEh commands come next. Banking,
interrupts and URL fetching can follow in any order. The separate
HDSK port can wait until banking works.

## First milestone — R.COM and W.COM

### Optional port assignment

Leave the pseudo-device **unassigned by default**. Neither startup nor
`boot` should claim FEh. Keep the existing floppy controller and ACIA
defaults independent of the pseudo-device.

- [ ] Register `simh` as a one-port internal device in
  [io_devices.h](../../../../firmware/lib/bus/io_devices.h). Use the existing
  [assign command](../../../reference/monitor-commands.md#port-assignments)
  and omit a default mapping in [iorq_init](../../../../firmware/lib/bus/io.c).
  Keep the assignment across guest resets and returns to the monitor.
- [ ] For stock clients starting with the default UART1 routes, use
  `attach 1 rw none` and `assign fe simh` before boot. After the test,
  use `assign fe none` to release FEh and `attach 1 rw uart1` to restore
  the default routes. Allow other addresses for custom clients. Moving
  the device cannot redirect a guest's hardcoded FEh requests.
- [ ] Check for physical devices at FEh and verify the Rev 6
  [J4 setting](../../../reference/classic-jumpers.md#j4-io-wait-address).
  The usual 00h–3Fh range misses FEh. Select all I/O (pins 11–12)
  to cover FEh, the console, ACIA1 and the floppy ports together.
  `assign` changes the firmware map only.

### Transfer workload

With the proposed mapping enabled,
[boot a disposable CP/M 2.2 disk](../../../guides/altairz80-disk-images.md).
Import a FAT file with `R.COM`, then use `W.COM` to export the CP/M
copy to a separate FAT directory without returning to the monitor.
Use the stock Z80, unbanked RAM and ACIA1 file attachments. This test
requires neither an RTC nor an ESP8266.

### CP/M 2.2 reference results

Traced FEh, 12h and 13h in [Open SIMH 4d383732](https://github.com/open-simh/simh/blob/4d38373206cd7c0ce8b94f5e16bd4429cb96430f/AltairZ80/altairz80_sio.c)
with an unbanked Z80. The disk hash covers the original image from
`cpm2.zip`. The utility hashes cover binary exports from that disk.

| File | SHA-256 |
| --- | --- |
| `cpm2.dsk` | `4dd50c78e3503d127f73e467268eeb377b556463370893546aded235faabe69c` |
| `R.COM` (READ 2.26) | `dba0cf4741a79f0057c902444ff04cbd71f4621db9f3f9469cc9305a8ca4cc59` |
| `W.COM` (WRITE 1.18) | `ac03302ccfdea98fdbbffa36ac215d14b723abb48d3b3a71b08b5ce0f55ee4ca` |

The simulator reports `SIMH005`. With only that string changed to
`SIMH003` in a disposable simulator copy, wildcard transfers worked
with both the disk utilities and RomWBW's READ 2.25 and WRITE 1.17
run under CP/M 2.2. `URL.COM` requested version 004 or later and quit.

| Input to READ 2.26 | Result with WRITE 1.18 |
| --- | --- |
| Empty file, fresh name | READ reports 0 kB and leaves no CP/M directory entry. WRITE reports a missing file. |
| 127, 128 or 129 copies of `X` | Text exports match exactly. Binary exports contain 128, 128 or 256 bytes respectively, padded with 1Ah. |
| Bytes 00h through FFh in order | Binary export matches all 256 bytes, including 1Ah. |

### Implement port FEh

- [ ] Start with version and reset (06h, 0Eh), reader and punch
  (03h–05h, 10h–11h), path separator and wildcard listing (1Ch–1Dh).
  Reply to 06h with `SIMH003` and a terminating zero. Handle the
  [bootstrap](../../../../guest/assets/SIMHBOOT.BIN) sequence of repeated 0Eh,
  16h and 12h. Return zero for unbanked memory on 12h. Initially accept
  CPU selection (13h, 14h), timer stop (16h) and idle (1Bh) as no-ops.
  Confirm single-file transfers first, then wildcard batches.
- [ ] Replay `R SRC/*.TXT` with two matches. READ sends 1Dh twice before
  the first IN, then repeats 1Dh before each subsequent byte. Advance
  only on IN. Preserve the prefix, pattern and position across 04h and
  05h. [FatFs](../../../../firmware/lib/fatfs/ff.c) stores a pointer to the
  pattern in `f_findfirst`, so keep it separate from the attach buffer.
- [ ] Add a small parser under [emulation](../../../../firmware/lib/emulation).
  Test idle IN, unsupported commands, interrupted replies and reset mid-command.
- [ ] Use the [dispatcher's deferred callback](../../../../firmware/lib/bus/io.c)
  to read filenames from guest RAM after acquiring the bus. Prepare
  replies before the next IN. Set failure as the initial result since
  a bus timeout skips the callback. Check that a failed read request
  cannot feed stale file data or queued UART bytes to `R.COM`.
  Preserve state across debugger stops. Clear partial commands and release
  session resources on a fresh launch, final exit or successful unassignment.

### ACIA1 file attachments

Check [ACIA1](../../../../firmware/lib/emulation/acia.c) input and output
independently on every FEh tape command, including after a debugger
stop. Use the existing [serial attachment](../../../reference/monitor-commands.md#serial-attachments)
code and file handles. ACIA0 continues to serve the console.

| Current attachment in the requested direction | Action on 04h (input) or 10h (output) |
| --- | --- |
| UART0 or UART1, including the startup default | Reject the request before touching any file. Keep the UART connected. |
| File, including one attached from the monitor | Flush output if applicable, close the old file, then attach the requested file. |
| None | Attach the requested file directly. |

Replace the file in place. Keep ACIA1's status/control port 12h and
data port 13h mapped throughout the change. Leave the opposite
direction and all other ACIAs unchanged. For example, `attach 1 r none`
allows `R.COM` while output stays on UART1 and `W.COM` is refused.
Rewind and detach apply only to files. They cannot change a UART route.

| FEh command | ACIA1 action |
| --- | --- |
| 04h / 05h | Attach the source file for `R.COM` to `ACIA_INPUT` / close it. |
| 03h | Rewind the input file and clear EOF. |
| 10h / 11h | Attach the destination file for `W.COM` to `ACIA_OUTPUT` / flush and close it. |

READ writes 03h to **port 12h** before 04h on FEh. It polls 12h
immediately, skipping the FEh attach result. With both directions free
for SIMH, expect 03h on success or 02h for a missing file, even with the
preceding ACIA reset. With UART output, preserve its transmit status.
On a refused 04h, ensure READ sees bit 0 clear on that poll
even with UART input queued. Keep the UART queue intact. WRITE reads
the FEh result after 10h. Neither client reads a completion status
after detach.

- [ ] Keep the monitor's existing `attach` behavior. If `attach 1 rw none`
  released 12h and 13h, claim them on the first file request if free.
  If ACIA1 has moved or another device occupies either port, reject
  the request before closing or opening files. Keep the pair mapped
  between transfers.
- [ ] If close fails, report failure and retain the handle for retry.
  If the new open fails after a successful close, leave that direction
  unattached. On exit, abort or unassignment, close only files still
  owned by SIMH and release any unused pair it claimed. Never reconnect
  a UART or reopen a replaced file automatically.
- [ ] Decide where to report a transfer or close failure after attach.
  Test a full card and a failed close without hanging the polling loop
  or losing track of an open file.
- [ ] Use the SD card root `/` as the host directory for reads, writes
  and wildcard searches, independent of the monitor's current directory
  and the boot image's location. With the monitor in `/SIMH`, verify
  that `R HELLO.TXT` reads `/HELLO.TXT` and `W OUT/HELLO.TXT T` writes
  `/OUT/HELLO.TXT`. A bare `W HELLO.TXT` can replace the original at
  `/HELLO.TXT`. Use a separate output directory for round-trip tests.
- [ ] Resolve paths without changing the monitor's working directory.
  Read the length at 0080h by default, mask off bit 7 and skip the first
  command-tail character. Bound all reads and paths. Return zero on a
  successful attach and nonzero on failure. Support relative subdirectories
  and stream wildcard results across intervening attaches. Reject traversal
  and check open files and mounted images **before** creating or truncating.
- [ ] Apply tape status only to the direction serving SIMH. Set bit 1
  for punch-ready and bit 0 while the reader has a file and has yet
  to encounter EOF. The first read past EOF returns 1Ah and clears bit 0.
  Later reads return zero. Preserve embedded 1Ah bytes. `W.COM` replaces
  the destination after the ownership checks. Ordinary monitor
  attachments retain append mode and the existing ACIA status behavior.
- [ ] Extend the [ACIA mock](../../../../firmware/test/acia_mock_test.c) with
  UART0 and UART1 refusals, mixed routes, file replacement in both
  directions, monitor changes during a stop, control writes before
  attach, EOF and rewind, replacing a longer file, failed opens, short
  writes, close errors, abort and repeated transfers without monitor
  intervention.

### Verify the first milestone

- [ ] In the [I/O mock](../../../../firmware/test/io_mock_test.c), check startup
  with FEh free and with external hardware present. Verify listing,
  assignment, relocation and removal. A failed move must preserve the
  previous mapping. Check that plain `boot` leaves FEh and ACIA1 alone.
  Verify rejected requests preserve default UART1 routing. After
  `attach 1 rw none`, verify the first transfer claims 12h and 13h.
  Check that replacing the only attached file never unassigns ACIA1
  and that ACIA0 still serves the console. Clear `simh` and check for
  a clean parser on reassignment.
- [ ] Run the [host checks](../../firmware-build.md#run-the-host-tests) and [integration tests](../../host-integration.md)
  and repeat the CP/M 2.2 transfers with the packaged firmware assets,
  disposable disks and actual clients on Rev 6. Compare binary transfers
  containing all byte values and text files of 0, 127, 128 and 129 bytes
  against the reference. Verify persistence after unmount and reboot.
  Recheck CP/M 2.2 boot, ACIA1 and RomWBW after leaving SIMH.
- [ ] Check that a failed open leaves existing files intact and that a
  second transfer succeeds after EOF or an error. Repeat the round trip
  after a warm boot.

## Next — simple commands

Start with commands that reuse the transfer code and existing firmware
services. Test each independently. If a feature needs more extensive
timer or driver changes, leave it for a separate follow-up.

- [ ] Verify interface reset with `RSETSIMH.COM`. Use `HDIR.COM` to check
  the separator, subdirectory listings, empty results and end marker.
  Test 22h with a relocated command tail, then verify that 0Eh restores
  0080h. Reject addresses outside Z80 RAM.

### CPU speed and elapsed time

- [ ] Reuse the [clock divider and restart path](../../../../firmware/lib/emulation/dma.c).
  On a 20 MHz Rev 6, verify `CPU 2` and `CPU 4` select divisors 10 and 5.
  Map the zero request from `CPU M` to the maximum configured speed.
  For other requests select a supported divider within board limits.
  Report the actual rate, check it on the clock pin and restore the
  monitor divider on exit. Check that CPU type requests leave it alone.
- [ ] Derive monotonic milliseconds from the [AVR timer](../../../../firmware/lib/avr/avr_timer.c).
  The SD callback runs at 100 Hz and guest ticks at 50 Hz. Include the
  fractional tick or use a finer timebase. Preserve SD timeouts, guest
  timer settings and Z80 PWM. Measure the cost on sequential file I/O.
- [ ] Test nested `TIMER S`, `TIMER P` and `TIMER Q` calls, the ten-entry
  stack limits and reset. Send timings to the console. Run `SPEED.COM`
  at both frequencies. Check that the stopwatch wraps at 65,536 ms and
  its two reads agree across a tick. For 1Bh, bound the idle delay and
  skip it when input, a halt request or an interrupt needs attention.

### RTC

- [ ] Reuse [cpmclock.c](../../../../firmware/lib/emulation/cpmclock.c). Latch
  six BCD bytes (year through second) for ZSDOS or a little-endian day
  number (1 on 1978-01-01) and three BCD time bytes for CP/M 3. Add the
  inverse day conversion for setting CP/M 3 time. Use the deferred
  callback to read the whole guest record in the caller's mapping and
  validate it before applying a change.
- [ ] Decide how clock writes persist. Open SIMH keeps separate offsets
  for the two clocks. Start with session offsets from the RTC so testing
  a guest date leaves the board clock alone. Check the two-digit year
  cutoff against the existing ZSDOS adapter. Test both setters, rollover
  during a read, leap days, invalid BCD, missing RTC and reset.
- [ ] Exercise both formats with a guest probe on unbanked RAM. Repeat
  the CP/M 3 clock check with `DATE` once a banked image boots.

## Later — independent projects

### Banked CP/M 3

- [ ] Boot a disposable copy of Peter Schorn's `cpm3.dsk` in
  AltairZ80. Check its startup script, `GENCPM.DAT`, loader and `BIOS3.MAC`.
  Trace port FEh through boot, a directory listing and a file copy. Record
  the common boundary, bank count checks, highest bank selected and any
  other required ports. C000h is the [simulator default](https://github.com/open-simh/simh/blob/master/AltairZ80/altairz80_cpu.c).
  Verify the generated system's layout before assuming it will boot.
- [ ] Use the deferred callback for bank switches. Stop on a bus timeout
  before the Z80 can fetch an instruction in the wrong bank.

At `COMMON=C000h`, ten private 48 KiB regions and one shared 16 KiB
region occupy 496 KiB. Use the last 16 KiB for the live copy of the
selected bank's middle region. This uses all sixteen physical pages of
the [two-window mapper](../../../hardware/cpu-ram-rtc.md#512kb-ram).
Start at `base 0` so the normal reset mapping, 10h at port 78h, already
selects bank 0 and preserves the boot code at FF00h.

| Guest range | Physical 32 KiB page, numbered in decimal |
| --- | --- |
| 0000h–7FFFh | Page 0 for bank 0, page `n + 1` for banks 1–9. |
| 8000h–BFFFh | First half of page 1. Save bank `n` in page `11 + floor(n / 2)`, first half for even banks and second half for odd banks. |
| C000h–FFFFh | Second half of page 1, shared by every bank. |

1. Check the requested bank and skip a repeat selection. Keep page 1
   mapped high throughout. Hold the bus until the new mapping is complete.
2. Map the outgoing storage page low and copy 16 KiB from 8000h to
   0000h or 4000h. Map the incoming storage page low and copy its half
   back to 8000h. Use a small AVR buffer with
   [mem_read16 and mem_write16](../../../../firmware/lib/bus/memory.c).
3. Map the incoming lower page, update the cached mapper byte and logical
   bank, then release the bus. Each change copies 32 KiB total, with no
   SD traffic. The live copy is authoritative until the next switch.

- [ ] Initialize unused bank contents deterministically for tests. Reject
  conflicting base settings before loading. Verify the first fetch in
  [z80_reset](../../../../firmware/lib/bus/z80.c) and restore the active mapping
  before resuming after monitor memory access.
- [ ] Open SIMH [defines 16 banks and masks the selector](https://github.com/open-simh/simh/blob/master/AltairZ80/altairz80_defs.h).
  Test whether the BIOS accepts a count of ten. For ten, range-check
  selectors and leave the mapping unchanged on invalid input. If the
  guest needs power-of-two wrapping and fits in eight, test an eight-bank
  profile. Never alias a required bank onto another bank.
- [ ] Also test native `COMMON=8000h` with a matching regenerated system.
  Fix page 1 high and switch only the low page, giving up to 15 banks
  without copying. Changing the FEh reply alone would make 8000h–BFFFh
  shared where a C000h image expects private storage. Compare switch
  times and actual TPA sizes. The TPA can extend into unused common RAM
  as shown in the [CP/M 3 System Guide, figures 1-2 and 1-3](https://www.cpm.z80.de/manuals/cpm3-sys.pdf).

- [ ] Extend the memory and I/O mocks. In the
  [host board model](../../../../firmware/test/integration/board.c), run a probe
  from common RAM. Verify distinct patterns in every bank across 7FFFh,
  8000h and BFFFh, shared writes at C000h and FFFFh, adjacent half-pages,
  repeated selections and a return to bank 0.
- [ ] Boot the unmodified image, run `DIR` and repeat the file round trip.
  Measure switch time, switches per record, `DIR` and a 130-record copy
  at the same clock for both memory layouts.

### Interrupt delivery

Open SIMH's [CPU loop](https://github.com/open-simh/simh/blob/master/AltairZ80/altairz80_cpu.c)
can push the PC and branch directly to the timer handler. On Rev 6,
asserting /INT lets the Z80 select its own entry point. Verify what the
board can deliver before claiming compatibility with a stock MP/M II XIOS.

- [ ] Trace the guest's interrupt mode, interval and handler. Implement
  start, stop and interval changes independently of the
  [native timer IRQ](../../../reference/dma-and-byte-io.md#50-hz-timer-0x160x17).
  Test the SIMH defaults of 100 ms and FC00h, including zero interval
  selecting the default. For arbitrary handlers, test a guest-provided
  vector or trampoline. Identify any XIOS change the guest needs.
- [ ] For 21h, test pending requests and priority with an IM 1 counter
  at 0038h and an IM 2 vector table. Scope /M1, /IORQ, /WAIT, /INT and
  data on Rev 6. Distinguish interrupt acknowledge from port dispatch,
  drive vector data only on the appropriate acknowledge and release it
  before the next cycle. Check simultaneous sources, DI/EI, HALT wakeup
  and bank switches. Document any unsupported modes or timing limits.

### URL.COM through an ESP8266 on UART1

The ESP8266 board is available for testing. Confirm its firmware, baud
rate and [secondary serial routing](../../../reference/classic-jumpers.md#j6-power-serial-and-reset-links-on-rev-5-and-rev-6).
Use physical [UART1](../../../../firmware/lib/avr/avr_uart.h) for the module
while the emulated ACIA1 endpoints serve FAT files. Keep UART0 available
for the console and **Ctrl+]**.

- [ ] Enable URL access only for a configured ESP8266. Check ownership
  before sending any probes. Keep other UART1 routes and baud changes
  from interfering during a fetch. Restore the previous serial settings
  on completion or abort. With URL access disabled, send nothing to UART1.
- [ ] Check the installed firmware before choosing the transport. For
  ESP-AT, test [passive socket reads](https://docs.espressif.com/projects/esp-at/en/release-v2.2.0.0_esp8266/AT_Command_Set/TCP-IP_AT_Commands.html)
  so the AVR can request bounded chunks as the Z80 consumes data. Test
  HTTP first. Verify certificate and hostname checks before enabling
  HTTPS. Keep Wi-Fi credentials outside guest commands and logs.
- [ ] Match the FEh protocol using `URL.COM` 1.00, which checks for
  interface version 004 or later. Test discovery with and without the
  module. Prefer a version reply that lets the utility decline a download
  before opening its destination when URL access is disabled. Verify that
  the other clients still work. Stream the response body without HTTP
  framing or modem replies. Return 1 then a byte for each available byte,
  including literal zero, and 0 at EOF. Bound URL length and timeouts.
  Reject malformed input before sending a request. Consume the whole
  command and return an empty stream if the module is unavailable.
- [ ] Use a mock UART and a controlled server with empty and binary
  responses larger than the AVR receive queue. Compare the downloaded
  CP/M file with the SIMH result. Test slow reads, disconnects, failure
  after partial data and cancellation. Report incomplete transfers on
  the console since the flag alone cannot distinguish failure from EOF.
  Repeat `R.COM` and `W.COM` with the ESP8266 connected and disconnected.

## After banking — optional HDSK port

Revisit demand for an alternative interface to mounted disk images after
banking works. The [Open SIMH HDSK controller](https://github.com/open-simh/simh/blob/master/AltairZ80/altairz80_hdsk.c)
uses FDh independently of the FEh pseudo-device. The local CP/M 2.2 disk's
`CBIOSX.MAC` already includes FDh support, so it offers a small test case
even without banking. Check which CP/M 3 and MP/M images use it before
deciding how much of the controller to implement.

Start with the [2018 FDh handler in diskemu.c](https://github.com/jblang/z80ctrl/blob/3ae06b93c8daf5d972f7973047983883bcfda46e/diskemu.c#L452-L650)
for the seven-byte read/write request and 19-byte parameter reply.
Commit `c7eb848` replaced that protocol with a custom DMA interface,
which `48b784a` later removed. The old handler assumed skewed 137-byte
floppy sectors and initialized only the 128 payload bytes on writes.
Derive the layout from the test image before reusing any transfer code.

- [ ] Boot CP/M 2.2 from floppy A: in AltairZ80 with a disposable HDSK0
  image on I:. Trace reset, parameter query, reads and writes during a
  directory listing and a file copy. Record the image geometry and status
  bytes. Compare the copy after remounting.
- [ ] If pursued, leave FDh unmapped by default and use a separate
  `assign fd hdsk` mapping. Reuse the [disk image slots](../../../../firmware/lib/emulation/diskimg.h)
  and their file ownership, write protection and flush handling. Define
  how HDSK0 selects a slot while floppy A: occupies slot 0. Match the
  reported sector size and preserve neighboring records on partial
  512-byte block writes.
- [ ] Verify the transfer timing. SIMH executes a pending read or write
  on the status IN. The old `drive_dma_result()` returned success before
  the transfer ran. The [current dispatcher](../../../../firmware/lib/bus/io.c)
  also supplies the IN byte before acquiring the bus for DMA. Inject a
  failed seek and a short transfer and check the status the BIOS reads.
  A reset before IN must never commit a pending write.
- [ ] Test two more failures from `3ae06b9`. A write to track 254,
  sector 32 fell back to offset zero. Verify out-of-range requests leave
  the first sector intact. Read one parameter byte, send 32 reset bytes,
  then issue a read. Verify the parser accepts the new command instead
  of restarting the parameter reply.
- [ ] Repeat the copy on Rev 6 with FEh unassigned and verify that the
  floppy and existing block DMA paths still work.

## Checks for each firmware change

- [ ] Record Rev 6 flash and static SRAM before and after with signed
  byte deltas and peak stack use. Run the relevant host mocks and
  integration tests. Repeat the CP/M 2.2 transfer checks with the
  packaged assets and record any change in throughput.
- [ ] Publish verified setup, limitations and command behavior in the
  guides and reference.

## Port FEh command reference for all milestones

Use the [Open SIMH command and tape handlers](https://github.com/open-simh/simh/blob/master/AltairZ80/altairz80_sio.c)
as the reference. Each row starts with an OUT of the command to FEh.
All subsequent bytes in the table also use FEh.

| Command | Following I/O |
| --- | --- |
| 00h | Print the current millisecond count. |
| 01h / 02h / 0Fh | Push a start time / print elapsed time and pop / print elapsed time without popping. |
| 03h / 04h / 05h | Rewind the reader / attach input and read status / detach input. |
| 06h | Read the interface version through its terminating zero. |
| 07h / 09h | Read one ZSDOS / CP/M 3 clock snapshot. |
| 08h / 0Ah | Write the low then high byte of the guest address of the corresponding clock record. |
| 0Bh / 0Ch | Read the current bank / write one bank number. |
| 0Dh | Read the common base, low byte first. |
| 0Eh | Reset the parser, timer stack, filename enumeration and command-tail address. Preserve the selected bank. |
| 10h / 11h | Attach output and read status / detach output. |
| 12h | Read the number of available banks, zero when unbanked. |
| 13h / 14h | Consume Z80 and 8080 selection requests without changing the CPU. |
| 15h / 16h | Start / stop periodic interrupts. |
| 17h / 18h | Write a 16-bit interval in milliseconds / handler address, low byte first. |
| 19h / 1Ah | Reset the stopwatch / latch elapsed milliseconds and read the low then high byte. |
| 1Bh | Yield briefly when idle. |
| 1Ch / 1Dh | Read the path separator / read matching names, each NUL-terminated, with an empty name at the end. Repeated 1Dh resumes the listing. |
| 1Eh | Write a NUL-terminated URL. Read an availability flag before each data byte. Zero ends the stream. |
| 1Fh / 20h | Read / write the Z80 frequency in kHz, low byte first. |
| 21h | Write the interrupt request number followed by the data bus byte. |
| 22h | Write a relocated command-tail address as four little-endian bytes, upper two zero on Z80. |
