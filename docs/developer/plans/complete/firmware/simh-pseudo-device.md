# SIMH AltairZ80 pseudo-device on Rev 6

**Complete · 2026-12-21.** AltairZ80 CP/M 2.2 and banked CP/M 3 passed
byte-for-byte file transfers on a physical Rev 6 board. Removing redundant
DMA services and adding the review fixes saved **1,224 bytes of flash**
and **37 bytes of static SRAM**. The migrated RomWBW package passed
its host and Rev 6 board tests.

## Outcome

- **File transfers.** The original `R` and `W` utilities
  [copy files between CP/M and the SD card](../../../../guides/altairz80-disk-images.md#copy-files-between-cpm-and-the-sd-card).
  ACIA1 starts detached. The utilities leave an explicitly connected
  UART alone.
- **Banked CP/M 3.** The supplied disk uses port 78h on the 512 KiB RAM
  board. Matching the common area to the hardware eliminated a 32 KiB
  copy on each bank change and retained a 57K TPA. The original disk
  requires the retired SIMH banking interface.
- **Hard disks.** FDh defaults to 512-byte RomWBW blocks. The `simh`
  mount option selects the 128-byte records used by standard 8 MiB
  AltairZ80 images. The card includes an empty hard disk and all five
  images from `cpm2.zip`.
- **RomWBW.** Both z80ctrl ROM configurations now require FEh and FDh.
  The firmware still allows either port to be disabled independently
  for other guests. CP/NET continues to use the shared BDOS mailbox.
- **Native programs.** The [guest library](../../../../reference/guest-assembly.md#simh-pseudo-device)
  uses FEh for file attachments, timing, clocks, interrupts and CPU speed,
  and FDh for disk transfers. [Port 07h](#retiring-redundant-dma-services)
  retains BDOS-on-FAT, direct FatFs, native arguments and mailbox relocation.

### Rev 6 results

The [stock build](#final-linked-sizes-and-board-timings) after DMA
removal and review uses **88,556 bytes of flash** and **4,662 bytes of static SRAM**.
That is 4,526 bytes of flash and 827 bytes of static SRAM above the
original `484ef70` build. Static SRAM excludes stack and heap.

Before DMA removal, the 10 MHz Z80 imported 16,640 bytes in **5.094 s**
and exported them in **4.365 s**. Changing the CP/M 3 memory layout cut
the time for `DIR` from **138.234 s** to **2.704 s** in a paired trial.
The [512-byte HDSK and DMA trials](#romwbw-hdsk-geometry-2026-12-21)
gave similar times. Each 128-byte AltairZ80 write updates a full card
sector and takes longer per byte.

### Limits and remaining checks

The [experimental RomWBW build](#separate-romwbw-port) booted both CP/M
systems on the board but reported zero timer ticks. The final packaged
port uses its own 50 Hz interrupts. The [final board run](#final-rev-6-board-run-2026-12-21)
passed the smoke test, both HDSK geometries and the timer and CPU speed
checks. UART1 was disconnected, so the wired loopback test was skipped.
The redirection guard was tested with an output file.

Three other board checks remain open, covering
[FDh without FEh](../../loose-ends/hdsk-without-feh.md),
[clock and interrupt signals](../../loose-ends/simh-signals.md) and
[peak stack use](../../loose-ends/simh-stack.md).

The Z80 selects its own interrupt vector. Guests must install a vector
or trampoline. Stock MP/M II XIOS compatibility remains unverified.
CPU type switching is unsupported. URL fetching and a timed physical
CP/M disk workload were deferred by request. The direct disk benchmark
measures drive operations only.

## Original plan

Start with a round trip entirely at the CP/M 2.2 prompt on an unbanked
Z80. Import a FAT file with `R.COM`, export it to another directory with
`W.COM`, then compare the bytes after unmounting and rebooting. Keep the
console available and protect any UART already in use. This first
milestone needed neither a clock board nor a network adapter.

Add the simpler FEh commands next. Investigate banking, interrupts and
ESP8266 downloads independently, then decide how much of FDh to support
once banking worked. The work started on a clean `484ef70` with AVR-GCC
7.3.0 and a 20 MHz Rev 6 board. Commit `97f33d9` delivered file transfers
and speed control. Commit `b4b1c53` enabled both SIMH ports on Rev 6 and
bundled the CP/M disks. It was the baseline for the DMA removal.

## Experiments and decisions

The phases below follow the implementation order. The detailed trial
notes retain the original acceptance criteria, including checks replaced
when the design changed. The [FEh reference](../../../../reference/dma-and-byte-io.md#simh-pseudo-device-feh)
and [FDh reference](../../../../reference/dma-and-byte-io.md#simh-hard-disk-controller-fdh)
describe the shipped protocols.

| Phase | Experiment | Decision and evidence |
| --- | --- | --- |
| 1 | [File clients and ACIA routing](#file-clients-and-acia-routing) | Share attachment handling with the monitor. Keep separate read and write routes. The first feature build cost 2,324 B of flash, reduced to 1,712 B over its matching baseline. |
| 2 | [Time and interrupt services](#time-and-interrupt-services) | Use the AVR timer and per-session RTC offsets. Moving interrupt handling out of the ordinary dispatch path brought file timings back within 0.7% of the first milestone. |
| 3 | [Banked CP/M 3](#banked-cpm-3) | Retire the C000h copy scheme, then remove FEh banking. Regenerate the guest for 8000h common RAM and direct writes to 78h. |
| 4 | [Hard disk transfers](#hard-disk-transfers) | Compare per-record sync, delayed writes and larger sectors. Keep immediate status and a single fixed AltairZ80 geometry alongside the fast RomWBW path. |
| 5 | [Packaging and physical startup](#packaging-and-physical-startup) | Ship ready-to-use images. Reproduce the RomWBW startup hang on the host and guard the entire bank register range in the separate ROM. |
| 6 | [Retiring redundant DMA services](#retiring-redundant-dma-services) | Adopt the SIMH drivers in the packaged ROM. Keep the mailbox for filesystem calls and native arguments. Both CP/NET requesters [passed on the host](#after-dma-removal). |
| Deferred | [URL.COM](#urlcom-through-an-esp8266-on-uart1) | Keep SIMH003 discovery and consume URL commands without contacting UART1. |

### Trial log and rejected approaches

#### File clients and ACIA routing

The original checks below describe the transfer protocol and its failure
cases. The final tests cover both the detached startup route and the
earlier explicit UART1 route. Short writes and close failures used fault
injection. The board tests used disposable images on a working card.

##### Compile-time feature flag

Stock firmware enables `FEAT_SIMH=1`. Set `FEAT_SIMH=0` to leave FEh
unhandled. Keep the existing floppy controller independent of the
pseudo-device. ACIA1 starts detached in every build. This supersedes the
original UART1 startup default independently of the FEh feature switch.

- Dispatch fixed port `FEh` directly inside
  [iorq_dispatch](../../../../../firmware/lib/bus/io.c) under `#if FEAT_SIMH`,
  matching the fixed-port design in
  [IORQ and bus transfers](iorq-optimization.md#phase-2-fixed-port-dispatch-survey-autodetection-and-gpior0-flags).
  The proposed port override became a fixed `SIMH_PORT` of `0xfe`.
  The first proposal kept state across guest resets and monitor returns.
  The implementation preserves state at debugger stops and releases it
  on reset or final exit.
- Start ACIA1 detached regardless of `FEAT_SIMH`. On an enabled
  build, a plain boot should allow READ and WRITE without monitor
  attachment commands. Use `attach 1 rw uart1` explicitly when testing
  UART protection and restore `attach 1 rw none` afterwards.
- Check for physical devices at FEh and verify the Rev 6
  [J4 setting](../../../../reference/classic-jumpers.md#j4-io-wait-address).
  The usual 00h–3Fh range misses FEh. Select all I/O (pins 11–12)
  to cover FEh, the console, ACIA1 and the floppy ports together.

##### Transfer workload

With `FEAT_SIMH=1` built and ACIA1 detached,
[boot a disposable CP/M 2.2 disk](../../../../guides/altairz80-disk-images.md).
Import a FAT file with `R.COM`, then use `W.COM` to export the CP/M
copy to a separate FAT directory without returning to the monitor.
Use the stock Z80, unbanked RAM and ACIA1 file attachments. This test
requires neither an RTC nor an ESP8266.

##### CP/M 2.2 reference results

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

##### Implement port FEh

- Start with version and reset (06h, 0Eh), reader and punch
  (03h–05h, 10h–11h), path separator and wildcard listing (1Ch–1Dh).
  Reply to 06h with `SIMH003` and a terminating zero. Handle the
  [bootstrap](../../../../../guest/assets/SIMHBOOT.BIN) sequence of repeated 0Eh,
  16h and 12h. Return zero for unbanked memory on 12h. Initially accept
  CPU selection (13h, 14h), timer stop (16h) and idle (1Bh) as no-ops.
  Confirm single-file transfers first, then wildcard batches.
- Replay `R SRC/*.TXT` with two matches. READ sends 1Dh twice before
  the first IN, then repeats 1Dh before each subsequent byte. Advance
  only on IN. Preserve the prefix, pattern and position across 04h and
  05h. [FatFs](../../../../../firmware/lib/fatfs/ff.c) stores a pointer to the
  pattern in `f_findfirst`, so keep it separate from the attach buffer.
- Add a small parser under [emulation](../../../../../firmware/lib/emulation).
  Test idle IN, unsupported commands, interrupted replies and reset mid-command.
- Use the [dispatcher's deferred callback](../../../../../firmware/lib/bus/io.c)
  to read filenames from guest RAM after acquiring the bus. Prepare
  replies before the next IN. Set failure as the initial result since
  a bus timeout skips the callback. Check that a failed read request
  cannot feed stale file data or queued UART bytes to `R.COM`.
  Preserve state across debugger stops. Clear partial commands and release
  session resources on a fresh launch or final exit.

##### ACIA1 file attachments

Check [ACIA1](../../../../../firmware/lib/emulation/simh/acia.c) input and output
independently on every FEh tape command, including after a debugger
stop. Use the existing [serial attachment](../../../../reference/monitor-commands.md#serial-attachments)
code and file handles. ACIA0 continues to serve the console.

| Current attachment in the requested direction | Action on 04h (input) or 10h (output) |
| --- | --- |
| UART0 or UART1 | Reject the request before touching any file. Keep the UART connected. |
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

- Keep the monitor's existing `attach` behavior. Ports `12h` and `13h`
  stay fixed for ACIA1 and are gated by `acia_attached(1)`, so after
  `attach 1 rw none` the first SIMH file attach re-enables the pair for
  transfers. Keep the pair active between transfers while attached.
- If close fails, report failure and retain the handle for retry.
  If the new open fails after a successful close, leave that direction
  unattached. On exit or abort, close only files still owned by SIMH.
  Never reconnect a UART or reopen a replaced file automatically.
- Decide where to report a transfer or close failure after attach.
  Test a full card and a failed close without hanging the polling loop
  or losing track of an open file.
- Use the SD card root `/` as the host directory for reads, writes
  and wildcard searches, independent of the monitor's current directory
  and the boot image's location. With the monitor in `/SIMH`, verify
  that `R HELLO.TXT` reads `/HELLO.TXT` and `W OUT/HELLO.TXT T` writes
  `/OUT/HELLO.TXT`. A bare `W HELLO.TXT` can replace the original at
  `/HELLO.TXT`. Use a separate output directory for round-trip tests.
- Resolve paths without changing the monitor's working directory.
  Read the length at 0080h by default, mask off bit 7 and skip the first
  command-tail character. Bound all reads and paths. Return zero on a
  successful attach and nonzero on failure. Support relative subdirectories
  and stream wildcard results across intervening attaches. Reject traversal
  and check open files and mounted images **before** creating or truncating.
- Apply tape status only to the direction serving SIMH. Set bit 1
  for punch-ready and bit 0 while the reader has a file and has yet
  to encounter EOF. The first read past EOF returns 1Ah and clears bit 0.
  Later reads return zero. Preserve embedded 1Ah bytes. `W.COM` replaces
  the destination after the ownership checks. Ordinary monitor
  attachments retain append mode and the existing ACIA status behavior.
- Extend the [ACIA mock](../../../../../firmware/test/acia_mock_test.c) with
  UART0 and UART1 refusals, mixed routes, file replacement in both
  directions, monitor changes during a stop, control writes before
  attach, EOF and rewind, replacing a longer file, failed opens, short
  writes, close errors, abort and repeated transfers without monitor
  intervention.

##### Verify the first milestone

- In the [I/O mock](../../../../../firmware/test/io_mock_test.c), check
  `FEAT_SIMH=0` (FEh unhandled / `FFh`) and
  `FEAT_SIMH=1` (FEh handled, with external hardware still able to share
  the bus when absent). Check that plain `boot` preserves the detached
  startup route and that explicit UART1 routing is protected. Verify
  that the first transfer activates ACIA1 `12h` and
  `13h`. Check that replacing the only attached file keeps ACIA1 active,
  ACIA0 still serves the console, and a fresh launch starts with a clean
  parser.
- Run the [host checks](../../../firmware-build.md#run-the-host-tests) and [integration tests](../../../host-integration.md)
  and repeat the CP/M 2.2 transfers with the packaged firmware assets,
  disposable disks and actual clients on Rev 6. Compare binary transfers
  containing all byte values and text files of 0, 127, 128 and 129 bytes
  against the reference. Verify persistence after unmount and reboot.
  Recheck CP/M 2.2 boot, ACIA1 and RomWBW after leaving SIMH.
- Check that a failed open leaves existing files intact and that a
  second transfer succeeds after EOF or an error. Repeat the round trip
  after a warm boot.

#### Time and interrupt services

Speed selection, elapsed time, idle, session clocks and interrupt delivery
shipped. Clock-rate checks used loop timings. IM 1 and IM 2 probes verified
delivery and priority. The original targets below also called for direct
pin measurements and XIOS testing. Neither was part of the board results.
The probes do not establish behavior for every combination of HALT, masked
interrupts and bank changes.

Start with commands that reuse the transfer code and existing firmware
services. Test each independently. If a feature needs more extensive
timer or driver changes, leave it for a separate follow-up.

- Verify interface reset with `RSETSIMH.COM`. Use `HDIR.COM` to check
  the separator, subdirectory listings, empty results and end marker.
  Test 22h with a relocated command tail, then verify that 0Eh restores
  0080h. Reject addresses outside Z80 RAM.

##### CPU speed and elapsed time

- Reuse the [clock divider and restart path](../../../../../firmware/lib/emulation/simh/simh.c).
  On a 20 MHz Rev 6, verify `CPU 2` and `CPU 4` select divisors 10 and 5.
  Map the zero request from `CPU M` to the maximum configured speed.
  For other requests select a supported divider within board limits.
  Report the actual rate, check it on the clock pin and restore the
  monitor divider on exit. Check that CPU type requests leave it alone.
- Derive monotonic milliseconds from the [AVR timer](../../../../../firmware/lib/avr/avr_timer.c).
  The SD callback runs at 100 Hz and guest ticks at 50 Hz. Include the
  fractional tick or use a finer timebase. Preserve SD timeouts, guest
  timer settings and Z80 PWM. Measure the cost on sequential file I/O.
- Test nested `TIMER S`, `TIMER P` and `TIMER Q` calls, the ten-entry
  stack limits and reset. Send timings to the console. Run `SPEED.COM`
  at both frequencies. Check that the stopwatch wraps at 65,536 ms and
  its two reads agree across a tick. For 1Bh, bound the idle delay and
  skip it when input, a halt request or an interrupt needs attention.

##### RTC

- Reuse [cpmclock.c](../../../../../firmware/lib/emulation/calendar.c). Latch
  six BCD bytes (year through second) for ZSDOS or a little-endian day
  number (1 on 1978-01-01) and three BCD time bytes for CP/M 3. Add the
  inverse day conversion for setting CP/M 3 time. Use the deferred
  callback to read the whole guest record in the caller's mapping and
  validate it before applying a change.
- Decide how clock writes persist. Open SIMH keeps separate offsets
  for the two clocks. Start with session offsets from the RTC so testing
  a guest date leaves the board clock alone. Check the two-digit year
  cutoff against the existing ZSDOS adapter. Test both setters, rollover
  during a read, leap days, invalid BCD, missing RTC and reset.
- Exercise both formats with a guest probe on unbanked RAM. Repeat
  the CP/M 3 clock check with `DATE` once a banked image boots.

##### Interrupt delivery

Open SIMH's [CPU loop](https://github.com/open-simh/simh/blob/master/AltairZ80/altairz80_cpu.c)
can push the PC and branch directly to the timer handler. On Rev 6,
asserting /INT lets the Z80 select its own entry point. Verify what the
board can deliver before claiming compatibility with a stock MP/M II XIOS.

- Trace the guest's interrupt mode, interval and handler. Implement
  start, stop and interval changes independently of the
  original DMA timer interrupt. [Phase 6](#retiring-redundant-dma-services)
  later retired that interrupt source.
  Test the SIMH defaults of 100 ms and FC00h, including zero interval
  selecting the default. For arbitrary handlers, test a guest-provided
  vector or trampoline. Identify any XIOS change the guest needs.
- For 21h, test pending requests and priority with an IM 1 counter
  at 0038h and an IM 2 vector table. Scope /M1, /IORQ, /WAIT, /INT and
  data on Rev 6. Distinguish interrupt acknowledge from port dispatch,
  drive vector data only on the appropriate acknowledge and release it
  before the next cycle. Check simultaneous sources, DI/EI, HALT wakeup
  and bank switches. Document any unsupported modes or timing limits.

#### Banked CP/M 3

The FEh banking designs below are historical. The final BIOS uses
port 78h directly. The original C000h and regenerated 8000h systems were compared on
the host and board. The FEh simulator trace, half-page initialization
and debugger restoration checks below were superseded by the native
15-bank probe. They are retained as design criteria for the retired mapper.

- Boot a disposable copy of Peter Schorn's `cpm3.dsk` in
  AltairZ80. Check its startup script, `GENCPM.DAT`, loader and `BIOS3.MAC`.
  Trace port FEh through boot, a directory listing and a file copy. Record
  the common boundary, bank count checks, highest bank selected and any
  other required ports. C000h is the [simulator default](https://github.com/open-simh/simh/blob/master/AltairZ80/altairz80_cpu.c).
  Verify the generated system's layout before assuming it will boot.
- Use the deferred callback for bank switches. Stop on a bus timeout
  before the Z80 can fetch an instruction in the wrong bank.

The initial C000h implementation (removed after the native test) used ten
private 48 KiB regions and one shared 16 KiB region, occupying 496 KiB.
The last 16 KiB held the live copy of the
selected bank's middle region. This uses all sixteen physical pages of
the [two-window mapper](../../../../hardware/cpu-ram-rtc.md#512kb-ram).
The original reset mapping (10h at port 78h) selected bank 0 and preserved
the boot code at FF00h. The table and sequence below describe the retired
implementation.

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
   [mem_read16 and mem_write16](../../../../../firmware/lib/bus/memory.c).
3. Map the incoming lower page, update the cached mapper byte and logical
   bank, then release the bus. Each change copies 32 KiB total, with no
   SD traffic. The live copy is authoritative until the next switch.

- Initialize unused bank contents deterministically for tests. Reject
  conflicting base settings before loading. Verify the first fetch in
  [z80_reset](../../../../../firmware/lib/bus/z80.c) and restore the active mapping
  before resuming after monitor memory access.
- Open SIMH [defines 16 banks and masks the selector](https://github.com/open-simh/simh/blob/master/AltairZ80/altairz80_defs.h).
  The original BIOS accepted ten, and the regenerated BIOS accepts fifteen.
  Range-check selectors and leave the mapping unchanged on invalid input.
- Also test native `COMMON=8000h` with a matching regenerated system.
  Fix page 1 high and switch only the low page, giving up to 15 banks
  without copying. Changing the FEh reply alone would make 8000h–BFFFh
  shared where a C000h image expects private storage. Compare switch
  times and actual TPA sizes. The TPA can extend into unused common RAM
  as shown in the [CP/M 3 System Guide, figures 1-2 and 1-3](https://www.cpm.z80.de/manuals/cpm3-sys.pdf).

- Extend the memory and I/O mocks. In the
  [host board model](../../../../../firmware/test/integration/board.c), run a probe
  from common RAM. Verify distinct patterns in every bank across 7FFFh,
  8000h and BFFFh, shared writes at C000h and FFFFh, adjacent half-pages,
  repeated selections and a return to bank 0.
- Boot the original C000h image with the retired mapper and regenerate
  a matching 8000h system. Compare `DIR` and file copies on the same board
  and clock. See the [8000h trial](#native-8000h-common-ram-test-2026-12-21).

The final mapper keeps page 1 mapped at 8000h–FFFFh. Bank 0 uses page 0
and banks 1–14 use pages 2–15, with no memory copies on switches. Generate
the matching guest with the [CP/M 3 disk builder](../../../host-integration.md#regenerate-the-packaged-cpm-3-disk).

#### Hard disk transfers

FDh and FEh can be enabled independently. The original plan called for a
simulator trace. The evidence here comes from CP/M clients, direct drive
tests on the host and board, and fault injection on the host.
The FDh-only build linked successfully. Its physical test is tracked
[separately](../../loose-ends/hdsk-without-feh.md).

**Original criteria.**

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

- Boot CP/M 2.2 from floppy A: in AltairZ80 with a disposable HDSK0
  image on I:. Trace reset, parameter query, reads and writes during a
  directory listing and a file copy. Record the image geometry and status
  bytes. Compare the copy after remounting.
- Gate FDh behind a separate compile-time flag
  (`FEAT_SIMH_HDSK=1` by default) on fixed port FDh. Reuse the [disk image slots](../../../../../firmware/lib/emulation/simh/image.h)
  and their file ownership, write protection and flush handling. Define
  how HDSK0 selects a slot while floppy A: occupies slot 0. Match the
  reported sector size and preserve neighboring records on partial
  512-byte block writes.
- Verify the transfer timing. SIMH executes a pending read or write
  on the status IN. The old `drive_dma_result()` returned success before
  the transfer ran. The [current dispatcher](../../../../../firmware/lib/bus/io.c)
  also supplies the IN byte before acquiring the bus for DMA. Inject a
  failed seek and a short transfer and check the status the BIOS reads.
  A reset before IN must never commit a pending write.
- Test two more failures from `3ae06b9`. A write to track 254,
  sector 32 fell back to offset zero. Verify out-of-range requests leave
  the first sector intact. Read one parameter byte, send 32 reset bytes,
  then issue a read. Verify the parser accepts the new command instead
  of restarting the parameter reply.
- Repeat the copy on Rev 6 with `FEAT_SIMH=0` and verify floppy reads.
  The [remaining board check](../../loose-ends/hdsk-without-feh.md) uses
  512-byte HDSK transfers in place of the original block DMA check.

#### Packaging and physical startup

The work expanded to cover the prepared card and a separate RomWBW
build. The package had to boot both versions of CP/M, preserve an existing
hard disk when restaged and replace a regenerated system disk. The ROM
had to boot both CP/M slices on the physical board. The first host model
missed the bank register mirrors, so it allowed an RTC write that stopped
the physical boot. The [startup investigation](#physical-romwbw-startup-2026-12-21)
records how the failure was reproduced and fixed.

#### Retiring redundant DMA services

The [512-byte disk trials](#romwbw-hdsk-geometry-2026-12-21) showed
comparable throughput for HDSK and block DMA. The experimental ROM
also booted both CP/M systems on the board. Together these results
justified replacing three dedicated HBIOS drivers and removing the
duplicate mailbox services.

| Service | Decision |
| --- | --- |
| Hard disks | Use FDh for transfers and disk parameters. The monitor maps `HD0.IMG` to slot B (HDSK unit 0), leaving A for the boot floppy. The 88-DISK controller keeps its own ports. |
| CPU, clocks and interrupts | Use FEh for CPU speed, session clocks, elapsed time and interrupt requests. Keep the physical RTC, NVRAM, read-only tick counter and GPIO on ports 05h–06h. |
| Native guests | Add FEh calls for discovery, ACIA1 attachments, filename searches, command-tail relocation, timers, the stopwatch and idle. |
| Services without a SIMH equivalent | Drop system information, UART baud, image metadata and SPI calls. The monitor controls UARTs and image mounts. |
| Shared mailbox | Keep BDOS (50h), direct FatFs (30h–41h), `SYS_GET_ARGS` (13h) and `SET_MB` (1Ah) on port 07h. Unknown and retired opcodes leave the mailbox untouched. |

Native launchers still pass packed arguments. The calling conventions
for [`z8c_sys_args` and `z8c_arg_next`](../../../../reference/guest-assembly.md#native-arguments)
are unchanged.

RomWBW commit `cec2571` replaced the drivers from `c58179c` in both
`RCZ80_z80ctrl_ram` and `RCZ80_z80ctrl`. SSER polls one console,
SIMRTC supplies the session clock and HDSK advertises two disks of
fixed capacity. HBIOS starts IM 1 interrupts every 20 ms and uses FEh
for relative CPU speed changes. Both packaged CP/NET clients retain
the common BDOS mailbox.

Review found that four HBIOS timer handlers needed their standard tick
and seconds counters restored. RomWBW commit `0cc665f` restores those
handlers and checks the actual frequency after an FEh speed request,
restoring the previous speed when the requested speed is unavailable.
The AVR rejects 512-byte block images at the floppy controller and
incompatible geometry in the two HDSK slots before loading RomWBW.
The guest FDh reset helper sends 32 reset bytes to recover from a
partial request. The read-only UART routing selector at 15h lets the
ACIA test detect file redirection before sending a loopback byte.

The [RomWBW port guide](../../../romwbw-port.md#hbios-drivers-and-avr-services)
describes the drivers. The [retired DMA commands](../../../../reference/dma-and-byte-io.md#retired-dma-commands)
and [guest assembly reference](../../../../reference/guest-assembly.md#simh-pseudo-device)
cover the changes for native programs.

#### URL.COM through an ESP8266 on UART1

**Deferred by request.** These notes preserve the proposed transport,
safety checks and test cases. No ESP8266 driver or download test was
included. The version check prevents the reference client from starting
a download.

The ESP8266 board is available for testing. Confirm its firmware, baud
rate and [secondary serial routing](../../../../reference/classic-jumpers.md#j6-power-serial-and-reset-links-on-rev-5-and-rev-6).
Use physical [UART1](../../../../../firmware/lib/avr/avr_uart.h) for the module
while the emulated ACIA1 endpoints serve FAT files. Keep UART0 available
for the console and **Ctrl+]**.

- Enable URL access only for a configured ESP8266. Check ownership
  before sending any probes. Keep other UART1 routes and baud changes
  from interfering during a fetch. Restore the previous serial settings
  on completion or abort. With URL access disabled, send nothing to UART1.
- Check the installed firmware before choosing the transport. For
  ESP-AT, test [passive socket reads](https://docs.espressif.com/projects/esp-at/en/release-v2.2.0.0_esp8266/AT_Command_Set/TCP-IP_AT_Commands.html)
  so the AVR can request bounded chunks as the Z80 consumes data. Test
  HTTP first. Verify certificate and hostname checks before enabling
  HTTPS. Keep Wi-Fi credentials outside guest commands and logs.
- Match the FEh protocol using `URL.COM` 1.00, which checks for
  interface version 004 or later. Test discovery with and without the
  module. Prefer a version reply that lets the utility decline a download
  before opening its destination when URL access is disabled. Verify that
  the other clients still work. Stream the response body without HTTP
  framing or modem replies. Return 1 then a byte for each available byte,
  including literal zero, and 0 at EOF. Bound URL length and timeouts.
  Reject malformed input before sending a request. Consume the whole
  command and return an empty stream if the module is unavailable.
- Use a mock UART and a controlled server with empty and binary
  responses larger than the AVR receive queue. Compare the downloaded
  CP/M file with the SIMH result. Test slow reads, disconnects, failure
  after partial data and cancellation. Report incomplete transfers on
  the console since the flag alone cannot distinguish failure from EOF.
  Repeat `R.COM` and `W.COM` with the ESP8266 connected and disconnected.

#### Original FEh command matrix

Use the [Open SIMH command and tape handlers](https://github.com/open-simh/simh/blob/master/AltairZ80/altairz80_sio.c)
as the reference. Each row starts with an OUT of the command to FEh.
All subsequent bytes in the table also use FEh.

The table retains the planned wire transactions, including the banking
and URL commands. In the shipped firmware, 0Bh, 0Dh and 12h return zero,
0Ch consumes its argument, 13h and 14h leave the CPU unchanged and 1Eh
consumes the URL and returns an empty stream. An attach reply is one
byte, zero on success. The reader returns 1Ah on its first read past
EOF and zero thereafter. The CPU rate is latched in kHz, low byte first,
and a zero request selects maximum speed. See the
[byte I/O reference](../../../../reference/dma-and-byte-io.md#simh-pseudo-device-feh)
for the hardware bank layout and interrupt delivery.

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

## Measurements

### Final linked sizes and board timings

The stock builds used AVR-GCC 7.3.0. Deltas compare each build with the
preceding row. The last row includes the [Phase 6 changes](#retiring-redundant-dma-services)
and review fixes on top of a clean `b4b1c53`.

| Stock Rev 6 build | Flash (B) | Static SRAM (B) | Flash delta (B) | SRAM delta (B) |
| --- | ---: | ---: | ---: | ---: |
| Original (`484ef70`) | 84,030 | 3,835 | — | — |
| Both SIMH ports enabled (`b4b1c53`) | 89,780 | 4,699 | +5,750 | +864 |
| After DMA removal | 88,254 | 4,662 | −1,526 | −37 |
| After review fixes | 88,556 | 4,662 | +302 | 0 |

#### Feature costs before DMA removal

These five builds used the same source tree based on `97f33d9` and varied
only the feature flags. Deltas use the first row as the baseline.
Rebuilding that configuration gave 83,870 bytes of flash, up from 83,858
in the earlier trial. AltairZ80 support added 782 bytes of flash and
9 bytes of static SRAM to the build with FEh and RomWBW HDSK.

| FEh | FDh | AltairZ80 8 MiB | Flash (B) | Static SRAM (B) |
| --- | --- | --- | ---: | ---: |
| Off | Off | — | 83,870 | 3,838 |
| Off | On | On | 85,274 (+1,404) | 4,368 (+530) |
| On | Off | — | 88,406 (+4,536) | 4,169 (+331) |
| On | On | Off | 88,998 (+5,128) | 4,690 (+852) |
| On | On | On | 89,780 (+5,910) | 4,699 (+861) |

#### Board timings before DMA removal

The run used a 20 MHz AVR, 10 MHz Z80 and test card `E94E-A264`.
Each direct disk test transferred 64 KiB. Times are in milliseconds.
The sequential DMA write was one of several slow samples. See the
[repeated comparison](#romwbw-hdsk-geometry-2026-12-21) for medians
and ranges before the final size reductions.

| Operation | DMA 512 | RomWBW HDSK 512 |
| --- | ---: | ---: |
| Sequential read | 243 | 236 |
| Sequential write | 1,359 | 496 |
| Nonsequential read | 244 | 244 |
| Nonsequential write | 527 | 530 |

### Reading the trial results

The following dated records describe each build **at the time of the
test**. In particular, “stock” initially meant that FEh and FDh were
disabled. File paths under `scratch/` identify local evidence. Hashes,
results and important failures are recorded here so the logs are optional.
Board state at the end of a trial refers only to that trial.

### Phase 1 — File transfers and CPU speed

#### First implementation on 484ef70

Starting revision `484ef70`, clean working tree, AVR-GCC 7.3.0, Rev 6 at
20 MHz. The compile-time flag defaults to zero. The native integration
runner enables the feature so regular guest tests also exercise the new
firmware configuration.

| Rev 6 build | Flash | Static SRAM | Flash delta | SRAM delta |
| --- | ---: | ---: | ---: | ---: |
| Baseline | 84,030 | 3,835 | — | — |
| `FEAT_SIMH=0` | 84,030 | 3,835 | +0 | +0 |
| `FEAT_SIMH=1` | 86,354 | 4,048 | +2,324 | +213 |

The pattern and directory cursor stay in static storage. The deferred
attach uses a 128-byte stack path and opens the file directly in the
existing ACIA endpoint. The linked AVR prologue reserves 129 bytes of
locals for the callback (plus saved registers and nested calls). See the
board timings below. A peak stack watermark still needs measurement.

- `pio run -e host -t check` passes, including `io-simh`, `acia-simh` and
  `simh`. The mocks cover UART refusals, mixed routes, EOF padding and
  rewind, file replacement, failed bus acquisition, failed open, short
  write, close retry, release on exit, and preservation at debug stops.
  The AVR header checks were skipped because Clang is absent.
- `pio run -e host -t integration` passes. `integration-all` with the
  locally staged `guest/build/sd-card` also passes, including RomWBW
  CP/M 2.2, CP/M 3 and both CP/NET share tests.
- A disposable host FAT image used the local `cpm2.dsk` backup (SHA-256
  `717927fdc2701b574199b7858325880125587b73beba58ddaa828ac098417bf6`),
  with READ 2.25 and WRITE 1.17. The host ran the original clients from
  that disk. The [reference disk and newer clients](#cpm-22-reference-results) were
  also verified on Rev 6.
- The host booted from `/SIMH` with the default UART1 route intact and
  refused READ until ACIA1 was detached. From CP/M, READ and WRITE
  round-tripped all 256 byte values in binary mode and 127-, 128- and
  129-byte text files. Binary exports padded to 128, 128 and 256 bytes
  with 1Ah. An empty input had no CP/M directory entry. The source
  `/HELLO.TXT` replaced a longer `/OUT/HELLO.TXT`. The two wildcard
  matches in `/SRC` survived intervening attaches. HDIR listed both
  matches and returned no matches for `SRC/*.BIN`. `RSETSIMH` worked,
  a missing file recovered, and a write to the mounted boot image was
  denied. A warm boot and a subsequent cold boot succeeded. After
  unmounting, mtools compared every exported file to its expected bytes.
- The disk's `CPU 2`, `CPU 4`, `CPU M` and `CPU Z` reported 2000, 4000,
  10000 and 10000 kHz. Exiting restored the monitor's divisor of 4.
  Mocks confirm the requested dividers and the deferred PWM restart.
- Errors after attach are reported on the console. A read error ends the
  tape stream. A short write logs once, discards further punch bytes and
  keeps the device ready so WRITE can detach. Failed closes retain the
  live handle for retry. Directory enumeration and UART protection do
  not depend on CP/M's boot location.

#### Rev 6 validation (2026-12-20)

Used the prepared test card `E94E-A264`, CPU/RAM/RTC board, 20 MHz AVR
and UART0 at 115200 baud. The survey reported 512 KiB banked RAM,
all-I/O wait coverage and no external device detected at FEh. The stock
and `FEAT_SIMH=1` images were both uploaded and verified by avrdude. Both
full [hardware smoke tests](../../../hardware-validation.md#smoke-test)
passed with cleanup, in 151.735 s and 156.407 s including upload.

The verified feature image SHA-256 is
`212310be74a7dbfdab9f417afa0768f411e7e31833cf5801f28784a1747eaeca`.
Downloaded `cpm2.zip` from Peter Schorn's archive and checked the
extracted system disk against the reference SHA-256 above. Uploaded a
disposable copy to `/SIMHTST/CPMTEST.DSK`. READ 2.26 and WRITE 1.18
reported SIMH Interface V003.

- Plain boot and a refused READ or WRITE preserved both UART1 routes.
  With just input detached, READ succeeded and WRITE was refused.
  ZMODEM confirmed that the preexisting 1024-byte output was intact.
- With both routes detached, the utilities transferred all 256 byte
  values in binary mode, 127-, 128- and 129-byte text files, and a
  130-record binary file. The binary copies of the text files were
  padded with 1Ah to 128, 128 and 256 bytes. An empty input created no
  CP/M file. Two wildcard matches transferred, HDIR returned both
  paths and reported `No file` for an empty match. RSETSIMH and recovery
  from a missing file worked. WRITE refused the mounted boot image.
- The CP/M `SHPRB.COM` probe checked relocated command tails (including
  the length high bit), attach status, ACIA1 control reset, rewind,
  EOF (first 1Ah then zero, status 03h then 02h) and restoration of 0080h
  by the interface reset. It printed `SIMH PROBE PASS`.
- The utilities repeated the transfer after a warm boot. After unmount
  and a board restart, the CP/M copy could still be exported. ZMODEM
  returned 20 files, including original inputs, binary and text exports
  and the unchanged refused output. Every file matched byte for byte.
- `CPU 2`, `CPU 4`, `CPU M` and `CPU Z` reported 2000, 4000, 10000 and
  10000 kHz. A CP/M probe (`SHLOOP.COM`) ran four 65,536-iteration
  CPU-only loops. The complete command times at 2, 4 and 10 MHz were
  3.8524, 1.9785 and 0.8462 s, consistent with the requested rates.
  Exiting restored the monitor divisor of 4. The clock pin waveform
  was not measured directly.
- The test harness initially stopped at its assertion that `clkdiv 4`
  should be silent. Its expected reply was corrected. Reopening the
  USB adapter reset the board, so the resumed test detached ACIA1 again
  before booting. The final run passed the clock and readback checks.
  ACIATEST, a fresh CP/M 2.2 boot and RomWBW boots on slices 0 and 3
  passed after the transfer test. The disconnected UART1 loopback was
  skipped.

The 130-record file (16,640 bytes) imported in 4.8948 s (3,400 B/s) and
exported in 4.3213 s (3,851 B/s) at 10 MHz, including command completion
and close. The stock build lacks the pseudo-device. The smoke test's
existing sequential record workloads provide a regression comparison.

| 130-record operation | Stock (s) | SIMH enabled (s) |
| --- | ---: | ---: |
| Standalone sequential read | 0.186 | 0.186 |
| Standalone PIP copy | 0.517 | 0.515 |
| Standalone alternating copy | 1.224 | 1.161 |
| Slice 0 K to A (first / repeat) | 2.748 / 2.749 | 2.735 / 2.753 |
| Slice 0 A to K (first / repeat) | 2.292 / 2.339 | 2.341 / 3.136 |
| Slice 3 K to A (first / repeat) | 1.957 / 1.975 | 1.960 / 1.978 |
| Slice 3 A to K (first / repeat) | 1.201 / 1.202 | 1.180 / 1.186 |

The repeated slice 0 export was slower in the enabled run. The other
copy times are close. Only one full run per configuration was collected.
Full-card short writes and failed closes were simulated in host mocks.
Physical media exhaustion, a stack watermark and a direct clock-pin
measurement remain open.

The runner logs, reference disk, probe source and received file hashes
are under `scratch/simh-pseudo-device/board/`. The stock and enabled
smoke reports are in `state/E94E-A264/runs/20261220-230726-439455569/`
and `state/E94E-A264/runs/20261220-231443-020882161/`, respectively.
The workload report and UART logs are in `simh-20261220-232344/`.
All scratch files on the card were removed. The SIMH-enabled firmware
remained installed after that run, with UART1 routing and the 10 MHz monitor clock
restored. See the [transfer walkthrough](../../../../guides/altairz80-disk-images.md#copy-files-between-cpm-and-the-sd-card).

#### Automated smoke regression (2026-12-21)

The normal Rev 6 smoke runner now runs `simh_pseudo` before RomWBW when
FEh is enabled. It copies the prepared `CPMTEST.DSK` to a disposable
image, generates the transfer and probe inputs with monitor commands,
checks both UART routes, runs the file and frequency workloads, compares
returned file bytes and restores the monitor state. Existing prepared
cards need no new guest files. Stock firmware records the step as
skipped. See [SIMH pseudo-device hardware checks](../../../hardware-validation.md#simh-pseudo-device).

`pio run -e host -t check` passed, including 59 board-runner unit tests.
`pio run -e host -t integration` also passed. The normal
`board-rehearse` target passed with the original reference
CP/M disk and READ 2.26 / WRITE 1.18, checking 24 files. The report is
under `scratch/simh-pseudo-device/board-integrated-state/rehearsal/runs/`.
Two consecutive runs using the prepared card's older READ 2.25 and
WRITE 1.17 disk also passed, with 24 matching files per run. Their
reports are under `scratch/simh-pseudo-device/board-integrated-repeat/`.
The first two integrated board attempts stopped during card
identification while minicom held the serial port. No test writes had
started. The runner was restarted after the port became free.

The integrated Rev 6 run passed every check and cleanup in 226.415 s
using the prepared card (READ 2.25 and WRITE 1.17). The new step took
94.464 s, including staging, 24 byte comparisons and cleanup. The
130-record import and export took 5.0023 and 4.3214 s (3,326 and
3,851 B/s). CPU loop times were 3.8728, 1.9936 and 0.8580 s at 2, 4 and
10 MHz. RomWBW and the rest of the smoke suite passed afterwards.
The report is in `scratch/simh-pseudo-device/board/state/E94E-A264/runs/20261221-000237-179358151/`.
The earlier integrated-run serial failures were external contention.
No firmware change was required. The feature-enabled firmware remained
installed after that run and the test card was clean.

#### Startup ACIA routing (2026-12-21)

The startup policy changed for every firmware configuration. ACIA0
connects to UART0 and ACIA1–3 start detached. In this build, `SYS_INFO`
reported `01h` when the ACIA quadrant was enabled. The monitor
can connect ACIA1 to UART1 explicitly with `attach 1 rw uart1`. A plain
boot now supports READ and WRITE on the enabled pseudo-device without a
preceding detach. The smoke suite tests this route first, then connects
UART1 to test refusals and mixed routes. ACIATEST temporarily connects
UART1 to test the serial pair and the runner detaches it afterwards.
RomWBW's ordinary boot scenarios now discover ACIA0 alone and its
explicit auxiliary and multi-port scenarios still exercise UART1.

The baseline immediately before this routing change was the linked
firmware in the earlier table. Rebuilding with the same flags gives

| Rev 6 build | Flash | Static SRAM | Flash delta | SRAM delta |
| --- | ---: | ---: | ---: | ---: |
| Stock | 84,026 | 3,835 | -4 | +0 |
| `FEAT_SIMH=1` | 86,348 | 4,048 | -6 | +0 |

Host unit checks and packaged `integration-all` passed. The guest
assembly comments were updated and all 13 binaries still match
SjASMPlus. The reference disk `board-rehearse` run passed with READ
2.26 / WRITE 1.18, including 25 byte-for-byte comparisons and the
first READ/WRITE transfer from the detached startup state. Its report
is in `scratch/acia1-default/rehearsal-state/rehearsal/runs/`. Prior
Rev 6 results above used the earlier UART1 startup policy.

Uploaded and verified the revised `FEAT_SIMH=1` image (SHA-256
`d419e5ecff9bf613624e8105dcf1a19c7e6d7d03fcb1883fb353bbf2a8d8a8f4`).
The normal Rev 6 suite passed in 250.498 s including upload. Its startup
survey and attachment listing showed ACIA1 detached. READ and WRITE
worked from that state without a preceding attachment command, the 25
file comparisons passed, and RomWBW booted with ACIA0 alone. All other
smoke checks and cleanup passed. The report is in
`scratch/simh-pseudo-device/board/state/E94E-A264/runs/20261221-001206-133708361/report.json`.
The updated SIMH-enabled firmware remained installed with ACIA1 detached
and all test files removed.

#### Flash size reduction (2026-12-21)

The monitor and SIMH now share endpoint replacement and close logic,
with FatFs open flags selecting append or truncation. The monitor checks
the candidate before releasing a live attachment. SIMH detaches first
and opens directly into the endpoint's file object, keeping temporary
file storage off the guest attach stack. Command-tail normalization
keeps the original name at a fixed offset for wildcard replies. The
parser and clock division use 16-bit arguments, rejecting nonzero upper
bytes in relocated addresses.

Deltas use the builds immediately after the startup routing change,
with the same AVR-GCC 7.3.0 toolchain and Rev 6 flags.

| Rev 6 build | Flash | Static SRAM | Flash delta | SRAM delta |
| --- | ---: | ---: | ---: | ---: |
| Stock | 83,962 | 3,835 | -64 | +0 |
| `FEAT_SIMH=1` | 85,922 | 4,045 | -426 | -3 |

The feature now costs 1,960 bytes of flash and 210 bytes of static SRAM
over the stock build. The linked attach callback reserves 128 bytes of
locals, and the shared replacement routine reserves no local file
object. Peak stack use still needs a physical watermark measurement.

Host checks and packaged `integration-all` passed. New parser cases
cover absolute and backslash wildcard prefixes, root searches, invalid
upper address bytes, a tail ending at FFFFh and extreme clock requests.
The AVR header checks were skipped because Clang is unavailable.
The reference disk rehearsal passed, including cleanup and 25 file
comparisons, in 49.883 s.

Uploaded and verified the optimized enabled image (SHA-256
`60e063e725fb67b989209a3cdd4c9b9f5f291b34eacb278d2bb9e94498d41d14`).
The prepared card's READ 2.25 and WRITE 1.17 passed all 25 comparisons.
The complete Rev 6 smoke suite passed in 254.111 s including upload and
cleanup. The 130-record import and export took 5.0237 and 4.3533 s
(3,312 and 3,822 B/s), compared with 5.0126 and 4.3145 s before the
reduction. CPU loop times agreed within 0.0002 s. The first RomWBW copies
were slower in this run (2.216–3.524 s), while repeated copies were within
2.3% of the earlier repeated copies. The cause of the first-copy timing
variation has yet to be established.

Build and host logs are in `scratch/simh-flash/`. The physical report is
`scratch/simh-pseudo-device/board/state/E94E-A264/runs/20261221-002640-750200032/report.json`.
This run left the optimized image installed and the card clean.

#### ACIA and UART size reduction (2026-12-21)

Use a flat table of eight ACIA endpoints and a directly indexed
attachment byte for each of the four units. The file conflict scan steps
over input endpoints when checking a reader, and checks both directions
for a writer. UART queue operations select either of the two fixed
queues directly, avoiding stride multiplication on status polling.
The SIMH tape ownership and punch failure flags share a byte, and the
reader state identifies pending and exhausted tape input with a common
flag. Both tape and ordinary routes share the data and status paths.
The parser also reuses its argument word for the CPU frequency reply.

Deltas use the preceding builds with the same toolchain and flags.

| Rev 6 build | Flash | Static SRAM | Flash delta | SRAM delta |
| --- | ---: | ---: | ---: | ---: |
| Stock | 83,858 | 3,838 | -104 | +3 |
| `FEAT_SIMH=1` | 85,646 | 4,045 | -276 | +0 |

The enabled build costs 1,788 bytes of flash and 207 bytes of static
SRAM over stock. The changes preserve all four ACIA pairs and eight
independent file attachments. Host checks, including both MCU UART
mocks, and packaged `integration-all` passed. The ACIA mock now checks
file conflicts in both directions of the highest unit. AVR header
checks were skipped because Clang is unavailable. The reference disk
rehearsal passed in 49.459 s with 25 file comparisons and cleanup.

Uploaded and verified the enabled image (SHA-256
`bf51259d0e7b1d3621db9acd36a63deaa9ab32619cf9ecbe5bb86e9715e76363`).
The full Rev 6 smoke test passed in 251.994 s including upload and
cleanup. All 25 SIMH file comparisons passed with READ 2.25 and WRITE
1.17. The 130-record import and export took 5.0603 and 4.3064 s
(3,288 and 3,864 B/s), within 1.1% of the preceding image. Repeated
RomWBW copy times agreed within 1.5%. The first slice 0 copies remained
slower than the earlier startup-routing run, while the first slice 3
copies returned to their earlier times. ACIATEST passed its file and
control checks and skipped UART1 loopback with the UART disconnected.

Build and host logs are in `scratch/acia-general/`. The board report is
`scratch/simh-pseudo-device/board/state/E94E-A264/runs/20261221-004822-946358127/report.json`.
Cleanup passed and left the optimized firmware installed.

#### Parser and path cleanup (2026-12-21)

Normalize separators, reject invalid and parent path components, and
locate the final component in one pass over the command tail. The
wildcard prefix length also indicates whether a directory search is
active. Close the directory when the first search fails. Parameter
handling shifts two little-endian bytes into the existing argument
word, checks the upper bytes of a relocated address and uses named
commands for unsupported setters that must consume parameters.

Deltas use the preceding linked AVR-GCC 7.3.0 Rev 6 builds.

| Rev 6 build | Flash | Static SRAM | Flash delta | SRAM delta |
| --- | ---: | ---: | ---: | ---: |
| Stock | 83,858 | 3,838 | +0 | +0 |
| `FEAT_SIMH=1` | 85,570 | 4,044 | -76 | -1 |

The feature costs 1,712 bytes of flash and 206 bytes of static SRAM
over stock. The comparison of 50,000 generated paths matched the
previous parser's attach results and normalized filenames in both the
scratch and applied builds.
Normal host checks passed, including new cases for failed first and
next searches, restarting a listing, parent components, trailing
separators and embedded NUL bytes. AVR header checks were skipped
because Clang is unavailable. Packaged integration passed, as did the
reference disk rehearsal with cleanup in 49.967 s.

Uploaded and verified the enabled image (SHA-256
`7c0a2548f73b519a4055e96e218585c700bfeb2938a3b3eb7edb78cb92518b12`).
The complete physical smoke test passed in 253.759 s with cleanup,
including all 25 SIMH file comparisons. READ 2.25 and WRITE 1.17
imported and exported the 130-record file in 5.0645 and 4.3241 s
(3,286 and 3,848 B/s), within 0.5% of the preceding build. CPU loop and
MD0 copy times were also close. RomWBW slice 0 copies returned to their
earlier timings, while the first and repeated slice 3 copies were
slower. A targeted repeat of both slices reproduced the slower slice 3
times (2.72–2.73 s K to A and 2.21–2.27 s A to K). The preceding image
was then reinstalled on the same card and also showed slower slice 3
copies (2.70 s K to A and 2.36–2.38 s A to K, with one repeated K to A
copy taking 2.01 s). All readbacks matched. These measurements show
variation across runs of both images, with no established cause.

The first targeted attempt started in the root directory and failed the
runner's guest-return directory assertion, then cleaned up successfully.
The scratch runner was corrected to enter `/TESTS`. The corrected
targeted run with the cleaned-up image and the comparison with the
preceding image both passed, including four binary readbacks each.
Reinstalled and verified the cleaned-up image and confirmed the test
card, detached ACIA1, unmounted disks and absent shares.

Build and host logs are in `scratch/simh-cleanup-applied/`. The smoke
report is
`scratch/simh-pseudo-device/board/state/E94E-A264/runs/20261221-005935-691049769/report.json`.
The targeted comparison reports are in the runs
`20261221-010611-074065809` and `20261221-010820-826877120` under the
same state directory.

### Phase 2 — Clocks, interrupts and the first disk implementation

This build included the experimental C000h mapper. The 256-byte stack
buffer mentioned here disappeared with that mapper.

#### Expanded implementation (2026-12-21)

The linked results with local changes on `97f33d9` use the same Rev 6 toolchain and
configuration. Static SRAM excludes the stack and heap.

| Feature flags | Flash | Static SRAM | Flash delta vs stock | SRAM delta vs stock |
| --- | ---: | ---: | ---: | ---: |
| Stock | 83,858 | 3,838 | +0 | +0 |
| `FEAT_SIMH=1` | 89,194 | 4,174 | +5,336 | +336 |
| `FEAT_SIMH_HDSK=1` | 84,880 | 3,975 | +1,022 | +137 |
| Both | 90,192 | 4,311 | +6,334 | +473 |

The stock firmware hex is byte-identical to the baseline.
Compared with the earlier FEh-only build (85,570 flash, 4,044 static
SRAM), the expanded FEh implementation adds 3,624 bytes of flash and
130 bytes of SRAM. Enabling HDSK as well adds 998 bytes of flash and
137 bytes of SRAM because some code is shared. Bank switching uses a
256-byte temporary buffer on the AVR stack. Peak stack measurement is
still open.

- The host unit suite passes for elapsed-time, RTC, ten-bank C000h and
  fifteen-bank 8000h mappings, interrupt priority and wraparound, and
  HDSK status and reset handling. Rev 6 also builds with common RAM at
  8000h and with banking and RTC disabled. `integration-all` passes with the
  locally staged SD card. The normal board workload rehearses successfully
  on a disposable FAT image in 61.944 s, including clock, common-memory
  bank switching, IM 1/IM 2 interrupts, and a 4,224-byte HDSK round trip.
- The original `cpm3.zip` from Peter Schorn configures `COMMON=C000h`.
  The unmodified `cpm3.dsk` boots LDRBIOS3 1.07 and BIOS3 1.27 in the
  host model with 57K TPA. DIR, DATE and PIP to I: and back work. The
  two exported copies of PIP.COM are byte-identical (8,704 bytes). The
  reference `cpm3.dsk` SHA-256 is
  `92e8b4b87517f5289d9c309e9f85c23f2b3077597418353795fb6e95ea946493`.
  On Rev 6, the same original image booted in 33.992 s and displayed
  the directory in 138.234 s. DATE read the RTC (21 December 2026),
  PIP copied RSETSIMH.COM to the generated I: hard disk and back with
  verification in 13.544 s and 14.301 s. The exported 128-byte copies
  matched over ZMODEM, and the disposable images were removed. This
  confirms functional C000h banking, with substantial latency from
  transferring the middle window for each switch.
- CP/M 2.2 TIMER S/P/Q run with the original utilities. SPEED 1.10 with
  one iteration reports 5,000 ms at 2 MHz and 2,500 ms at 4 MHz in the
  host model. The default 100 iterations wrap the unsigned 16-bit
  millisecond stopwatch at these rates.
- The original CP/M 2.2 BIOS 1.27 recognizes the standard raw 8 MiB
  HDSK image. The directory starts at 6000h and spans 32 KiB. The
  guest copies R.COM to I: and back, then WRITE exports matching data.
  HDSK0–6 use image slots 1–7. Reads stage data on the last address OUT.
  Writes stage on OUT and commit on status IN, including reporting
  failed seeks and short transfers. A parser reset cancels a pending
  write. The FDh controller supports the default raw geometry.
- The hardware IRQ interface asserts /INT and drives FFh for periodic
  requests or the supplied vector for software requests. Guest code
  must install a vector or trampoline to the requested timer handler.
  Stock MP/M II XIOS compatibility remains unverified.
- The first expanded image (90,074 flash and 4,312 static SRAM) passed
  the full physical smoke suite in 296.850 s. All 28 SIMH readbacks
  matched. The HDSK copy contained 4,224 bytes. Import and export of
  130 records took 6.1284 s and 5.1444 s, compared with the earlier
  5.0645 s and 4.3241 s. To remove IRQ polling from the ordinary I/O
  path, the next image tracks when interrupt service is needed, and
  checks the high FDh/FEh write ports on the high-port dispatch path.
  Its normal SIMH workload passed with read and write timings of
  5.4288 s and 4.6401 s. The linked dispatcher saved 14 registers and
  allocated five local stack bytes on every I/O cycle. Moving SIMH
  controller and acknowledge handling out of the dispatcher eliminated
  its register-save prologue and local stack allocation. The final
  normal SIMH workload passed on the physical board in 155.613 s
  including upload, verification and cleanup. All 28 readbacks matched
  again. The 130-record read and write took 5.0984 s and 4.3451 s
  (3,264 and 3,830 B/s), within 0.7% of the committed FEh baseline.
  The verified final firmware hex SHA-256 is
  `6a152718dfff09aba674e29964f90bcca9f8ed73deaca0e4ffdb58945784e6fe`.

### Phase 3 — Comparing common memory layouts

Both trials still used FEh bank selection. The first matched the hardware
boundary, and the second removed support for the slower C000h layout.
The [direct BIOS implementation](#native-cpm-3-banking-2026-12-21) came
after the disk measurements.

#### Native 8000h common RAM test (2026-12-21)

Regenerated Peter Schorn's reference CP/M 3 disk with its supplied M80,
LINK and GENCPM tools on a disposable copy under the C000h host build.
The original loader reads the load addresses in CPM3.SYS, so it did not
need rebuilding. The trial changed two generation inputs.

- In `DEFSB.LIB`, change `expcom` from C000h to 8000h.
- In `GENCPMB.DAT`, set `COMBAS` to 80 and change memory segment sizes in
  `MEMSEG01` through `MEMSEG0F` from C0 to 80. Keep `NUMSEGS=07` and
  `MEMSEG00=00,80,00`.

Copy those inputs to `DEFS.LIB` and `GENCPM.DAT`, run `M80 =SCB/M`,
`M80 =BIOS3/M`, `LINK BNKBIOS3[OS]=BIOS3,SCB` and `GENCPM AUTO DISPLAY`.
Both assemblies report no fatal errors, and GENCPM confirms common base
80 and successful system generation. The banked BIOS relocates from
AD00h to 6D00h and banked BDOS from 7F00h to 3F00h. Resident BIOS ED00h
and resident BDOS E700h stay in place, with 57K TPA in both layouts.
The tested copy retains the matching modified `DEFSB.LIB` and
`GENCPMB.DAT`, with temporary generation files removed. Its SHA-256 is
`ca7d963fe52499498bada6d2b4f9b1e4d4cf02539d5a223f37328cdf0c8b92b1`.

The host runner built with `SIMH_COMMON_BASE=0x8000` passes a common-RAM
probe covering all 15 banks, the 7FFFh/8000h boundary, initial contents,
invalid selector 15 and return to bank zero. Both layouts boot and copy
128 bytes and the 130-record (16,640-byte) binary to I: and back. Each
returned binary matches the expected bytes. The table gives host wall-clock times.

| Workload | C000h (s) | 8000h (s) |
| --- | ---: | ---: |
| Boot | 1.427 | 1.059 |
| DIR | 2.134 | 0.414 |
| DATE | 0.243 | 0.139 |
| 130 records to I: (PIP with verification) | 1.813 | 1.114 |
| 130 records to A: (PIP with verification) | 2.341 | 1.654 |

Rev 6 with both features and `SIMH_COMMON_BASE=0x8000` links at 90,086
bytes of flash and 4,311 static SRAM, a change of -106 bytes flash and
+0 bytes SRAM from the final C000h build (90,192 and 4,311).

The physical 10 MHz Rev 6 passed the same 15-bank probe in 0.316 s,
including initial bank setup and the return to bank zero. The regenerated
guest booted with the expected load map and 57K TPA. Both tests timed the
same commands on the same board.

| Workload | C000h (s) | 8000h (s) |
| --- | ---: | ---: |
| Boot | 33.992 | 4.104 |
| DIR | 138.234 | 2.704 |
| DATE | 8.864 | 0.522 |
| RSETSIMH.COM to I: (PIP with verification) | 13.544 | 1.655 |
| Return to A: (PIP with verification) | 14.301 | 2.142 |

The 8000h build imported the 130-record binary in 5.071 s, copied it to
I: in 4.688 s and back to A: in 5.866 s, then exported it in 6.176 s.
Both the 128-byte program and the 16,640-byte binary matched the original
bytes after independent ZMODEM readback. The board test removed its
scratch directories and reinstalled and verified the previous C000h
firmware. The tested 8000h firmware hex SHA-256 is
`81d91b57c6aa8103c4fadaa2f0f97f837ac8725b223e90a75d2d2ca2a7c4d2e3`.
The regenerated disk remains available as a disposable test image in
`scratch/simh-8000/ready/CPM8000.DSK`.

#### Fixed 8000h mapper and disk builder (2026-12-21)

Removed the experimental C000h mapper, its copy routine and the
`SIMH_COMMON_BASE` option. The sole layout offers 15 private banks and
8000h–FFFFh common memory. The first selection of a private bank clears
it. Subsequent switches need only the mapper write and use no temporary
AVR buffer. Full session exit returns the hardware mapping to bank zero.

The [CP/M 3 disk builder](../../../host-integration.md#regenerate-the-packaged-cpm-3-disk)
uses the final host runner with copies of the CP/M 2.2 reference disk
in A: and the CP/M 3 reference disk in B:. The CP/M 2.2 READ and WRITE
clients exchange the BIOS and GENCPM configuration with the host, and
the tools on B: regenerate the CP/M 3 system. The builder verifies the
configuration files, load addresses, 57K TPA, and directory on a fresh
CP/M 3 boot before replacing the destination. Input archives and raw
disks generate byte-identical 1,113,536-byte images. An invalid input
leaves an existing output untouched. Four runs from the supplied
reference disks yielded SHA-256
`2ba33394f7dc5d4214c13517c8f041c1aca5d6970bf3bd019dad0582de8bd1d1`.

The starting linked Rev 6 build with both SIMH features was 90,192
bytes flash and 4,311 bytes static SRAM. The final fixed mapper links
at 89,934 bytes flash (-258) and 4,311 bytes static SRAM (+0). Compared
with the earlier conditional 8000h mapper, flash falls by 152 bytes.
Stock firmware remains 83,858 bytes flash and 3,838 bytes static SRAM,
with a byte-identical HEX. The final feature image SHA-256 is
`6fe4522035937684e38cffa7e02877428d1b5bd6b19aa3048bf61361f35db9a7`.

Host check, integration-all, board rehearsal, and the documentation
and edit scope checks pass. The normal bank probe now exercises all 15
banks and the interface reset. The final firmware was uploaded and
verified on Rev 6. The normal bank and interrupt probes passed, and a
script-generated CP/M 3 image booted in 4.081 s, listed the directory
in 2.691 s, and showed DATE in 0.518 s. PIP copied 130 records to I: in
4.607 s and back in 5.862 s with verification. The 128-byte program and
16,640-byte binary matched independent ZMODEM readbacks. Scratch media
was removed and the fixed mapper remained installed. The builder's
Windows execution was untested. The AVR header check was skipped because
Clang was unavailable.

### Phase 4 — DMA and HDSK on the same media

These measurements follow the experiments from the first unoptimized
128-byte writes through the final choice of two formats. The write-back
cache and configurable AltairZ80 sector sizes were removed. Numeric mount
options and the `romwbw` argument in the trial notes were superseded by
the [final mount defaults](#default-hdsk-geometry-2026-12-21).

#### Raw disk interface comparison (2026-12-21)

The original benchmark compared 512-byte DMA blocks with 128-byte
SIMH HDSK records on the same disposable 8 MiB raw media.
The guest exercised ten cases covering discovery, geometry, read/write
data, neighboring records, boundaries, write protection, missing and
incompatible media, and parser recovery. The runner checked persistence
after unmounting. The host mocks also exercised injected seek, transfer
and sync failures. A host rehearsal and byte-for-byte comparison of the
z80asm and SjASMPlus binaries passed.

The first hardware run passed all cases and returned to an empty mount
table with the temporary files removed. The board ran at 10 MHz with
the 89,934-byte fixed-mapper firmware described above. Each timed row
transfers 64 KiB. The nonsequential order permutes 512-byte groups within
that extent. The subsequent repeat uses a stronger last-record write
and attempts to alter the read-only image, then checks it independently.

Both hardware runs pass all ten cases, eight timed rows, read-only
readback and persistence checks at blocks 0, 127 and 16,383. Final run
times and throughput are below.

| Operation | DMA (ms) | HDSK (ms) | DMA (KiB/s) | HDSK (KiB/s) | DMA speedup |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Sequential read | 236 | 342 | 271.2 | 187.1 | 1.45× |
| Sequential write | 525 | 6,171 | 121.9 | 10.4 | 11.75× |
| Nonsequential read | 242 | 340 | 264.5 | 188.2 | 1.40× |
| Nonsequential write | 524 | 6,208 | 122.1 | 10.3 | 11.85× |

At this baseline, HDSK writes called `f_sync` for every 128-byte record,
while block DMA writes called `disk_sync` once per 512-byte block. HDSK
thus repeated both record dispatch and file synchronization work for
the same payload.
Both runs remove their scratch files and unmount their disks. The
final hardware report and UART transcript are under
`scratch/simh-pseudo-device/board/state/E94E-A264/runs/rawdisk-20261221-103426-629033179/`.
The host check, integration, guest build and assembler comparisons
pass. No firmware changes were needed for these tests. The real-world
CP/M performance comparison was deferred by request.

#### HDSK data synchronization (2026-12-21)

HDSK now commits the dirty data sector in the FatFs shared window and
waits for the card before returning success. This uses the same
data-only synchronization policy as aligned DMA writes. The normal
image sync and unmount still update directory metadata. Because the
HDSK write occupies part of a 512-byte sector, the data-window flush
is necessary before `disk_sync`. It keeps neighboring records intact
and leaves a failed write-back dirty for retry.

The file-backed FatFs test reads the physical sector after a partial
write, injects both window-write and card-sync failures, retries, and
checks that the modification time updates at close. The HDSK mock
checks that the status IN reports a data-sync failure. Host check,
integration and the direct benchmark rehearsal pass. The linked Rev 6
build with both SIMH features increases from 89,934 to 89,988 bytes
flash (+54) and remains at 4,311 bytes static SRAM (+0). The stock build
is byte-identical at 83,858 bytes flash and 3,838 bytes static SRAM.
The uploaded and verified image SHA-256 is
`be21db63153b1d55cdacd315bcb7fcc87d3915464abc7c668c7786abd1f620ae`.

The same 64 KiB transfers on Rev 6 at 10 MHz give the following results.

| Operation | DMA (ms) | HDSK (ms) | DMA (KiB/s) | HDSK (KiB/s) | HDSK speedup over baseline |
| --- | ---: | ---: | ---: | ---: | ---: |
| Sequential read | 237 | 341 | 270.0 | 187.7 | 1.00× |
| Sequential write | 537 | 2,514 | 119.2 | 25.5 | 2.45× |
| Nonsequential read | 242 | 339 | 264.5 | 188.8 | 1.00× |
| Nonsequential write | 524 | 2,528 | 122.1 | 25.3 | 2.46× |

The remaining write cost includes four sector write-backs and card
syncs for every 512 bytes through HDSK. All ten direct operation cases
pass, including the independent read-only and persistence checks.
The runner removes its scratch files and unmounts the disks. The
report and UART transcript are under
`scratch/simh-pseudo-device/board/state/E94E-A264/runs/rawdisk-20261221-103906-947165947/`.

#### HDSK write-back coalescing (2026-12-21)

Reuse the FatFs window to accumulate up to four accepted 128-byte
records before syncing the 512-byte sector. Flush on full coverage,
sector or drive changes, competing DMA or floppy transfers, reset,
normal monitor return, unmount and roughly 100 ms of write inactivity.
The timer callback counts down in interrupt context and the guest
execution loop performs the flush. The next valid data request reports
a background flush error, with the pending sector retained for retry.
Acknowledged partial sectors can be lost on power failure before flush.
The FDh packet format, DPB and status bytes remain the same.

The controller prioritizes transfer bytes and status over the DPB path,
checks FDh before FEh in the high-port dispatch, validates the image at
commit rather than repeating geometry checks at staging, and passes
the prepared FatFs file pointer through the transfer path. The HDSK
mock covers full-sector coalescing, same-sector reads, cancellation,
idle expiry, failed sync and retry, sector and drive changes,
DMA coherence, and failed close. The existing file-backed FatFs test
also verifies the data-window flush without rewriting directory
metadata. Both HDSK mock variants, the host check, integration and
direct benchmark rehearsal pass.

Starting from the data-only synchronization build, the enabled Rev 6
build increases from 89,988 to 90,356 bytes flash (+368) and from 4,311
to 4,317 bytes static SRAM (+6). The stock HEX stays byte-identical at
83,858 bytes flash and 3,838 bytes static SRAM. The FDh-only build with
RomWBW disabled also links. The enabled image was uploaded and verified
with SHA-256 `31ab1eeea9830e73ef9368523b092c11dcc93e6c6c9ef8e4005d912b1cc0dc65`.

The board ran the same 64 KiB direct transfers at 10 MHz.

| Operation | DMA (ms) | HDSK (ms) | DMA (KiB/s) | HDSK (KiB/s) | HDSK speedup over data-only sync |
| --- | ---: | ---: | ---: | ---: | ---: |
| Sequential read | 237 | 321 | 270.0 | 199.4 | 1.06× |
| Sequential write | 534 | 776 | 119.9 | 82.5 | 3.24× |
| Nonsequential read | 242 | 328 | 264.5 | 195.1 | 1.03× |
| Nonsequential write | 517 | 796 | 123.8 | 80.4 | 3.18× |

The nonsequential workload permutes 512-byte groups, so it still
benefits from coalescing records within each group. DMA throughput
remains close to the starting measurements. All ten direct operation
checks, persistence and read-only readback pass, and the runner removes
the scratch media. The hardware report is under
`scratch/simh-pseudo-device/board/state/E94E-A264/runs/rawdisk-20261221-105004-526970598/`.

#### Configurable HDSK physical sector size (2026-12-21)

The upstream controller and the AltairZ80 CP/M 3 BIOS negotiate the
physical size per drive in the final four bytes of the parameter reply
(`PSH`, `PHM`, and the little-endian size). The monitor now accepts an
optional decimal `128`, `256` or `512` argument when mounting an 8 MiB
raw HDSK image in B–H. The omitted argument retains 128-byte CP/M 2.2
compatibility. The logical DPB, capacity and track offsets stay fixed.
The physical sector counts per track are 32, 16 and 8 respectively.
512-byte HDSK writes use the aligned FatFs transfer and immediate card
sync, while 128- and 256-byte writes coalesce as before.

The guest benchmark now checks the selected parameter reply and
physical bounds, and transfers the same 64 KiB for each sector size.
It retains the cross-interface checks, write protection, staged reset
cancellation and the independent readback after unmounting. The
monitor dispatch mock and both HDSK mock variants pass, as do the
host integration, all three benchmark rehearsals and assembler
comparisons. A separate untimed host compatibility check boots the
generated 8000h-common CP/M 3 disk, copies a 128-byte program to the
archive's raw `i.dsk` at 128-byte geometry, reads it back at 512 and
writes it at 512 for a readback at 256. Both copies match the original.
The real-world CP/M performance workload is still deferred.

Starting from the write-back firmware, the linked Rev 6 build with
both SIMH features increases from 90,356 to 91,136 bytes flash (+780)
and from 4,317 to 4,710 bytes static SRAM (+393). This includes the
384-byte increase in the staged transfer buffer, eight per-slot shift
bytes and one controller shift byte. The stock HEX is byte-identical
at 83,858 bytes flash and 3,838 bytes static SRAM. The enabled firmware
uploaded and verified on the board has SHA-256
`ee2cccddb09f4b743c001501239d2aafb20e59b4c3b33ea16bf25101267a707d`.

Four Rev 6 runs at 10 MHz pass all ten functional cases, write-protection
readback, three persistent block checks and cleanup. The table gives
elapsed milliseconds followed by throughput in KiB/s for each 64 KiB
row. The DMA column is paired with the final 512-byte run.

| Operation | HDSK 128 | HDSK 256 | HDSK 512 | DMA 512 |
| --- | ---: | ---: | ---: | ---: |
| Sequential read | 326 / 196.3 | 284 / 225.4 | 237 / 270.0 | 236 / 271.2 |
| Sequential write | 781 / 81.9 | 747 / 85.7 | 513 / 124.8 | 536 / 119.4 |
| Nonsequential read | 333 / 192.2 | 292 / 219.2 | 243 / 263.4 | 241 / 265.6 |
| Nonsequential write | 801 / 79.9 | 755 / 84.8 | 533 / 120.1 | 516 / 124.0 |

The first 512-byte run had an unusually slow DMA sequential write
(1,410 ms). Its HDSK sequential write took 513 ms, as on the repeat.
The repeated DMA write took 536 ms, consistent with the 533 ms and
522 ms DMA writes in the 128- and 256-byte runs. With 512-byte HDSK
sectors the two interfaces give comparable throughput. The larger
transfer avoids both repeated FDh requests and the read-modify-write
operation on SD sectors.

The reports and UART logs are under
`scratch/simh-pseudo-device/board/state/E94E-A264/runs/`, in directories
`rawdisk-20261221-110035-774984210` (128),
`rawdisk-20261221-110112-488325350` (256),
`rawdisk-20261221-105957-866859981` (512 first run) and
`rawdisk-20261221-110159-299857655` (512 repeat). The untimed CP/M 3
compatibility check is in `scratch/hdsk-sector-size/cpm3-compat.log`.
FDh-only firmware also builds with RomWBW disabled. Host checks passed.
The AVR header check was skipped because Clang was unavailable.

#### RomWBW HDSK geometry (2026-12-21)

The RomWBW branch `z80ctrl-simh` starts from `master` at `2b893bc`.
The port adds the direct 78h memory manager and an SBC SIMH
configuration for 512 KiB RAM, the 10 MHz CPU and ACIA0 status/data
ports. It uses the existing SSER, SIMRTC and HDSK drivers. The HDSK
driver addresses 512-byte sectors with 256 sectors per track and 8192
tracks, and advertises two 1 GiB devices regardless of the mounted
images. The firmware's `mount B: HD0.IMG romwbw` selects that geometry
and uses the native block read/write routines, with bounds enforced
against the real file length.

The optional `FEAT_SIMH_HDSK_ALTAIR=0` removes the AltairZ80 parameter
reply, configurable sector sizes and partial-sector write cache. Raw
hard disk mounts in B–H then use RomWBW geometry without an option.
The default retains compatibility with 8 MiB AltairZ80 HDSK images.

| Rev 6 build | Flash | Static SRAM | Flash delta | SRAM delta |
| --- | ---: | ---: | ---: | ---: |
| Prior SIMH and HDSK | 91,136 | 4,710 | 0 | 0 |
| RomWBW and AltairZ80 HDSK | 91,692 | 4,710 | +556 | 0 |
| RomWBW HDSK only | 89,880 | 4,695 | -1,256 | -15 |

These builds use `FEAT_SIMH=1` and `FEAT_SIMH_HDSK=1` with the same
Rev 6 toolchain. AltairZ80 compatibility costs 1,812 bytes of flash
and 15 bytes of static SRAM. Stock Rev 6 remains at 83,858 and 3,838
bytes. Host checks include the two HDSK geometries together, the
RomWBW-only build, and the HDSK build without native block DMA.
Host integration passes. A disposable 49 MiB combo image boots both
CP/M 2.2 and banked CP/M 3 through stock HDSK, lists files, and copies
a file through CP/M 2.2. Logs and linked builds are in
`scratch/romwbw-simh/`.

The raw disk runner's `--romwbw` mode selects the stock RomWBW geometry
and runs the same 64 KiB operation benchmarks. Its ten functional
checks cover the parameter reply, bounds on small and 8 MiB images,
read-only media, cross-interface transfers and reset cancellation.
All four geometry modes pass host rehearsal. The guest binary also
matches when assembled with z80asm and SjASMPlus.

Three runs per firmware on Rev 6 at 10 MHz pass all ten cases,
independent persistent block readback, write protection and cleanup.
Each cell is the median elapsed time in milliseconds, with the
observed range in parentheses.

| Operation | DMA with AltairZ80 | HDSK with AltairZ80 | DMA RomWBW only | HDSK RomWBW only |
| --- | ---: | ---: | ---: | ---: |
| Sequential read | 236 (236–255) | 236 (235–236) | 236 (234–236) | 234 (233–234) |
| Sequential write | 533 (521–1415) | 513 (509–521) | 523 (496–523) | 522 (521–522) |
| Nonsequential read | 241 (241–242) | 243 (243–243) | 241 (240–242) | 241 (241–242) |
| Nonsequential write | 514 (513–519) | 530 (519–532) | 513 (504–527) | 516 (501–531) |

With compatibility compiled out, HDSK and DMA median elapsed times
differ by at most 3 ms. Removing AltairZ80 compatibility saves 1,812
bytes of flash, improves the two HDSK read medians by 2 ms, and gives
mixed write timings. One DMA sequential write with compatibility
enabled took 1,415 ms. The other two took 533 and 521 ms. The
real-world CP/M performance workload is deferred.

The six reports are under
`scratch/simh-pseudo-device/board/state/E94E-A264/runs/`, with run
directories `rawdisk-20261221-112508-330561599`,
`rawdisk-20261221-112546-425304359`, and
`rawdisk-20261221-112638-014671233` for the compatibility-enabled build,
and `rawdisk-20261221-112747-082541276`,
`rawdisk-20261221-112824-885126704`, and
`rawdisk-20261221-112900-892205276` for the RomWBW-only build. The
verified firmware HEX SHA-256 values are respectively
`a13266af6065147aabb424fa091ac6a98910704c80b07b8d37af20a3f5334308`
and `93b57db44016754e3cac224f2b8871b54ceb1140b5a054087ac941f6cc770657`.

In this experimental ROM, HDSK lacked capacity and device discovery.
The SIMH timer expected the simulator to start 50 Hz IM 1 interrupts
before boot. SSER supplied one polled console. The ROM lacked dynamic
serial configuration, RTC NVRAM and the DMA CP/NET requester.
The [packaged port](#retiring-redundant-dma-services) later added
timer startup and retained the native CP/NET requester.

#### Minimal AltairZ80 HDSK compatibility (2026-12-21)

The goal narrowed to standard 8 MiB, 128-byte AltairZ80 images
alongside the optimized RomWBW HDSK path. Trial builds of the previous
code compared immediate FatFs sync with read-modify-write through the
existing block routines. The latter preserved the fixed 19-byte DPB,
sector bounds, staged write cancellation and immediate error reporting,
and saved the most flash. The smallest trial linked at 90,522 bytes.

The implementation uses a single geometry flag per image. A 128-byte
read selects a record in the enclosing 512-byte block. On write, the
status IN saves the staged record in a 128-byte stack buffer, reads the
current block, replaces the record and syncs the result. Reading the
block on IN preserves intervening DMA writes to neighboring records.
The optional write-back timer, configurable larger AltairZ80 sectors
and the additional FatFs data-sync API have been removed. Both CP/M 2.2
and CP/M 3 use the standard geometry by default, or via
`mount B: I.DSK 128`. `mount B: HD0.IMG romwbw` selects the existing
512-byte geometry.

| Rev 6 build | Flash | Static SRAM | Flash delta | SRAM delta |
| --- | ---: | ---: | ---: | ---: |
| Previous SIMH and HDSK | 91,692 | 4,710 | 0 | 0 |
| Minimal AltairZ80 and RomWBW HDSK | 90,466 | 4,704 | -1,226 | -6 |
| RomWBW HDSK only | 89,898 | 4,695 | -1,794 | -15 |

Both SIMH features are enabled and the Rev 6 toolchain and flags match
the baseline. The standard AltairZ80 geometry costs 568 bytes of flash
and nine bytes of static SRAM. Its write path also uses a temporary
128-byte stack buffer. Stock Rev 6 remains at 83,858 bytes of flash
and 3,838 bytes of static SRAM.

The host regression suite covers immediate sync, adjacent record
preservation, an intervening DMA write, reset cancellation, short
transfers and read-only media, including HDSK without native DMA.
Host integration, both raw disk rehearsals, and both guest assemblers
pass. FDh-only AVR firmware also links with native RomWBW disabled.
The regenerated
8000h-common CP/M 3 system boots using a disposable 8 MiB image, copies
a 128-byte file to I:, remounts it using the explicit `128` option and
copies the file back with byte-exact readback. The stock RomWBW HDSK
driver also boots CP/M 2.2 and banked CP/M 3 from the combo image and
passes the file-copy check on the host. Build and test logs are
in `scratch/hdsk-minimal-final/`.

The uploaded firmware verified with SHA-256
`83e0fd8259c3c3d806913fac5d1df6ef636d661f3e2289a849310d88ace498b7`.
Both raw disk runs at 10 MHz pass all ten operation checks, persistent
block readback, read-only protection and cleanup. Each row times a
64 KiB transfer in milliseconds.

| Operation | DMA (AltairZ80 run) | HDSK 128 | DMA (RomWBW run) | HDSK RomWBW |
| --- | ---: | ---: | ---: | ---: |
| Sequential read | 236 | 916 | 254 | 234 |
| Sequential write | 534 | 3,139 | 1,445 | 513 |
| Nonsequential read | 241 | 886 | 241 | 241 |
| Nonsequential write | 527 | 3,167 | 528 | 518 |

The AltairZ80 path now reads or updates a full card block for each
128-byte request. The RomWBW HDSK times match the earlier 512-byte
measurements. The DMA sequential write in the RomWBW run includes a
similar outlier to the earlier measurements. Reports are in
`scratch/simh-pseudo-device/board/state/E94E-A264/runs/`, directories
`rawdisk-20261221-114153-848475736` and
`rawdisk-20261221-114238-432817379`. The full smoke suite passes in
250.845 seconds, including the 4,224-byte AltairZ80 HDSK round trip,
both native RomWBW disk slices, CP/NET and cleanup. Its report directory
is `20261221-114314-422112409`. That run left the minimal firmware installed
on the board.

### Phase 5 — Native banking, package contents and final defaults

#### Native CP/M 3 banking (2026-12-21)

Direct BIOS banking replaced the FEh banking implementation. Commands
0Bh, 0Dh and 12h now return zero, and 0Ch discards its selector byte
without changing hardware. The SIMH bank module, deferred bus callback,
initial bank clearing and special debugger restore hooks are removed.
The native hardware mapper remains available through port 78h.

The disk builder now retrieves `BIOS3.MAC` along with the banked
generation configuration from the reference CP/M 3 disk. It replaces
the SIMH banking checks and `selmem`/`selme1` routines with a direct
78h OUT, preserving the selected logical bank and flags. Common RAM
uses physical page 1, logical bank 0 is page 0, and banks 1–14 use
pages 2–15. The BIOS rejects selectors outside that range. The banked
system configuration and loader remain compatible with the 8000h
common layout. The regenerated disk retains the patched BIOS source
and the builder verifies it by re-exporting it after assembly.

| Rev 6 build | Flash | Static SRAM | Flash delta | SRAM delta |
| --- | ---: | ---: | ---: | ---: |
| Previous SIMH and HDSK | 90,466 | 4,704 | 0 | 0 |
| Native CP/M 3 banking | 89,924 | 4,699 | -542 | -5 |

Both SIMH features are enabled and the same Rev 6 toolchain and flags
are used. Stock Rev 6 remains at 83,858 bytes of flash and 3,838 bytes
of static SRAM. The host regression and integration checks pass, as
does the guest assembler comparison. The
native 15-bank probe writes distinct low-bank contents, verifies the
shared high window and restores bank zero. The rebuilt CP/M 3 disk
boots with 57K TPA, banked BIOS at 6D00h and banked BDOS at 3F00h.
The host boots the generated guest after the probe, copies a 130-record
file to I:, restarts with the same disk and retrieves a byte-exact copy.
The builder produces byte-identical output from the archive and raw
disk inputs.

The generated image is `guest/build/CPM3.DSK`, SHA-256
`a5a9a76ad0a537a3b68e7c8dfa2aa8571fce5cc317a6b9f3ec4fd08ccd436bc0`.
Its firmware was uploaded and verified with SHA-256
`0b82190d7a2fd67d72c43e34279d80328a42ab478abed376e575564fa6391bc5`.
Logs and the board report are in `scratch/simh-native-bank/`. On Rev 6
at 10 MHz, the 15-bank and IRQ probes pass, and the regenerated disk
boots in 3.770 seconds with a 2.326-second directory listing. `DATE`
works and HDSK round trips of 128 and 16,640 bytes match byte for byte.
The run removed its disposable files and left the new firmware installed.

#### Packaged CP/M 3 disk (2026-12-21)

The release's guest staging step now copies `guest/assets/CPM3.DSK`
into `sd_card/SIMH/CPM3.DSK`. The disk builder marks the BIOS banner
`BIOS3 Banked (z80ctrl banking)` and verifies it, the 57K TPA and the
regeneration files before replacing the asset. The packaged image has
SHA-256 `76c4cd38f112135a7c23e12fc2a468e6ff1f1f9d562826f47d8cb3c07a765740`.

The normal guest integration suite now boots a writable copy of the
packaged disk, checks the banking banner and load addresses, and
verifies a 256-byte file round trip through the SIMH file clients.
Both ordinary staging and staging into a fresh release directory
replace the disk after regenerating the asset. The extracted ZIP's
disk matches the asset byte for byte, and `integration-all` passes on
that ZIP. The user guide covers the supplied disk and its native
banking requirements, while the regeneration procedure is in the
[developer guide](../../../host-integration.md#regenerate-the-packaged-cpm-3-disk).
Logs and the tested ZIP are in `scratch/cpm3-package/`.

#### Stock Rev 6 firmware and disk images (2026-12-21)

At this stage, stock builds began enabling FEh and FDh. Earlier trials use
the stock configuration at the time of each measurement. The linked
Rev 6 baseline immediately before changing the defaults included all
local edits. Static SRAM excludes stack and heap.

| Build | Flash | Static SRAM | Flash delta | SRAM delta |
| --- | ---: | ---: | ---: | ---: |
| Previous defaults, FEh and FDh off | 83,858 | 3,838 | +0 | +0 |
| Stock, FEh and FDh on | 89,924 | 4,699 | +6,066 | +861 |

The stock HEX matches the previously installed image byte for byte.
Disabling both options reproduces the baseline HEX. Each option also
builds independently. The host unit tests and integration suites now use
the firmware defaults. The unit tests also cover disabled builds. Clang
was unavailable for the separate AVR header checks.

The extracted ZIP passed `integration-all`. Staging creates an empty
`SIMH/HD.DSK` filled with E5h and preserves an existing disk. On the host,
CP/M 3 copied a program to I: and CP/M 2.2 read its directory entry after
remounting. The normal package test checks an empty directory and a
byte-exact round trip through I:. On Rev 6 the packaged CP/M 3 disk
booted with the z80ctrl banking banner, and the bank and interrupt probes
and 128- and 16,640-byte copies passed using a disposable hard disk
created on the board. See `scratch/simh-default/` for logs and the ZIP.

#### Packaged CP/M 2.2 disks (2026-12-21)

The five disk images from Peter Schorn’s `cpm2.zip` (SHA-256
`8c9e085a818cb37c623e59d30fc5cac2e82d23412bca033d0ca4ac3e7d283d8e`)
are staged under `SIMH/` alongside `CPM3.DSK` and `HD.DSK`.
All five matched the archive byte for byte in the incremental build
and the fresh release ZIP. Only the original CP/M system, application
and 8 MiB hard disk images use supported formats. The interactive
host image grew to 128 MiB to fit the complete SD card.

The normal integration suite and `integration-all` on the extracted
package passed. CP/M 2.2 listed the hard disk on J: and returned 120
for 5! using `FAC.COM` on B:. CP/M 3 passed the file round trip on I:.
The host board rehearsal passed using the packaged CP/M 2.2 disk.
Using that disk to regenerate CP/M 3 reproduced the packaged bytes.
The tested ZIP and logs are in `scratch/simh-cpm2-package/`.

#### Pre-commit review (2026-12-21)

Closing the target slot now cancels the HDSK request. Repeating the
debugger swap between the last OUT and the status IN left both images
unchanged. Host tests cover both geometries, a swap partway through the
parameters, an unrelated close and a failed close. Moving the read-only
check to staging and cancelling on close reduced the linked Rev 6 build
from 89,924 to 89,896 bytes of flash (−28). Static SRAM stayed at 4,699
bytes (+0). Both builds include the previous local changes.

The board runner checks the mounted geometry before booting CP/M 2.2.
A host rehearsal with `FEAT_SIMH_HDSK_ALTAIR=0` passed and reported the
skipped copy. The bundled CP/M 2.2 and CP/M 3 disks accepted J: and L:
respectively and rejected the next drive in each case.

The benchmark marks and checks each record during timing, then compares
all bytes outside the timed interval. Both geometries passed rehearsal.
Skipping block 43 in a temporary test build failed the sequential read
as expected. The host tests, AVR header checks, Doxygen audit, guest
assembler comparison and extracted package integration suite passed.
The two assemblers also produced identical benchmark binaries.

The full Rev 6 board suite passed with the verified 89,896-byte image.
CP/M 2.2 copied 4,224 bytes through I: and back. Both physical benchmark
runs passed the drive checks, all eight timing rows and file readback.
The reports are under `scratch/simh-pseudo-device/board/state/E94E-A264/runs/`
in `20261221-122512-725065223`, `rawdisk-20261221-123005-588592999`
and `rawdisk-20261221-123052-615741383`.

#### Default HDSK geometry (2026-12-21)

RomWBW geometry became the default for every raw hard
disk, including 8 MiB images. The `mount` command uses the `simh`
option for standard 8 MiB AltairZ80 images, replacing the earlier
`romwbw` and `128` options. The mounted-image listing identifies
the override as `HDSK SIMH`. Both bundled CP/M examples, the protocol
reference and the tests use the new syntax. The starting
linked Rev 6 build uses 89,896 bytes of flash and 4,699 bytes of
static SRAM.

The revised stock build uses 89,780 bytes of flash (−116) and
4,699 bytes of static SRAM (+0). With AltairZ80 hard disks disabled,
the build uses 88,998 bytes of flash and 4,690 bytes of static SRAM.
The host tests, both guest assemblers, Doxygen audit, extracted
package integration and both geometry benchmark rehearsals passed.
The stock and reduced builds both passed the board runner rehearsal,
including the expected 128-byte copy skip in the reduced build.
The separate SIMH RomWBW ROM booted CP/M 2.2 and CP/M 3 through the
default hard disk mount on the host. The stock AVR image was uploaded
and verified on the prepared board. The full physical board suite
passed, including the 4,224-byte AltairZ80 copy using `simh`.
The direct RomWBW benchmark passed all ten operation checks and
eight timing rows, including persistent data and cleanup. Logs are in
`scratch/simh-pseudo-device/board/state/E94E-A264/runs/`, starting with
`20261221-124341-421798803` and `rawdisk-20261221-124928-472588274`.

### Phase 6 — Retire redundant DMA services

#### DMA cleanup (2026-12-21)

The [stock builds](#final-linked-sizes-and-board-timings) immediately
before and after DMA removal used the same feature settings, including
both SIMH ports and AltairZ80 HDSK support. Removing the old handlers,
UART route packing, unused disk metadata and DMA timer state saved
1,526 bytes of flash and 37 bytes of static SRAM.

#### HDSK timings on the host (2026-12-21)

The revised [disk benchmark](../../../hardware-validation.md#check-raw-hdsk-transfers)
transferred 64 KiB per row on the host. The earlier DMA comparisons
used physical hardware. These timings cannot establish a change in
board throughput.

| Operation | AltairZ80 HDSK 128 (ms) | RomWBW HDSK 512 (ms) |
| --- | ---: | ---: |
| Sequential read | 26 | 9 |
| Sequential write | 24 | 9 |
| Nonsequential read | 26 | 9 |
| Nonsequential write | 24 | 8 |

The reports are under `scratch/dma-simh/` in
`rawbench-altair/rehearsal/runs/rawdisk-20261221-133841-382788146`
and `rawbench-romwbw/rehearsal/runs/rawdisk-20261221-133841-381931323`.

## Verification

### After DMA removal

The host tests used the changes on top of `b4b1c53` and RomWBW
`cec2571`. The staged card included the RAM-only ROM. The alternate
four-window ROM built successfully. The physical run of the migrated
package followed the review fixes.

- **Builds and unit tests.** `pio run -e rev6` and `pio run -e host -t check`
  passed, including 75 Python tests. Clang was unavailable, so the AVR
  header checks that require it were skipped. The Doxygen audit passed
  all seven configurations without warnings. Documentation links passed.
- **Guests and CP/NET.** All 13 guest binaries matched SjASMPlus.
  `integration-all` passed against the staged card, including the
  terminal tests, both versions of CP/M on AltairZ80 and RomWBW, and
  both packaged CP/NET requesters.
- **DMA.** Three batches of 4,096 `FGETFREE` requests passed. In a
  separate batch the benchmark rejected a deliberately corrupted reply.
- **HDSK.** Both geometries passed eight functional checks and all four
  [timed transfers](#hdsk-timings-on-the-host-2026-12-21). The runner
  checked neighboring records, bounds, read-only media, cancellation on
  reset, persistence of the first and last blocks, and cleanup.
- **Smoke test.** The host rehearsal took 60.411 s with a disposable
  card image. Both RomWBW slices passed repeated PIP copies between the
  disk image and FAT export in both directions, plus RAM disk tests.
  The report is under `scratch/dma-simh/board-rehearsal/rehearsal/runs/`
  in `20261221-133634-826946200`.

### After review fixes

With RomWBW `0cc665f`, both ROM configurations built. The 13 guest
binaries matched SjASMPlus. The Rev 6 build, host checks (75 Python
tests), default integration and packaged integration at seeds 0 and
42 passed. The new packaged tests verified timer progression, seconds
reset, half and full CPU speed, rejection of an unsupported speed,
incompatible disk geometry and redirected ACIA output. Both HDSK
geometries passed on disposable host images. The board rehearsal took
59.413 s. Links, the site build and all seven Doxygen profiles passed.
Clang-dependent AVR header checks were skipped because Clang was
unavailable.

#### Final Rev 6 board run (2026-12-21)

The runner updated six changed guest files over ZMODEM and compared
the readback with the staged files. The packaged 49 MiB combo disk was
identical to the prepared disk input. AVRDUDE wrote and verified the
88,556-byte stock firmware. The test card marker was
`REV6 E94E-A264 049d819bffd8`. The installed ROM came from
`0cc665f`. Firmware HEX SHA-256 was
`35448d57d3b314d6afb1772bb9b4786c9511cd0de9f10fd8b1f4a48fa0c03063`.

The physical smoke test passed every check in 296.722 s, including
the firmware upload. The runner verified file contents, clock
progression, the SIMH workloads, both packaged CP/NET clients, standalone
BDOS, both RAM disks, serial transfers and cleanup. For a 16,640-byte
file, CP/M 2.2 copied from K to A in 3.9331 s and back in 3.7050 s.
Banked CP/M 3 took 3.0369 s and 2.4944 s, respectively. The AltairZ80
SIMH transfer took 5.1547 s to import and 4.4265 s to export the same
file. The board report is in the prepared card profile under
`runs/20261221-140846-245259840`.

Both physical HDSK tests passed eight functional checks, all four
timed transfers, read-only media verification, readback of three
persisted blocks and cleanup. Each timed row transferred 64 KiB.

| Operation | AltairZ80 HDSK 128 (ms) | RomWBW HDSK 512 (ms) |
| --- | ---: | ---: |
| Sequential read | 924 | 238 |
| Sequential write | 3,146 | 501 |
| Nonsequential read | 901 | 244 |
| Nonsequential write | 3,195 | 545 |

The two reports are in the same profile under
`runs/rawdisk-20261221-141354-728154612` and
`runs/rawdisk-20261221-141440-500781837`.

In a separate session, `TIMER` advanced from 111 ticks (2.24 s) to 222
ticks (4.44 s). After `TIMER /Z`, it reported 496 ticks and 0.92 s.
`CPUSPD H` selected 5 MHz, `CPUSPD D` rejected double speed and left
5 MHz selected, and `CPUSPD F` restored 10 MHz. `WDATE` agreed with
the computer clock within five seconds. An initial probe selected the
wrong CP/M user area. The repeat used the packaged utility in user 0.

The focused tests also verified eight floppy operations including sector
restoration, rejection of a block image by `dsktest`, rejection and
preservation of a floppy mount by `romwbw`, and refusal of UART1
loopback with redirected output. The output file remained empty.
All scratch files were removed, the clock divider returned to two and
the attachments and debugger settings returned to their defaults.
The report and transcript are under `scratch/dma-review/physical-extra/`.
The board now runs the 88,556-byte stock firmware and the migrated
RAM-only ROM at `/ROMWBW/ROMWBW.ROM`.

### Before DMA removal

The following checks cover the stock firmware at `b4b1c53`, its packaged
guests and the separate experimental RomWBW build.

#### Host, guest and documentation checks

- The stock Rev 6 build and host checks passed, including AVR header
  checks and 75 Python tests. The Doxygen audit passed all seven profiles.
- The guest build and SjASMPlus comparison passed. Both assemblers also
  produced identical raw disk benchmark binaries. The normal integration
  suite and `integration-all` passed, including runs against an extracted
  package. The builder reproduced the packaged CP/M 3 disk. Its Windows
  execution remains untested.
- The ordinary board suite includes the [SIMH regression](../../../hardware-validation.md#simh-pseudo-device).
  Both geometry rehearsals passed. The reduced build correctly skipped
  the 128-byte guest copy. Short writes, failed closes and media errors
  were injected on the host. Physical card exhaustion was not tested.

**Recurring acceptance checks.** The original criteria called for signed
size deltas, peak stack use, host mocks and integration, repeat transfers
with the packaged assets, throughput comparisons and published setup
and protocol details. The results above cover those checks apart from
[peak stack use](../../loose-ends/simh-stack.md). The [user guide](../../../../guides/altairz80-disk-images.md)
and [protocol reference](../../../../reference/dma-and-byte-io.md#simh-pseudo-device-feh)
give the verified setup and limitations.

#### Rev 6 hardware runs

The stock run `20261221-124341-421798803` passed all checks and
cleanup in 274.317 s, including 119.369 s for the pseudo-device. READ
2.25 and WRITE 1.17 transferred 130 records at 3,266 and 3,812 B/s.
The CPU probe took 3.8712, 1.9903 and 0.8549 s at 2, 4 and 10 MHz.
The 4,224-byte HDSK copy matched after export. The separate direct run
`rawdisk-20261221-124928-472588274` passed all ten operation checks,
eight timing rows, persistence checks and cleanup. The board tests of
the packaged CP/M 3 disk and the separate RomWBW build are distinct
from that regular smoke run.

#### Separate RomWBW port

The first copy of `/ROMWBW/SIMH.ROM` timed out on the physical
board before its boot banner. The monitor recovered and the direct
HDSK test passed afterward. See `scratch/hdsk-default/physical-rom/`
for the UART and recovery logs.

##### Physical RomWBW startup (2026-12-21)

The hardware debugger reached HBIOS proxy installation at 0588h.
The following RTC latch write at 0599h targeted 70h, which is a
mirror of the physical RAM bank register. The subsequent copy call
at 05B6h jumped into the wrong common bank. The SBC SIMH configuration
inherits the SBC RTC latch address even with the SIMH clock selected.
The first fix used the unused C0h latch address from the native z80ctrl
configuration. The host model now decodes the entire 70h–7Fh range,
and the monitor integration test exercises both end aliases.

The corrected host model reproduces the original ROM's startup hang.
With the RTC latch override, host startup and both CP/M slices pass.
The full native package integration suite also passes with the bank
mirrors modeled. The rebuilt ROM was uploaded to the physical
card and read back byte for byte. Both CP/M 2.2 and banked CP/M 3
booted through HDSK, and both passed verified PIP copies on the
installed `/ROMWBW/SIMH.ROM`. The original native ROM remained
available at `/ROMWBW/ROMWBW.ROM`. See
`scratch/simh-romwbw-hw/` for the debugger trace, build, host
verification and physical transfer and boot logs.

##### Omit the SBC RTC latch (2026-12-21)

The SIMH configuration has no physical RTC latch. Its clock driver
uses FEh. The `MM_Z80CTRL` memory manager owns the entire 70h–7Fh
range, so the final fix guards both HBIOS latch initialization paths
and the NASCOM BASIC `PLAY` speaker routine when that memory manager
is selected.
PLAY retains its timing loop without driving an I/O port. The
standard SBC SIMH build still emits all three latch writes.
The final memory-manager guards produce the same ROM bytes as the
initial trial with a separate latch configuration option.

The generated listings for all components of the z80ctrl SIMH ROM
contain no compiled RTC latch accesses. HBIOS uses ports 10h/11h
for serial I/O, 78h for banking, FDh for hard disks and FEh for
the clock. Explicit port commands in the interactive monitor and
BASIC can still access user-selected ports. Host boots of both CP/M
systems and the BASIC PLAY/PRINT probe passed. Logs and the I/O
audit are under `scratch/simh-rtc-latch/`.

The latch-free ROM was uploaded to the physical SD card. The
uploaded file matched the final memory-manager
build byte for byte. Both CP/M systems booted and passed verified
PIP copies. NASCOM BASIC accepted `PLAY 4,0,1` and subsequently
printed 12345 on the board. Only the intended bank-selection writes
to 78h remain in the assembled 70h–7Fh range.

Two CP/M 2.2 TIMER readings two seconds apart both reported zero
ticks on the board. The experimental ROM relied on the simulator to
start periodic interrupts.

##### Consolidate the RomWBW port (2026-12-21)

RomWBW commit `f8893b6` on `z80ctrl-simh` was based on upstream
`2b893bc`. The configuration was `SBC_z80ctrl`, and the HBIOS banner
identified it as `z80ctrl [SBC_z80ctrl]`. The renamed build booted
both CP/M systems and passed file-copy verification
on the host. The rebuilt ROM was uploaded to the physical card,
verified byte for byte and booted both CP/M systems with the new
banner.

#### Installed board state

At the end of the pre-migration hardware tests the card held the native
`/ROMWBW/ROMWBW.ROM` and the experimental `/ROMWBW/SIMH.ROM` from
`f8893b6`. The installed firmware used 89,780 bytes of flash and
4,699 bytes of static SRAM. A clean rebuild matched the installed HEX
(SHA-256 `5fe8ddee503b147e9d48ada690b1fdd980d9da81ee0fba1da6c53195908590df`).

## Modified files

- **Firmware.** [FEh parser](../../../../../firmware/lib/emulation/simh/simh.c),
  [ACIA attachments](../../../../../firmware/lib/emulation/simh/acia.c),
  [clocks](../../../../../firmware/lib/emulation/simh/clock.c),
  [interrupts](../../../../../firmware/lib/emulation/simh/irq.c),
  [FDh controller](../../../../../firmware/lib/emulation/simh/hdsk.c),
  [image slots](../../../../../firmware/lib/emulation/simh/image.c) and
  [port dispatch](../../../../../firmware/lib/bus/io.c).
  The follow-up removes the redundant handlers from
  [DMA dispatch](../../../../../firmware/lib/emulation/dma.c) and
  [mailbox declarations](../../../../../firmware/lib/emulation/dma.h),
  and moves timer polling into the
  [byte-port handler](../../../../../firmware/lib/emulation/control.c).
- **Guests and packaging.** [CP/M 3 builder](../../../../../firmware/scripts/cpm3_image.py),
  [card staging](../../../../../firmware/scripts/guest_build.py),
  [disk images](../../../../../guest/assets),
  [guest assembly library](../../../../../guest/z80ctrl.asm) and
  [RomWBW submodule](../../../../../guest/RomWBW).
- **Tests.** [Host scenarios](../../../../../firmware/test/integration/simh.py),
  [Rev 6 probes](../../../../../firmware/test/rev6/simh.py),
  [benchmark guest](../../../../../guest/rawdiskbench.asm) and
  [disk runner](../../../../../firmware/test/run_disk_bench.py).
