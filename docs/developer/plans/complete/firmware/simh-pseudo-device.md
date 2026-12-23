# SIMH AltairZ80 pseudo-device on Rev 6

**Complete · 2026-12-21.** Stock Rev 6 firmware runs the original AltairZ80
CP/M 2.2 disk and a regenerated banked CP/M 3 disk, and their file utilities
copy byte for byte to and from the SD card. The RomWBW port moved to the same
two ports, FEh and FDh, which let us remove the duplicate DMA services.

The [full plan] has the original test procedures and trial notes.

## Outcome

- **File transfers.** The original `R` and `W` utilities
  [copy files between CP/M and the SD card]. ACIA1 starts detached. The
  utilities refuse to replace a UART someone has connected.
- **Banked CP/M 3.** The supplied disk writes the 512 KiB RAM board's
  bank register at 78h directly. The unmodified `cpm3.dsk` needs the FEh
  banking interface, which was removed.
- **Hard disks.** FDh defaults to 512-byte RomWBW blocks. The `simh` mount
  option selects 128-byte records for standard 8 MiB AltairZ80 images. The
  card includes an empty hard disk and all five images from `cpm2.zip`.
- **RomWBW.** Both z80ctrl ROM configurations require FEh and FDh. Either
  port can still be compiled out for other guests.
- **Native programs.** The [guest library] uses FEh for files, timing, clocks,
  interrupts and CPU speed, and FDh for disk transfers.

The final build uses **88,556 bytes of flash** and **4,662 bytes of static
SRAM**, up 4,526 and 827 from `484ef70`. Removing the DMA services and fixing
the review findings saved 1,224 and 37 bytes net. Commit `97f33d9` delivered
file transfers and speed control, `b4b1c53` enabled both ports and bundled the
disks, and `5d40b1b` removed the DMA services.

### Decisions

| Decision | Reason or evidence |
| --- | --- |
| Refuse to replace a UART on ACIA1. Replace a file or attach to a free direction. | The user's serial route must survive a guest command. Input and output are checked separately, so READ can work while WRITE is refused. |
| Start ACIA1 detached in every build | A plain boot can then run READ and WRITE with no monitor command. |
| Resolve host paths from the card root | Results don't depend on the monitor's directory or the boot image's location. |
| Report `SIMH003` | `URL.COM` wants 004 or later and quits. The other clients work with 003. |
| Match CP/M 3's common memory to the hardware at 8000h | The C000h layout copied 32 KiB on every bank switch. `DIR` fell from 138.234 to 2.704 s with the same 57K TPA. |
| Bank with a direct OUT to 78h | It saved another 542 bytes of flash and removed the FEh bank module, its deferred bus callback and the debugger restore hooks. |
| Finish each disk write before returning status | The guest sees seek, transfer and sync errors for the request that caused them. |
| Support two disk formats | The goal narrowed to standard 8 MiB images plus the fast RomWBW path. This dropped the write-back cache and the 256- and 512-byte AltairZ80 sectors. |
| Default to RomWBW geometry, even for 8 MiB images | One `simh` option replaced the trial's `romwbw` and `128` options. The record gives no other reason for the choice of default. |
| Retire the block DMA, clock, timer and UART services | HDSK matched block DMA at 512 bytes per transfer and the experimental ROM booted both CP/M systems on the board. |
| Assert /INT and let the Z80 choose its vector | SIMH can push the PC and jump to a handler. Hardware can't, so the guest must install a vector or trampoline. |

### Limits and remaining checks

- Three board checks remain open: [FDh without FEh], [clock and interrupt
  signals] and [peak stack use].
- UART1 was disconnected, so the wired loopback test was skipped. The guard
  against redirected output was tested with a file.
- Full-card writes and failed closes were injected on the host. [Filling a
  physical card][full card] is an open check.
- The CP/M 3 disk builder was never run on Windows. It is now one of the
  [Windows checks].
- Stock MP/M II XIOS compatibility is unverified. CPU type switching is
  unsupported.
- [URL fetching](#urlcom-through-an-esp8266-on-uart1) and a timed CP/M disk
  workload were deferred by request. The raw disk benchmark measures drive
  operations only.
- RomWBW slice 0 copies were slow in many runs during this work. The
  [cause wasn't investigated](#unexplained-timings) and is now an
  [open question][slice 0 copies].

### Changes since completion

Later work replaced parts of this design. The names below are the ones used
at the time.

| In this plan | Now |
| --- | --- |
| `FEAT_SIMH`, `FEAT_SIMH_HDSK_ALTAIR` | `74b51b6` renamed the first to `FEAT_SIMH_PSEUDO` and folded the second into `FEAT_SIMH_HDSK`. |
| Separate session offsets for the two clocks, leaving the board RTC alone | `470977e` made both formats read and set the board RTC. |
| Physical RTC and NVRAM access on ports 05h–06h | `db01cd5` replaced the RTC selectors with FEh and removed NVRAM access. |
| Bounded idle delay for command 1Bh | `9bec581` made it return immediately. The same commit applies interval changes at once. |
| RomWBW's 50 Hz IM 1 interrupts and CPU speed changes | `20cb6dd` moved to a polled timer and `48523dd` to a fixed CPU speed. |
| Shared DMA mailbox on port 07h | `27db328` replaced it with the revision 1 [control interface]. |

The [FEh reference] and [FDh reference] describe the current protocols.

## Original plan

Complete a round trip at the CP/M 2.2 prompt on an unbanked Z80. Import a FAT
file with `R.COM`, export it to another directory with `W.COM`, then compare
the bytes after unmounting and rebooting. This first milestone needed no
clock board or network adapter.

Then add the simpler FEh commands, and investigate banking, interrupts and
ESP8266 downloads independently. Decide how much of FDh to support once
banking worked. Work started from a clean `484ef70`.

### Acceptance criteria

| Criterion | Result |
| --- | --- |
| Binary files with all byte values and text files of 0, 127, 128 and 129 bytes match the simulator, and survive unmount, reboot and warm boot | Passed on host and board |
| A UART in use is never disturbed and a failed open leaves existing files intact | Passed on host and board |
| Failed closes and short writes neither hang the guest nor lose an open file | Passed with faults injected on the host |
| Clocks, stopwatch, timers and speed control match the original utilities | Passed by loop timing. The clock pin was not measured. |
| Interrupt delivery, priority and vectors | IM 1 and IM 2 probes passed. They don't cover every combination of HALT, DI/EI and bank changes, and bus signals weren't captured. |
| Banked CP/M 3 boots, lists and copies in both memory layouts | Passed on host and board |
| Out-of-range, failed or cancelled disk requests never report success or touch other data | Passed on host and board, with media faults injected on the host |
| Copy to HDSK with FEh disabled | The build linked. The [board test][FDh without FEh] is open. |
| Signed size deltas, throughput comparison, published setup and protocol | Below, and in the [user guide] and [FEh reference] |
| Peak stack use | [Not measured][peak stack use] |

The simulator trace of FDh called for in the plan was not made. The evidence
came from CP/M clients and direct drive tests.

## Design notes and rejected approaches

### File clients and ACIA routing

We traced FEh, 12h and 13h in [Open SIMH 4d383732]. It reports `SIMH005`.
With only that string changed to `SIMH003`, wildcard transfers worked with
READ 2.26 and WRITE 1.18 from the disk and RomWBW's 2.25 and 1.17. The
[artifact hashes] identify each disk and utility.

These details are easy to break.

- **READ ignores the attach result.** It writes 03h to port 12h, sends 04h to
  FEh, then polls 12h at once. A refused or failed attach must show bit 0
  clear there, even with UART input waiting, or READ copies the wrong bytes.
  WRITE does read the FEh result. Neither checks after detaching.
- **Assume failure first.** A bus timeout skips the deferred callback, so the
  reply must already say the attach failed.
- **`f_findfirst` keeps a pointer to its pattern.** The pattern needs its own
  storage, since attaching a file reuses the path buffer mid-search.
- **READ sends 1Dh twice before its first IN**, then before each byte. Only an
  IN may advance the name.
- **End of file.** The first read past the end returns 1Ah and clears bit 0.
  Later reads return zero. Embedded 1Ah bytes pass through.
- **Empty files.** READ reports 0 kB and creates no directory entry, so WRITE
  finds nothing to export. SIMH does the same.
- **Padding.** Binary exports of 127, 128 and 129 bytes are 128, 128 and 256
  bytes, padded with 1Ah. Text exports match exactly.
- **Failures after attach** go to the console. A short write logs once,
  discards further bytes and stays ready so WRITE can detach. A failed close
  keeps the handle for retry.

The first proposal kept state across guest resets and monitor returns. The
shipped version keeps it at debugger stops and releases it on reset or final
exit. Exit closes files that SIMH opened and never reconnects a UART. A
proposed port override became a fixed FEh, following the [fixed-port dispatch]
work. The usual 00h–3Fh wait range misses FEh, so [J4] must select all I/O.

Sharing attachment code with the monitor, flattening the ACIA table and
parsing paths in one pass cut the feature's cost from 2,324 to 1,712 bytes of
flash. The last parser matched its predecessor on 50,000 generated paths.

### Time and interrupts

Elapsed time combines the 100 Hz SD timer with its fractional tick. CPU speed
requests change the clock divider and exit restores it. `SPEED.COM` defaults
to 100 iterations, which wraps its 16-bit millisecond stopwatch at 2 and
4 MHz. One iteration reports 5,000 and 2,500 ms.

**Keep work out of `iorq_dispatch`.** The first interrupt build slowed file
transfers by about 20%. Polling only when interrupt service was needed
recovered part of that. The compiler was still saving 14 registers and
reserving five stack bytes on *every* I/O cycle. Moving controller and
acknowledge handling into separate functions removed both. Each row below is
one run.

| 130-record transfer | Import (s) | Export (s) |
| --- | ---: | ---: |
| Before interrupts | 5.0645 | 4.3241 |
| First interrupt build | 6.1284 | 5.1444 |
| Poll only when needed | 5.4288 | 4.6401 |
| Handling moved out of the dispatcher | 5.0984 | 4.3451 |

### Banked CP/M 3

The original disk expects common memory at C000h, while the RAM board
switches 32 KiB halves. The first mapper kept page 1 mapped at 8000h and
copied 16 KiB out and 16 KiB in for each switch. It offered ten banks in
496 KiB and used a 256-byte stack buffer. It worked, but listing a directory
took over two minutes.

Changing the reported boundary alone would have shared 8000h–BFFFh, which
the C000h system expects to be private. So we regenerated CP/M 3 with
its own tools. Set `expcom` to 8000h in `DEFSB.LIB`, and in `GENCPMB.DAT` set
`COMBAS` to 80 and the sizes in `MEMSEG01`–`MEMSEG0F` from C0 to 80. The
loader reads its addresses from `CPM3.SYS` and needs no change. The banked
BIOS moved from AD00h to 6D00h and the banked BDOS from 7F00h to 3F00h. The
resident parts and the 57K TPA stayed put.

Page 1 now stays at 8000h–FFFFh. Bank 0 uses page 0 and banks 1–14 use
pages 2–15, for 15 banks without copying.

| Rev 6 at 10 MHz (s) | C000h, FEh | 8000h trial, FEh | 8000h fixed, FEh | Native 78h |
| --- | ---: | ---: | ---: | ---: |
| Boot | 33.992 | 4.104 | 4.081 | 3.770 |
| `DIR` | 138.234 | 2.704 | 2.691 | 2.326 |
| `DATE` | 8.864 | 0.522 | 0.518 | 0.486 |
| 128 bytes to I: | 13.544 | 1.655 | 1.645 | 1.766 |
| 128 bytes to A: | 14.301 | 2.142 | 2.118 | 1.892 |
| 16,640 bytes to I: | — | 4.688 | 4.607 | 3.723 |
| 16,640 bytes to A: | — | 5.866 | 5.862 | 6.680 |

Copies used PIP with verification. With native banking the large copy back to
A: took longer than before, though the packaged disk later took 5.813 s. Each
column is one run, also in [cpm3-runs.csv]. The native build also used the
minimal HDSK code, so its copy times reflect both changes. On the host, 8000h
cut `DIR` from 2.134 to 0.414 s and boot from 1.427 to 1.059 s.

The [CP/M 3 disk builder] automates this and patches `BIOS3.MAC` to write 78h.
It checks the result on a fresh boot before replacing the destination.
Archives and raw disks give identical images, and an invalid input leaves the
existing output alone.

### Hard disk transfers

The [2018 FDh handler] at `3ae06b9` supplied the request format. `c7eb848`
replaced it with a DMA interface and `48b784a` removed that. It had bugs worth
guarding against.

- A write to track 254, sector 32 fell back to offset zero and hit the first
  sector of the disk.
- After one byte of a parameter reply and 32 resets, the parser restarted the
  reply when it should have accepted a new command.
- It returned success *before* the transfer ran. The status IN now commits a
  write, and the final address OUT stages the memory transfer.

A reset before the status IN cancels a write. So does closing the slot, after
review found that a debugger pause could swap in another image between the
last OUT and the IN.

We tried five ways to handle 128-byte records. Each figure is one run of 64 KiB
on Rev 6.

| 128-byte HDSK writes | Sequential (ms) | Nonsequential (ms) | Enabled build, flash / SRAM (B) |
| --- | ---: | ---: | ---: |
| `f_sync` per record | 6,171 | 6,208 | 89,934 / 4,311 |
| Sync data only, leaving metadata for unmount | 2,514 | 2,528 | 89,988 / 4,311 |
| Write-back cache of four records | 776 | 796 | 90,356 / 4,317 |
| Same cache with selectable sector size | 781 | 801 | 91,136 / 4,710 |
| Read, modify and write the block (**shipped**) | 3,139 | 3,167 | 90,466 / 4,704 |

The shipped row includes the RomWBW path. With RomWBW added to the cached
version, the build used 91,692 bytes of flash. The simpler path saved 1,226
of them and dropped the timer, larger sectors and an extra FatFs sync call.

**The cache was the fastest option.** It flushed after about 100 ms without a
write, so acknowledged records could be lost on power failure, and a
background error surfaced on the *next* request. The shipped path is
about four times slower to write and nearly three times slower to read, since
each record moves a full card block. Larger AltairZ80 sectors reached DMA
speed at 512 bytes, as RomWBW geometry does.

### Packaging and RomWBW startup

Staging replaces a regenerated CP/M 3 disk but preserves an existing
`SIMH/HD.DSK`. The full card no longer fit the interactive host image, which
grew to 128 MiB.

**The physical ROM hung before its banner though it booted on the host.** The
debugger found an RTC latch write at 0599h to port 70h. On the RAM board, 70h
is a mirror of the bank register at 78h, so the copy call at 05B6h jumped into
the wrong bank. The SBC configuration inherits that latch address even when
the SIMH clock is selected. The host model decoded only 78h, so it hid the
bug. It now decodes 70h–7Fh and reproduces the hang.

The first fix moved the latch to unused port C0h. The final one skips the latch
in both HBIOS startup paths and NASCOM BASIC's `PLAY` whenever `MM_Z80CTRL` is
selected, since that memory manager owns 70h–7Fh. The standard SBC build keeps
its latch writes. The listings show no other compiled latch access. Port
commands typed in the ROM monitor or BASIC can still reach 70h–7Fh.

The experimental ROM (`f8893b6`, on upstream `2b893bc`) reported zero timer
ticks on the board because it expected the simulator to start interrupts. The
packaged port starts them itself.

### Retiring redundant DMA services

In the [512-byte disk trials](#raw-disk-timings), HDSK and block DMA medians
differed by at most 3 ms with AltairZ80 support compiled out. The
experimental ROM also booted both CP/M systems on the board. That justified
replacing three dedicated HBIOS drivers and removing the duplicate services.

| Service | Decision |
| --- | --- |
| Hard disks | Use FDh. `HD0.IMG` goes in slot B as HDSK unit 0, leaving A for the boot floppy. The 88-DISK controller keeps its own ports. |
| CPU speed, clocks and interrupts | Use FEh. Keep the physical RTC, NVRAM, read-only tick counter and GPIO on ports 05h–06h. |
| Native guests | Add FEh calls for discovery, ACIA1 files, searches, command-tail relocation, timers, the stopwatch and idle. |
| Services without a SIMH equivalent | Drop system information, UART baud, image metadata and SPI. The monitor controls UARTs and mounts. |
| Shared mailbox | Keep BDOS (50h), direct FatFs (30h–41h), `SYS_GET_ARGS` (13h) and `SET_MB` (1Ah). Unknown and retired opcodes leave it untouched. |

[Native arguments] kept their calling convention. The [upgrade notes] cover
native programs.

RomWBW `cec2571` replaced the drivers from `c58179c` in both ROM
configurations. SSER polls one console, SIMRTC supplies the clock and HDSK
advertises two fixed-size disks. HBIOS started IM 1 interrupts every 20 ms.
Both CP/NET clients kept the BDOS mailbox. The [RomWBW port guide] describes
the current drivers.

Review found that four HBIOS timer handlers had lost their standard tick and
seconds counters. `0cc665f` restored them. The review fixes also added these
safeguards.

- After a speed request, HBIOS reads back the actual frequency and restores
  the old speed if the requested one is unavailable.
- The AVR rejects 512-byte block images at the floppy controller, and wrong
  geometry in the two HDSK slots before loading RomWBW.
- The guest FDh reset sends 32 bytes to recover from a partial request.
- A read-only UART routing selector at 15h lets ACIATEST detect redirection to
  a file before it sends a loopback byte.

### URL.COM through an ESP8266 on UART1

**Deferred by request.** No driver or download test was written. Command 1Eh
consumes the URL and returns an empty stream without touching UART1. These
notes are for whoever picks it up.

- Enable access only for a configured ESP8266. Check ownership of [UART1]
  before probing, block other routes and baud changes during a fetch and
  restore the serial settings on completion or abort. Keep UART0 for the
  console. Confirm the module's firmware, baud rate and [serial routing].
- With ESP-AT, try [passive socket reads] so the AVR can request bounded
  chunks as the Z80 consumes them. Start with HTTP. Check certificates and
  hostnames before allowing HTTPS. Keep Wi-Fi credentials out of guest
  commands and logs.
- `URL.COM` 1.00 checks for version 004. Prefer a version reply that makes it
  decline when access is disabled, and recheck the other clients.
- Reply 1 before each data byte, including zero, and 0 at the end. Bound
  the URL length and timeouts. Report incomplete transfers on the console,
  since the flag can't distinguish failure from the end of the file.
- Test with a mock UART and a controlled server. Cover empty responses, binary
  responses larger than the AVR queue, slow reads, disconnects, partial
  failures and cancellation. Repeat READ and WRITE with the module connected
  and disconnected.

## Measurements

All builds used AVR-GCC 7.3.0 for a Rev 6 with a 20 MHz AVR. Board timings
used a 10 MHz Z80 and test card `E94E-A264`. Static SRAM excludes the stack
and heap.

- [builds.csv] has the size and known HEX hash of each build, with the nearest
  commit on each side.
- [raw-disk.csv] has 21 board and two host runs of the disk benchmark. Each
  time covers 64 KiB, and `transfer_bytes` is the request size.
- [smoke-runs.csv] has the board smoke runs, including failures, with file
  transfer, RomWBW copy, BDOS and CPU loop times. `checkout_revision` is the
  host's checkout, not the installed firmware, so use `flash_bytes` to match a
  run to a build. `optimized-board` is the build that polls only when needed
  (90,150 bytes, not in [builds.csv]). `cold-board` moved handling out of the
  dispatcher.
- [cpm3-runs.csv] has the CP/M 3 timings for each memory layout.
- [artifacts.csv][artifact hashes] identifies the disks, utilities and ROM.

### Final linked sizes and board timings

| Stock Rev 6 build | Flash (B) | Static SRAM (B) | Flash delta (B) | SRAM delta (B) |
| --- | ---: | ---: | ---: | ---: |
| Original (`484ef70`) | 84,030 | 3,835 | — | — |
| Both SIMH ports enabled (`b4b1c53`) | 89,780 | 4,699 | +5,750 | +864 |
| After DMA removal | 88,254 | 4,662 | −1,526 | −37 |
| After review fixes (`5d40b1b`) | 88,556 | 4,662 | +302 | 0 |

Before the DMA removal we built one source tree with five sets of flags.
AltairZ80 geometry cost 782 bytes of flash and nine of SRAM. The FDh-only
build linked but was not run on the board.

| FEh | FDh | AltairZ80 8 MiB | Flash (B) | Static SRAM (B) |
| --- | --- | --- | ---: | ---: |
| Off | Off | — | 83,870 | 3,838 |
| Off | On | On | 85,274 (+1,404) | 4,368 (+530) |
| On | Off | — | 88,406 (+4,536) | 4,169 (+331) |
| On | On | Off | 88,998 (+5,128) | 4,690 (+852) |
| On | On | On | 89,780 (+5,910) | 4,699 (+861) |

The final firmware gave these times for 64 KiB. The 16,640-byte SIMH file
took 5.1547 s to import and 4.4265 s to export.

| Operation | AltairZ80 HDSK 128 (ms) | RomWBW HDSK 512 (ms) |
| --- | ---: | ---: |
| Sequential read | 924 | 238 |
| Sequential write | 3,146 | 501 |
| Nonsequential read | 901 | 244 |
| Nonsequential write | 3,195 | 545 |

### Raw disk timings

Three runs per build compared 512-byte block DMA with RomWBW HDSK. Cells
show the median and range in milliseconds for 64 KiB. The nonsequential order
permutes 512-byte groups.

| Operation | DMA with AltairZ80 | HDSK with AltairZ80 | DMA RomWBW only | HDSK RomWBW only |
| --- | ---: | ---: | ---: | ---: |
| Sequential read | 236 (236–255) | 236 (235–236) | 236 (234–236) | 234 (233–234) |
| Sequential write | 533 (521–1415) | 513 (509–521) | 523 (496–523) | 522 (521–522) |
| Nonsequential read | 241 (241–242) | 243 (243–243) | 241 (240–242) | 241 (241–242) |
| Nonsequential write | 514 (513–519) | 530 (519–532) | 513 (504–527) | 516 (501–531) |

Before the write trials, 128-byte HDSK reads took 342 ms against 236 for DMA.
Host runs after the DMA removal took 24–26 ms at 128 bytes and 8–9 at 512.
They say nothing about board throughput.

### Unexplained timings

No cause was established for any of these.

- **Slow DMA sequential writes.** Four of 19 board runs took 1,359–1,445 ms
  where the rest took 496–538. The sequential DMA read in the same four runs
  was also the slowest, 243–255 ms against 233–239. HDSK showed no such
  outliers.
- **Slower RomWBW slice 0 copies.** Each copy moves 130 records. Repeated
  copies took 2.73–2.79 s from K: to A: through the parser cleanup, then
  3.51–3.55 s in all four full runs from the first clock and interrupt build
  until the ROM changed. Copies to K: went from about 2.3 to 3.4 s. The runner
  recorded identical card inputs in those runs. The trial notes didn't mention
  this. It turned up in the board reports when this plan was condensed on
  2026-12-23. The firmware may not be to blame. Slow first copies had already
  occurred before this work, on December 18 and in one of three runs of the
  same stock build on December 20. See [slice 0 copies].
- **Copies after the ROM migration.** With the new ROM, slice 0 took 3.9331 and
  3.7050 s and slice 3 took 3.0369 and 2.4944 s. The preceding run took 3.5047,
  3.3618, 1.9974 and 1.1886 s. The ROM and firmware changed together and there
  is only one run with that pair. A later run used the same firmware source
  with the next ROM. It copied from K: to A: in 2.7493 s but took 4.0146 s to
  copy back.
- **First copies and slice 3.** Two builds had slow first copies on slice 0
  (3.32–3.53 s). The first of these was also slow on slice 3. After the parser
  cleanup, all slice 3 copies took 2.71–2.74 and 2.21–2.27 s against about 1.97
  and 1.19 before. The preceding image, reinstalled, took 2.70 and 2.36–2.38 s,
  with one repeat back at 2.01 s. One earlier slice 0 export also took 3.1356 s
  against 2.3408 s for the first copy.

## Verification

### Final Rev 6 board run

AVRDUDE wrote and verified the 88,556-byte firmware. The runner updated six
guest files over ZMODEM and compared the readback. The smoke test then passed
every check in 296.722 s including the upload (`20261221-140846-245259840`).
It covered the SIMH workloads, both CP/NET clients, standalone BDOS, both RAM
disks, serial transfers and cleanup. The ROM came from `0cc665f`.

Both HDSK geometries passed eight functional checks, four timed transfers,
read-only media and readback of three blocks after unmounting. Earlier
benchmark runs had ten checks. The disk metadata and DMA range checks went
with the DMA service, and transfers between the two interfaces became HDSK
round trips.

A separate session covered the review fixes.

- `TIMER` went from 111 to 222 ticks (2.24 to 4.44 s). After `TIMER /Z` it
  showed 496 ticks and 0.92 s, since `/Z` clears only the seconds.
- `CPUSPD H` selected 5 MHz, `D` was rejected and left 5 MHz, and `F` restored
  10 MHz. `WDATE` agreed with the computer within five seconds.
- `dsktest` rejected a block image, `romwbw` rejected a floppy mount and left
  it in place, and ACIATEST refused loopback with redirected output. Eight
  floppy operations passed and the sectors were restored.

### Host, guest and earlier board checks

- **Host.** Unit tests, `integration-all` on the extracted package, all seven
  Doxygen profiles and the site build passed, including packaged runs at seeds
  0 and 42. Clang was unavailable for most trials and the final checks, so
  their AVR header checks were skipped. They passed at `b4b1c53`.
- **Guests.** All 13 binaries matched SjASMPlus. The builder reproduced the
  packaged CP/M 3 disk. All five CP/M 2.2 images matched the archive.
- **File clients.** Board transfers covered both the detached start and
  explicit UART1 routes, with 24, 25 and finally 28 files compared per run. A
  CP/M probe checked relocated command tails, attach status, rewind, end of
  file and reset.
- **CPU speed.** `CPU 2`, `4`, `M` and `Z` reported 2,000, 4,000, 10,000 and
  10,000 kHz. The CPU loop took 3.8712, 1.9903 and 0.8549 s at `b4b1c53`.
- **Banks and interrupts.** Probes covered all 15 banks, the 7FFFh/8000h
  boundary, and IM 1 and IM 2.
- **Disk limits.** The bundled CP/M 2.2 and CP/M 3 disks accept drives through
  J: and L: and reject the next. The benchmark compares every byte, and
  failed as it should when a test build skipped block 43.
- **CP/NET.** Both packaged requesters passed on the host and board. Three
  batches of 4,096 DMA requests passed, and the benchmark rejected a
  deliberately corrupted reply.

### Test setup mistakes

None of these needed a firmware change.

- Two smoke runs stopped before writing because minicom held the serial port.
  Two later runs failed at once with the adapter missing and the port locked.
- The harness expected `clkdiv 4` to print nothing. After the fix, reopening
  the USB adapter reset the board, so ACIA1 had to be detached again.
- A targeted copy run started in the root directory and failed the runner's
  check of the guest's return directory. It needed `/TESTS`.
- The first `TIMER` probe picked the wrong CP/M user area. The utility is in
  user 0.
- The first physical run of the experimental ROM timed out. That one was a
  [real bug](#packaging-and-romwbw-startup).

## Main files

- **Firmware.** The [SIMH directory] has the FEh parser, ACIA files, clocks,
  interrupts, FDh controller and image slots. Port dispatch is in [io.c].
- **Guests and packaging.** [CP/M 3 disk script], [card staging], [disk
  images], [guest assembly source] and [RomWBW submodule].
- **Tests.** [Host scenarios], [Rev 6 probes], [benchmark guest] and [disk
  runner]. See the [SIMH hardware checks] and [raw HDSK benchmark] to repeat
  them.

[2018 FDh handler]: https://github.com/jblang/z80ctrl/blob/3ae06b93c8daf5d972f7973047983883bcfda46e/diskemu.c#L452-L650
[artifact hashes]: simh-pseudo-device/artifacts.csv
[benchmark guest]: ../../../../../guest/rawdiskbench.asm
[builds.csv]: simh-pseudo-device/builds.csv
[card staging]: ../../../../../firmware/scripts/guest_build.py
[clock and interrupt signals]: ../../loose-ends/simh-signals.md
[control interface]: ../../firmware-features/control-interface.md
[copy files between CP/M and the SD card]: ../../../../guides/altairz80-disk-images.md#copy-files-between-cpm-and-the-sd-card
[CP/M 3 disk builder]: ../../../guest-build.md#regenerate-the-packaged-cpm-3-disk
[CP/M 3 disk script]: ../../../../../firmware/scripts/cpm3_image.py
[cpm3-runs.csv]: simh-pseudo-device/cpm3-runs.csv
[disk images]: ../../../../../guest/assets
[disk runner]: ../../../../../firmware/test/run_disk_bench.py
[FDh reference]: ../../../../reference/io-ports.md#simh-hard-disk-controller-fdh
[FDh without FEh]: ../../loose-ends/hdsk-without-feh.md
[FEh reference]: ../../../../reference/io-ports.md#simh-pseudo-device-feh
[fixed-port dispatch]: iorq-optimization.md#phase-2-fixed-port-dispatch-survey-autodetection-and-gpior0-flags
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/firmware/simh-pseudo-device.md
[full card]: ../../loose-ends/simh-full-card.md
[guest assembly source]: ../../../../../guest/z80ctrl.asm
[guest library]: ../../../../reference/guest-assembly.md#simh-pseudo-device
[Host scenarios]: ../../../../../firmware/test/integration/simh.py
[io.c]: ../../../../../firmware/lib/bus/io.c
[J4]: ../../../../reference/classic-jumpers.md#j4-io-wait-address
[Native arguments]: ../../../../reference/guest-assembly.md#native-arguments
[Open SIMH 4d383732]: https://github.com/open-simh/simh/blob/4d38373206cd7c0ce8b94f5e16bd4429cb96430f/AltairZ80/altairz80_sio.c
[passive socket reads]: https://docs.espressif.com/projects/esp-at/en/release-v2.2.0.0_esp8266/AT_Command_Set/TCP-IP_AT_Commands.html
[peak stack use]: ../../loose-ends/simh-stack.md
[raw HDSK benchmark]: ../../../measuring-performance.md#check-raw-hdsk-transfers
[raw-disk.csv]: simh-pseudo-device/raw-disk.csv
[Rev 6 probes]: ../../../../../firmware/test/rev6/simh.py
[RomWBW port guide]: ../../../romwbw-port.md#hbios-drivers-and-avr-services
[RomWBW submodule]: ../../../../../guest/RomWBW
[serial routing]: ../../../../reference/classic-jumpers.md#j6-power-serial-and-reset-links-on-rev-5-and-rev-6
[SIMH directory]: ../../../../../firmware/lib/emulation/simh
[SIMH hardware checks]: ../../../hardware-validation.md#simh-pseudo-device
[slice 0 copies]: ../../loose-ends/romwbw-slice-0-copies.md
[smoke-runs.csv]: simh-pseudo-device/smoke-runs.csv
[UART1]: ../../../../../firmware/lib/avr/avr_uart.h
[Windows checks]: ../../loose-ends/windows-host-checks.md#cpm-3-disk-builder
[upgrade notes]: ../../../../reference/control-interface.md#update-programs-from-older-firmware
[user guide]: ../../../../guides/altairz80-disk-images.md
