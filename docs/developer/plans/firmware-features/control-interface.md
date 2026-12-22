# Control interface

**Proposed · 2026-12-22.** Next, measure the installed firmware and guests
on Rev 6, then prototype the file and BDOS operations. Implementation
has yet to begin. The [current wire reference] describes installed software.

## Design overview

### Original plan

Replace z80ctrl's three control ports with a versioned command and
data pair shared by native programs, standalone ZSDOS and RomWBW.
Today each guest has to know which services the firmware provides,
where to put requests in RAM and which hardware to expect. Let the
AVR report the active configuration at startup and let each guest
choose where to keep its data. Move repeated setup out of file
transfer loops and keep frequent operations such as timer polls short.

**File I/O.** Sequential FAT reads and writes often reuse the same
buffer and block size. Today the Z80 rebuilds a request in a shared
area of RAM called the mailbox for every block. The AVR reads it and
writes back a full reply even when the caller only needs to know
whether the whole block transferred. Let native programs configure
the transfer once, check each result and get the exact byte count
when needed. CP/M requests also carry drive, user and file information.
Let ZSDOS and CP/NET select their file and buffer addresses once,
then request successive records directly. Preserve sequential record
throughput in both systems.

**Hardware discovery.** RomWBW assumes two 1 GiB disks. The monitor can
mount up to seven, and the prepared card has one 49 MiB image. Have the
AVR report usable disks, capacities and write protection in a form
RomWBW can load directly into its device table. This keeps the driver
small and lets the boot menu list valid slices without reading past
the image. The same query should tell guests which services they can
reach, where serial traffic goes and which pins are reserved for SPI.

**Timing and peripherals.** Give native programs and RomWBW a common
millisecond clock so applications can time operations independently
of the system clock. Restore guest SPI transfers while protecting the
bus and other devices from GPIO writes. Keep serial data on the four
ACIAs and reuse existing SIMH services wherever they meet guest needs.

**Monitor and upgrades.** Reusing settings across calls makes their
lifetime part of the interface. A guest paused at the monitor must
resume safely, even between a write and the instruction that checks
its result. Keep RomWBW mounts fixed until the session ends. The new
commands change the meaning of existing ports. Ship the firmware and
guest software together. Check compatibility before booting RomWBW or
issuing commands that can change data.

### Design decisions and reasoning

**One command port and one data port.** The installed interface splits
register selection and DMA requests across three ports. Use CTRL to
start a command and DATA to transfer its operands and results. Reading
CTRL tells the guest how many bytes remain. This lets Z80 programs use
block I/O, read just the fields they need and abandon a partial request
by starting another. It also frees port 07h. The AVR still transfers file
contents directly between the SD card and guest RAM.

**Reuse the FAT transfer settings.** For sequential [file transfers],
set the buffer address and requested length independently. Encode the
handle in the read or write command so a copier can alternate files
without changing the setup. One port write (OUT) requests a block.
One port read (IN) tells the program whether it got the whole block,
a short read, end of file or an error. Read the actual count only when
needed. Check each write before continuing. When closing all files,
attempt every close and report the first error.
Directory scans reuse a destination for each open directory. Occasional
operations such as renaming a file take their arguments directly.

**Remove the BDOS mailbox.** ZSDOS runs under the monitor and CP/NET
runs under RomWBW. Only one owns the [BDOS interface] at a time.
Keep the addresses of the file control block (FCB) and record buffer
on the AVR. Read the FCB from Z80 memory on every transfer because
applications can change it between calls. A sequential read or write
with unchanged addresses takes one OUT and normally one IN. Other
calls send the function and just the operands it needs through DATA.
Native FAT has separate settings.

**Start standalone programs at user 0.** Retire the monitor's
`cpmuser` command. All user numbers on a FAT drive see the same files.
Programs can still change the user through BDOS and see the selected
number in directory entries. Use separate drives for separate files.

**Discover hardware once at boot.** One [SYSINFO reply][SYSINFO layout]
describes reachable services, serial routing and baud rates, reserved
SPI selects and all seven disk slots. A small program can stop after
identification. RomWBW can copy disk records straight into its device
table, preserving physical drive numbers across empty slots. Keep disk
mounts fixed for the session. Two different images can have identical
sizes and flags, and changing sector size under a running system can
corrupt data. End the session and relaunch RomWBW to change media.

**Keep serial traffic on the four ACIAs.** A terminal can check the
route before sending escape sequences that might end up in a file.
The monitor controls UART routing. SIMH handles reader and punch files,
real-time clock access, CPU speed and interrupts.

**Share one millisecond clock.** Native programs get a writable
stopwatch. RomWBW derives its 50 Hz ticks from uptime, so resetting
the stopwatch leaves system time alone.

**Restore guest SPI transfers.** Programs can exchange data with a
peripheral and use the remaining GPIO pins independently. Reserve the
chip selects so a GPIO write cannot activate a peripheral. Keep the
expander that controls the Z80 bus private to the firmware.

**Pause and resume safely.** Ctrl+] and debugger stops preserve the
[guest session][guest sessions], including file handles and pending
results. Exit or reset releases those resources. An older RomWBW ROM
would misread the new timer commands, so the monitor checks the ROM
before boot. The firmware, ROM, ZSDOS runtime, CP/NET clients and
native programs must ship together.

### What the earlier experiments established

On Rev 6, [reading a 12-byte mailbox][Rev 6 measurements] during an
existing DMA handoff took 26.6 µs, about as long as five extra port
writes. Passing a short list of arguments directly is promising.
Sending every BDOS field through the ports costs more. Earlier attempts
to cache BDOS inputs sometimes [returned the wrong data][mixed callers]
even when the call reported success. The new design isolates native
FAT from BDOS and gives one guest control of the BDOS settings.
The prototypes must still verify every change of file, buffer and
write protection.

[Preparing a native request once][prepared native loop] reduced the
median time for 260 reads from 194 to 181 ms. Writes took 305 ms either
way. Those measurements used the existing firmware. The new design
would reduce port accesses for 260 full reads from 2,340 to 526 compared
with the earlier proposal to send every argument on every call. That
77.5% reduction is a [calculation][native loops]. The speed of the new
interface on real media remains unknown.

### What the prototypes must settle

The design decisions above guide the prototypes. The exact command
assignments and implementation choices remain provisional. Use the
[experimental procedures] to answer these questions before committing
to revision 1.

| Question | Experiment and decision |
| --- | --- |
| Will file operations get faster? | Compare the stock library, prepared mailbox and new commands on reads, writes, copies and directory scans. Check fixed and changing buffers. Reject incorrect results or a repeatable sequential slowdown. |
| Do separate FCB and buffer settings save time? | Compare [BDOS builds] with fixed and changing addresses. Verify live FCB changes, partial setup, protection changes and both CP/NET requesters. |
| How much work should SYSINFO do up front? | Time short probes and full discovery. Compare a snapshot with incremental generation only where both give a consistent inventory. Check the resulting RomWBW driver size. |
| Is a faster timer interrupt worthwhile? | Measure drift and latency with the existing 100 Hz interrupt under load. Try 1 kHz if the measurements warrant it. Check serial and disk traffic. |
| Does SPI need a short exchange command? | Measure three-byte MCP3008 samples. Keep the general buffer transfer unless it limits sampling. |
| What does the design cost? | Compare AVR flash, static RAM, peak stack and guest and ROM sizes. Prefer the simpler, smaller implementation when results overlap. |

### What counts as complete

- Verify sequential FAT reads, writes and copies byte for byte, including
  partial blocks and injected errors. Compare native and CP/M throughput
  with stock on Rev 6. Pause and resume without losing or duplicating data.
- On the prepared card, RomWBW's `D` should show the usable disks and
  their write protection. `S` should show six boot labels without an I/O
  error. Boot `1.0` and `1.3`, copy files to and from CP/NET with PIP,
  and verify the contents.
- Check serial routes against actual attachments, verify timekeeping
  under load and confirm that SPI transfers leave GPIO, storage and
  the real-time clock working.
- Test the matched release from the packaged card. Confirm that the
  monitor and rebuilt clients report version mismatches clearly.

Start by [recording the baseline][baseline and comparison method].
Preserve the current binaries for comparison. Follow the
[implementation and acceptance] checklist through release. The
[completed DMA trials] retain the earlier results and raw measurements.

## Implementation details

Start with the [proposed commands] for revision 1. Compare each
change against the [current wire reference] and the measured baseline.

| Task | Where to look |
| --- | --- |
| Decode a command or resume a guest | [Protocol fundamentals], [guest sessions] |
| Migrate native programs or CP/M | [Native FAT and launch arguments], [BDOS interface] |
| Implement boot discovery and HBIOS drivers | [SYSINFO and RomWBW integration], [timer and RomWBW] |
| Restore peripheral access | [IOX and SPI] |
| Compare builds and verify the release | [Experimental procedures], [implementation and acceptance] |

### Starting point and dependencies

The firmware baseline is z80ctrl `9bec581` on `master` with RomWBW
`bf4ca64` on `z80ctrl`. Both commits were local at review time. The SIMH
cleanup is complete as a separate change. It makes idle return
immediately, reschedules active periodic interrupts when the period
changes, removes the guest handler wrapper and omits the simulator RTC
delay on z80ctrl. Preserve these behaviors and the physical RTC support
from `470977e`. The host integration suite now includes the
`zsdos-clock` scenario, which runs LDDS and checks for a ticking RTC.

At the start of planning, the control port draft and its index and
sidebar entries were uncommitted. The firmware and RomWBW worktrees
were clean. This plan incorporates the completed DMA study and its
four CSVs. Its earlier baselines belong to those builds alone.

The last stock Rev 6 build used 87,212 bytes of flash and 4,570 bytes of
static SRAM (ATmega1284P at 20 MHz, Atmel AVR platform 5.3.0, AVR GCC
7.3.0). This is the starting reference. Repeat the build before editing.
Host checks, all 13 guest binary comparisons, integration and
integration-all with a staged card passed. Both z80ctrl ROM configurations
and the generic SIMH ROM built successfully. These are results for the
SIMH cleanup. The new pair still needs implementation and validation,
including the physical-board measurements.

Keep the recent emulation feature consolidation. Any additional build
flag should control independently useful functionality and have a
meaningful size cost (at least 1 KiB of flash or 100 bytes of SRAM).

#### Resume from a fresh checkout

1. Keep the checkout containing this plan. Check `git status` and
   `git submodule status guest/RomWBW`. Initialize the [pinned fork]
   with `git submodule update --init guest/RomWBW`. A second machine
   needs access to the pinned commit in the fork. Check for changes
   since the baseline and record the actual revisions used for each run.
2. Before editing, [build Rev 6] and save the HEX, ELF, tool versions
   and size report under `scratch/`. Run `pio run -e host -t check`,
   [assemble and compare the guests] and run the [integration tests].
3. Set `Z80CTRL_SD_CARD_DIR` to a new absolute path under `scratch/`
   for **both** targets. [Stage the card] with `sd-card`, then
   [build the ROM and combo disk] with `romwbw`. Point `Z80CTRL_CARD`
   at the resulting card root for the [package tests]. Save that
   matched set for the stock runs and mismatch tests. Clear both
   overrides before building or testing a prototype. Use disposable
   copies on the board.
4. Record the [baseline measurements][baseline and comparison method].
   Start the [decoder checks] in mocks and replace the selector sweep
   before enabling the new commands. The [completed DMA trials] used
   local scripts. The four CSVs preserve the measurements.

#### Where to start in the source

Follow the [bus handoff][deferred bus work] and [handlers and mocks]
for the current implementation. Paths in the first three rows are
relative to `firmware/`.

| Change | Files to trace together |
| --- | --- |
| CTRL, DATA and deferred work | `lib/bus/io.c`, `lib/emulation/control.c`, `lib/emulation/dma.c`, `src/benchmark.c`, `test/control_mock_test.c` and [DMA tests]. |
| Pause, resume and replacement | `lib/bus/z80.c`, `src/z80.c`, `src/cli.c`, `src/cpm.c`, `lib/emulation/bdos/launch.c` and `lib/emulation/simh/image.c`. |
| Repeated file operations | [FatFs handler], `lib/emulation/fat/file.c`, `directory.c` and `path.c`, [bdos.c], [file engine] and `test/fat_mock_test.c`. |
| Guest callers | [Guest library], [CAT], [ZSDOS], [guest suites], host cases under `firmware/test/integration/` and board probes under `firmware/test/rev6/`. |
| RomWBW | Under `guest/RomWBW/Source/`, trace `HBIOS/` for boot, drivers and slice discovery and `CPNET/z80ctrl/` for both requesters. The RomWBW source links below identify files at the baseline revision. |

#### Local test resources

If continuing in the same checkout, `scratch/simh-compatibility/` holds
the previous build and integration logs and a staged card under
`card/`, including the old ROM, combo disk and guest binaries.
Preserve those for mismatch tests. Build the new card in a separate
location so incremental checks exercise the new clients.

The previous sandbox checks used PlatformIO at
`~/.platformio/penv/bin/pio`, with `PLATFORMIO_CORE_DIR` set to the
absolute path of `scratch/emulation-cleanup/pio`. Local tool builds
under `guest/build/assembler-check.*/` and `guest/build/commit-review.*/`
contain SjASMPlus and Clang respectively. See the [sandbox build
instructions] if those caches are missing.

### Protocol fundamentals

#### Which services belong on the native pair?

The [monitor's attach command] selects physical UARTs and files for each
direction of all four ACIAs. The [SIMH reader and punch] manage files on
ACIA1 and refuse to replace a UART connection. Programs still transfer
serial bytes through the ACIA ports at 10h–17h.

FEh cannot tell a guest which directions use a UART, a file or neither.
A file can report transmit-ready, so a terminal can use the [route query] to
find a bidirectional UART before sending terminal escape sequences.
Leave physical route changes to the monitor. No bundled guest needs
to replace a user's console or file attachment.

The [SIMH pseudo-device] already handles the RTC, CPU speed, interrupts,
console timing reports, wildcard searches and paper tape. Leave those
commands on FEh. The following native services have distinct uses.

| Native service | What the caller needs |
| --- | --- |
| SYSINFO header | Check the native protocol revision and available services before issuing commands. FEh command 06h identifies SIMH003 alone. |
| SYSINFO serial fields | Find the input source and output destination of each emulated ACIA without reading a character or sending a probe byte. |
| UPTIME_MS | RomWBW needs a 32-bit counter it can read across long gaps between polls. FEh command 00h prints the counter. Commands 19h and 1Ah reset and read a 16-bit stopwatch that wraps every 65.536 seconds. |
| GET_MS and SET_MS | A native program can load any 32-bit starting value and read it back as time advances, independently of HBIOS and the SIMH stopwatch. |
| SYS_GET_ARGS | Read the monitor's launch arguments, including the program name. FEh command 22h only points SIMH at a CP/M command tail. |
| Native FAT | Use file and directory handles, seek, transfer buffers and read metadata. FEh returns matching names and sets up ACIA1 file streams. |
| BDOS | Serve ZSDOS and CP/NET file requests. Preserve their clock functions and reply formats even with FEh disabled. Use FEh for direct RTC access. |
| SYSINFO disk records | Discover mounted units, capacity and write protection. The separate FDh controller returns a default parameter block even for an absent unit. |

GPIO and SPI have no FEh equivalent. Keep the timer units fixed at
milliseconds in revision 1. Omit TIMER_HZ and MS16. A caller can read the
low two bytes of UPTIME_MS and discard the rest with its next command.

#### Proposed command map

Keep CTRL at 05h and DATA at 06h by default, with the build-time
`CTRL_BASE` override. Both ports must fit in one enabled J4 quadrant.
Release 07h. Leave the 88-DISK, ACIAs, bank switch, FDh and FEh where they
are. A command number below is a byte written to CTRL. R and W count
DATA bytes from the guest's point of view.

Rewrite `Z8CTEST benchio` first. Sweeping 00h–FFh on CTRL can close
files or submit transfers using existing settings. The old PRG should
fail its 07h probe. Even if entered directly, its loop should stop at
01h when the echo check reads 53 (35h). Verify both cases in mocks. Replace
old test binaries before running on real media.

| Command (hex) | Name | DATA sequence |
| --- | --- | --- |
| 00 | CANCEL | None. Return to idle. |
| 01 | SYSINFO | R53, identification, features, ACIA routes, baud rates, SPI masks and seven disk records. |
| 11 | GET_MS | R4, guest timer in milliseconds. |
| 12 | SET_MS | W4, set the guest timer on the fourth byte. |
| 13 | UPTIME_MS | R4, monotonic milliseconds for elapsed time and HBIOS. |
| 1B | SYS_GET_ARGS | W4 R4, destination and capacity, then status, count and required length. |
| 30–3F | Native FAT | [Direct requests] including SET_BUFFER and SET_LENGTH. |
| 40–43, 44–47 | READ, WRITE | R3, outcome and optional count. Low two opcode bits select the file. |
| 48–4B | CLOSE | R1, status. Low two bits select the file. |
| 4C–4D, 4E–4F | READDIR, CLOSEDIR | R1, outcome. Low bit selects the directory. |
| 50 | BDOS_CALL | W1 for the function, then W0–2 R3 as defined by the [BDOS interface]. |
| 51 | BDOS_SET_FCB | W2, address of the live file control block. |
| 52 | BDOS_SET_DMA | W2, address of the record or directory buffer. |
| 54, 55 | BDOS_READ, BDOS_WRITE | R3, sequential record result. |
| 56, 57 | BDOS_READ_RANDOM, BDOS_WRITE_RANDOM | R3, random record result. |
| 60 | SPI_XFER | W4 R1, selection, length and buffer address, then status. |
| 88–BF | IOX1–7 | Eight commands per chip, R1 or W1. |

Leave 02h–10h, 14h–1Ah and 1Ch–2Fh unassigned. Reserve 53h for
a future BDOS record count, 58h–5Fh for BDOS and 61h–6Fh for SPI.
Leave 80h–87h invalid for IOX0.
Keep 70h–7Fh and C0h–FFh unassigned. Command values never shift with
build options.

**Probe before use.** Issue SYSINFO and expect CTRL = 53 (35h). Check
the first three DATA bytes against `5A 38 01`. A caller that reads
just the signature should see 50 bytes left.
Reject a wrong count, floating FFh, the old selector echo or an unknown
revision before issuing commands with side effects. Read only the fields
needed. A new CTRL write discards the suffix. Probe once at startup,
outside the record loop. See the [SYSINFO layout].

#### Control and data

The Z80 supplies the command with one OUT to CTRL. Every CTRL write,
including a repeat of the same command, discards the previous cursor,
unread reply and uncommitted operands. It starts the new command at byte
zero. DATA values always belong to the selected command, even when they
match an opcode. Multi-byte integers are little-endian. Decode only the
low eight address bits because block I/O changes B.

- IN from CTRL returns the number of DATA bytes still due. It never
  advances the cursor, samples the timer or touches an expander. Count
  **all** remaining writes and reads in a fixed request. For SYSINFO the
  initial count is 53, then 35 after the header and zero after the
  seventh disk record. For W4 R1 the count starts at five, falls to
  one after the last write and reaches zero on the status read.
  BDOS_CALL has two phases. CTRL initially reports one function byte.
  After that OUT it reports the remaining operands plus three reply
  bytes. The command defines the direction except for bidirectional GPIO.
  Limit streams to 255 total bytes. On a Z80, B = 0 means 256
  iterations, so check for zero before starting a block I/O loop.
- A valid DATA access advances once. Finish at zero and stay idle.
  An idle or wrong-direction read returns FFh. Ignore such writes.
  Neither advances the count. An unknown command cancels the old
  command and returns to idle. Reserve 00h as an explicit cancel.
  A disabled service with a defined error reply still consumes its
  operands and returns that error without accessing a guest buffer.
- Collect all operands before acting. The last valid DATA write commits
  a value or starts the requested operation exactly once. A new
  CTRL write discards an unread result but cannot undo an operation.
  Never repeat a write merely because its result was lost.
- Schedule [deferred bus work] on the final DATA write for requests
  with operands. For FAT operations without operands and dedicated
  BDOS record commands, the CTRL write itself starts the operation.
  Address and length setters only configure state. For a transfer the AVR
  acquires the bus, accesses the referenced data and finishes before
  the Z80 resumes. A DATA read consumes a staged reply. GPIO is the
  exception. Its first DATA access chooses the direction and samples
  or writes the register at that point.
  Before scheduling, initialize the reply to `FF 01 00` for BDOS
  and FFh followed by zeros for other services. A missed grant must
  never return a previous success. A zero count describes framing alone.
- One caller owns CTRL and DATA through the last byte it needs. Protect
  against interrupt handlers using the pair, including between iterations
  of `INIR` or `OTIR`. Preserve the caller's interrupt state. Keep the
  request, mapping and buffers valid through completion. Protect each
  setter through its final byte and the command through its last needed IN.
- Keep FDh and FEh independent of CTRL. Apply the [guest sessions]
  rules to all three interfaces.

#### Guest sessions

**Ctrl+] pauses the guest.** Treat the configured halt key like a
debugger stop in both hardware-clock and single-step execution. Finish
an I/O cycle already in progress exactly once. Resume with `run` or
`debug` without an address. Preserve the CPU mapping, partial commands,
unread replies, timer offset, open files and directory cursors, transfer
settings, BDOS state and launch context. Preserve pending FDh and
FEh operations, including a staged disk write awaiting its status IN.
Uptime continues while stopped.

**End the session** on normal program exit (including ZSDOS warm boot
to the monitor), Z80 reset or replacement by another guest. Discard
incomplete requests and unacknowledged FDh writes. Flush and close
guest resources, report cleanup failures, clear BDOS and native FAT
settings and release the RomWBW mount restrictions. A reset of the
FDh controller or a warm boot inside RomWBW keeps the session alive.

Separate suspension from teardown in `z80_run()` and the launchers.
Today the run loop resets the control ports and closes files on every
return. `run_prg()` borrows the monitor's argument tokens and the COM
launcher calls `bdos_finish()` on return. Keep the arguments in storage
that survives the next monitor command and retain the COM drive context.
Finish the previous session before loading a replacement. Keep the new
launcher's setup intact through its initial CPU reset. Check for file
conflicts while the monitor is active and measure the extra SRAM.

### Native FAT and launch arguments

#### Direct requests

Pass a path by its address. Configure a reusable buffer for file
transfers and bind a metadata destination to each directory cursor.
Keep DMA for paths, metadata and payloads. The AVR can adapt these
commands to the existing [FatFs operations] internally without reading
or writing a guest parameter block.

For example, MKDIR (3Bh) takes a path at 4000h. Write 3Bh to CTRL,
then 00h and 40h to DATA. CTRL counts 3, 2, 1. The high byte triggers
the handoff. The AVR reads the path from 4000h, checks it and calls
FatFs once. Read status from DATA. CTRL now reads zero. Abandoning the
command before the high byte must leave the directory unchanged.

#### Native operands and results

The table gives the complete DATA stream. Stop after the last result
needed. A new command discards the suffix. Addresses, file transfer
lengths and counts take two bytes. Positions, file sizes and free KiB
take four. Other fields take one unless marked. Path operands point
to NUL-terminated strings.

| Opcode (hex) | DATA writes in order | DATA reads in order | Sequence |
| --- | --- | --- | --- |
| 1B SYS_GET_ARGS | Destination, capacity (2) | Status, argc, required length (2) | W4 R4 |
| 30 OPEN | Path, mode | File handle or error, size | W3 R5 |
| 31 CLOSE_ALL | None | Cleanup status | R1 |
| 32 SET_BUFFER | Address | None | W2 |
| 33 SET_LENGTH | Requested byte count | None | W2 |
| 34 SEEK | Handle, absolute position | Status, actual position | W5 R5 |
| 35 TRUNC, 36 SYNC | Handle | Status | W1 R1 |
| 37 STAT | Path, record address or zero | Status | W4 R1 |
| 38 OPENDIR | Path, record address | Directory handle or error | W4 R1 |
| 39 CHMOD | Path, attributes, mask | Status | W4 R1 |
| 3A GETFREE | None | Status, free KiB, sectors per cluster (2) | R7 |
| 3B MKDIR, 3C UNLINK, 3E CHDIR | Path | Status | W2 R1 |
| 3D RENAME | Old path, new path | Status | W4 R1 |
| 3F GETCWD | Destination, capacity | Status, length excluding NUL | W3 R2 |
| 40–43 READ, 44–47 WRITE | None | Outcome, actual byte count | R3 |
| 48–4B CLOSE | None | Status | R1 |
| 4C–4D READDIR | None | Entry, end or error indication | R1 |
| 4E–4F CLOSEDIR | None | Status | R1 |
| 60 SPI_XFER | Selection, encoded length, buffer | Status | W4 R1 |

For ordinary FAT status, use 00h for success and the existing nonzero
FatFs errors for failure.
OPEN and OPENDIR return the handle directly on success. Encode their
errors as 80h OR the FatFs error so a guest can test bit 7. Check for
FFh (missed handoff) before decoding an open error. Zero unused fields
on failure. The first byte always belongs to this request. Check it
before continuing, especially after writes. Omit a global GET_STATUS
command that could lose an error on the next operation.

#### File transfers

Give each native program one buffer address and one requested length
shared by all four files. A sequential reader or writer can reuse both
settings for every full block. A copier can alternate reads and writes
on different handles without repeating the setup.

1. Issue SET_BUFFER and SET_LENGTH once, in either order. Each costs
   one CTRL OUT and two DATA OUTs. Starting a setter invalidates only
   that field. Commit it on the high byte. Abandoning a setter leaves
   transfers disabled until the missing field is set again.
2. Validate the handle before forming the opcode. Add 0–3 to 40h for
   READ, 44h for WRITE or 48h for CLOSE. Never mask an invalid handle
   into a valid one. Each file keeps its own position.
3. On READ or WRITE, require an open handle and both settings. Check
   the full span in the current guest mapping on every request. Accept
   an end exactly at 10000h. Reject wrap or missing settings with
   FR_INVALID_PARAMETER and a closed handle with FR_INVALID_OBJECT.
   In either case transfer zero bytes and leave the position unchanged.
4. Read the outcome. CTRL reports three bytes before the first IN,
   then two, one and zero as the guest consumes the reply. The last
   two bytes always hold the actual count, low byte first.

| First byte | Meaning | What the guest needs next |
| --- | --- | --- |
| 00h | Full success, including a zero-length request | Use the requested length. |
| FEh | Successful nonempty short read | Read the actual count. |
| FDh | EOF on a nonzero read | Stop. The count is zero. |
| FatFs error | Failure, possibly after a partial transfer | Read the count if needed. Account for bytes already transferred. |
| FFh | Missed bus grant | Report transport failure. The count is zero. |

For requests of 1–255 bytes, one extra IN gives the whole count. For
256 or more, consume both bytes when the count matters. A successful
full transfer of any size costs **one OUT and one IN**. On a read
error count only bytes delivered to guest RAM. On a write error count
all bytes accepted, including a partial final chunk. Any short write
is an error. Preserve the underlying error or use FR_DENIED when the
filesystem returned success with a short count. Never retry a failed
write automatically.

For a copy from handle 0 to handle 1, alternate 40h and 45h, checking
each outcome. A full block costs four IORQs. After FEh, set the length
to the actual count, write that tail once and finish. On FDh, finish
without writing an empty block. Check the destination's CLOSE result.
Restore the original length before reusing the buffer for a full block.

Only the file position advances automatically. Short reads, failures,
OPEN, CLOSE, SEEK, directory calls, BDOS and SPI leave both settings
intact. A routine that changes either setting must tell its caller or
restore it. Avoid a guest cache that silently assumes settings survived
another user of the pair. Clear validity on reset or normal guest exit
and preserve it on debugger suspension.

#### Directory scans and metadata

Use the existing [22-byte metadata record]. OPENDIR takes a nonzero
destination with room for the whole record. Keep that address with the
cursor until close. Nested scans can use distinct destinations. Check
the span in the current guest mapping before advancing the cursor.
READDIR takes one OUT and one IN.
Return 00h for an entry, FDh for end with an empty record, or an error.
Ignore the record on error. Release the address with the directory
handle and never reuse it implicitly on reopen.

STAT writes the same record once. A zero destination checks the path
without copying metadata. Callers needing size or attributes supply
the record. Drop the duplicate DATA results. Budget four bytes for
the two cursor addresses and four for the shared transfer settings
before validity flags, alignment or reuse of existing storage. Measure
the linked SRAM delta.

#### Other native calls

- Keep OPEN's file size and SEEK's actual position as optional suffixes.
  A caller can check a clipped seek without another request. Drop the
  position from READ and WRITE and size from TRUNC and SYNC. Defer
  TELL and SIZE until a client needs an independent query.
- GETFREE queries the single configured FAT volume. Read free KiB
  before the optional cluster size. GETCWD's one-byte capacity includes
  the terminator. The firmware path buffer holds 64 bytes including NUL.
  SYS_GET_ARGS retains its two-byte capacity and required length.
  Copy the program name and terminated strings. Return 00h on success
  or RANGE (02h) for insufficient capacity or a wrapping destination.
  In both cases return argc and the required length including all
  terminators. Never copy a partial result.
- Preserve path validation, access conflicts, disabled-service errors
  (FR_NOT_ENABLED for disabled FAT) and flush behavior. CLOSE_ALL
  attempts every open file in handle order, then every open directory
  in handle order. Release each handle
  even on failure. Return the first error, or 00h if all succeeded or
  none were open. Use individual SYNC or CLOSE to identify a failing file.
  Defer SD work even for commands without a guest buffer.
- Update guest wrappers and raw callers together. Return common results
  in registers and expose optional fields without forcing extra INs.
  Replace reads of `z8c_mb` and stack placements relying on its address.
  No argument, FAT or SPI request reserves a 12-byte area at FEF0h.

### BDOS interface

Replace the [installed BDOS service] in both clients and the AVR
together. There is no guest request block, result area, registration
command or implicit address at FEF0h. Keep CALL 5, the CP/NET packets
and the live CP/M data structures. DMA still moves FCBs, records and
directory entries. The AVR may assemble a local structure for the
existing [BDOS dispatcher][bdos.c] and [file engine].

#### Selection and ownership

One resident client owns BDOS until exit or reset. A standalone COM
uses ZSDOS. RomWBW uses the CP/NET requester for the active CP/M
version. A raw test such as CPNTEST runs as the sole owner. Independent
raw submissions between CALL 5 requests would change the selection
behind the resident client's back and are outside this interface.

| AVR setting | Initial value | How it changes |
| --- | --- | --- |
| FCB address | Unset | 51h followed by the low and high bytes. |
| DMA address | 0080h | 52h followed by the low and high bytes. ZSDOS function 26 selects the application buffer. |
| Default drive | A (0) | Commit a successful standalone drive selection. Prefer an explicit FCB drive. |
| Temporary read-only mask | 0 | The client sends the complete mask on changes. Combine it with actual drive protection. |
| Error mode | 0 standalone, 1 for CP/NET | ZSDOS function 45 supplies its mode. Preserve FCB interpretation and diagnostic suppression. |

These settings cost seven bytes before validity flags, alignment and
reuse. Measure the linked delta. A record is always 128 bytes in
revision 1. Native FAT setters, SYSINFO, SPI and unrelated calls leave
these settings alone. Preserve them when the guest pauses and restore
defaults at session end. Reinitialize the requester and its address
tracking on each network startup. A RomWBW warm boot alone leaves
the [guest session][guest sessions] intact.

Starting 51h or 52h invalidates only that address. CTRL counts 2, 1, 0.
Commit on receipt of the high byte. CANCEL or another CTRL write during
setup leaves that field unset. Canceling an unread reply preserves both
completed settings. Never acquire the bus for a setter. Track validity
separately so address 0000h is representable. Validate the actual spans
in the current mapping at use, including FCB writeback. Allow an end
exactly at 10000h. Reject missing fields or wrap before any I/O.

ZSDOS keeps the last selected FCB address separately from the DE saved
at CALL 5 entry. Compare only on FCB calls. Update the remembered
selection after a complete setter. Function 26 still keeps the local
DMA pointer for function 47, searches and timestamps. Test suppressing
redundant setters. SNIOS can select its resident reply FCB once and
change DMA when switching between incoming write data and outgoing
read data. Search packets can change both addresses. Keep a single
selection routine per client and invalidate its remembered addresses
on reinitialization. Never cache FCB contents on the AVR.

#### Record transfers

Check SYSINFO and the appropriate BDOS bit, then probe the service
once. Select the FCB and buffer as needed. Write a dedicated opcode
to CTRL and read the result from DATA. The CTRL write starts one
deferred transfer with no parameter or reply DMA.

| CTRL (hex) | BDOS function (decimal) | Operation |
| --- | ---: | --- |
| 54 | 20 | Sequential read |
| 55 | 21 | Sequential write |
| 56 | 33 | Random read |
| 57 | 34 | Random write |

For example, with an FCB at 2000h and buffer at 4000h, send 51h to
CTRL and `00 20` to DATA, then 52h and `00 40`. Send 54h twice, checking
each result. The second request reads the FCB updated by the first.
To move the buffer to 4080h, send 52h and `80 40` before the next 54h.
Neither address advances automatically. Reread the live 33-byte FCB
prefix for sequential requests and all 36 bytes for random requests.
Preserve extent transitions, application rewinds and legitimate
overlap between FCB fields and the data buffer.

Reserve 53h for BDOS_SET_COUNT. Leave it unassigned in revision 1.
CP/M 3 [function 44] selects 1–128 logical records of 128 bytes.
Standalone ZSDOS treats 44 as a no-op. Both installed [SNIOS requesters]
transfer one record per file packet and neither forwards 44. Revisit
a one-byte count only with a client that submits contiguous records.
Test span validation, FCB advancement, partial completion in H and
physical errors before enabling it. Keep the count independent of
native FAT's byte length.

#### General calls and results

For other operations write 50h to CTRL and the function to DATA.
Then supply the listed operands through DATA, low byte first for
words. The final OUT executes the call once. For example, a ZSDOS
open with the selected FCB takes 50h, decimal 15 and the user byte.
CTRL reports 1, 4, 3 after these writes, then 2, 1, 0 as the guest
reads the reply. A probe needs just 50h and FFh. Handle it without
a bus grant. Defer operations that access guest memory or storage.

Function numbers below are decimal unless marked. Preserve the
translations made by ZSDOS and SNIOS before dispatch. Use only the
dedicated commands for the four record functions above.

| Function on DATA | Further DATA writes | Inputs and effect |
| --- | --- | --- |
| FFh | None | Return BDOS revision 1 when available. |
| 13 | None | Reset disks and clear remembered FCB and DMA selections to their startup values. Restore default drive A. |
| 14, 101 | Drive (1) | Validate a zero-based drive. Only successful standalone 14 selects it. Preserve CP/NET geometry queries. |
| 15, 22 | Standalone user (1) for ZSDOS, none for CP/NET | Open or create using the selected FCB. |
| 16, 19, 23, 30, 35, 36, 99 | None | Use the selected FCB for close, delete, rename, attributes, size, random record or truncate. Keep standalone 36 local. |
| 17 | ZSDOS sends user (1). CP/NET sends user (1) then current drive (1). | Search First uses the selected FCB and DMA buffer. Preserve all-user and full directory scans. |
| 18 | CP/NET user (1) only | Search Next uses the saved cursor and selected DMA buffer. |
| 24, 27, 29 | None | Login vector, current drive validation for the allocation vector, or read-only vector. |
| 28 | Temporary mask (1) | Replace all eight temporary protection bits. |
| 37, 39 | Drive mask (2) | Reset or release selected drives. |
| 40 | None | Random write with zero fill using both selected addresses. |
| 45 | Mode (1) | Update standalone error mode. |
| 48, 98 | None | Flush or close cached files for CP/NET. |
| 80h, 81h, 105 | Clock address (2) | ZSDOS read or set, or CP/M 3 server read. Keep the existing clock formats. |
| 103 | Packed timestamp address (2) | Use the selected FCB and the four-byte FAT timestamp. Leave the application DMA address unchanged. |

Use the active launch context to choose the operand count even on
disabled builds. Never let the caller select the context. Reject
unknown functions with `FF 00 00` immediately
after the function byte. Local BDOS functions stay on the Z80. In
particular, standalone 98 and 99 translate to 80h and 81h. The CP/NET
table uses 98 and 99 for file operations.

Every call returns three bytes on DATA. The first two are the existing
little-endian result word. The third is the directory byte count
(0, 32 or 128), zero for other calls. A record caller normally needs
just the low byte, including 00h for success and 01h for EOF. Read the
high byte after FFh to distinguish a logical failure from an extended
error. Word results require both bytes. Read all three when the count
matters. The next CTRL write discards any suffix.

Return `FF 00 00` for a disabled service, including the probe. Use
`FF 01 00` for an unset required address, a wrapping transfer or a
missed grant. Stage that failure before dispatch. Publish a completed
reply before the Z80 resumes. Never retry an uncertain write. Keep the
existing operation-specific error mapping for filesystem failures.

#### User, drive and protection state

All users share each drive's FAT root. Retire `cpmuser`,
`bdos_initial_user` and the loader's write to FEF1h. Standalone user
selection and query (function 32, users 0–31) stay local to ZSDOS.
Pass the user for open, create and Search First. Preserve bound user
and monitor search-path flags in the FCB. Ordinary record transfers
need no user byte. Remove redundant user parameters from FAT lookups
where they only validated a range. Preserve [shared directory tests].

SNIOS validates user 0–15 and explicit drives 1–8 on ordinary file
packets before submitting them. Reject malformed packets with the
existing CP/NET error. Pass the search user through to the AVR.
Ordinary entries report that user. All-user scans report 0 once per
entry. A mismatched CP/NET Search Next must leave the match available.

Keep the client's temporary mask authoritative. Send function 28 with the
resulting mask after protection changes and after 13 or 37, before
another file operation. Respect ZSDOS's preserve-protection flag and
SNIOS's reset success checks. The AVR retains the old temporary mask
until the replacement arrives. Never clear physical or export
protection through this command. Apply mask and mode changes directly
on the last DATA write, without a bus grant. Check the reply before
using the new state. On successful function 13, invalidate the active
client's remembered addresses and restore the FCB, DMA and drive
defaults. Preserve the standalone 00FFh result indicating a submit
file. Function 37 leaves those selections intact. If reset fails,
stop file operations until reset and setup succeed. Keep the user
and error mode through disk reset.

#### ZSDOS runtime header

Keep the seven-byte file header. Bytes 0–3 are ASCII `Z8ZS`, byte 4
is 07h and bytes 5–6 give the little-endian payload load and entry
address. The revision change rejects runtimes that use port 07h.
Preserve the bootstrap at F0FDh, ZSDOS ID at F100h, CALL 5 entry at
F106h and BIOS vectors at FF00h. Validate the complete payload through
the last BIOS vector instead of using mailbox coverage as a size check.
Reject truncation, COM overlap and wrap using wide arithmetic.

Update `firmware/src/cpm.c`, `bdos/launch.c` and the bootstrap together.
Initialize the ZSDOS user to zero on cold boot. Probe SYSINFO and the
BDOS revision before the initial disk reset. Keep the default FCBs and
command tail intact. Remove the FEF0h reservation from both clients.
Check both CP/M versions and interrupt stack space before reclaiming
the HBIOS FEF0h–FEFFh region.

### SYSINFO and RomWBW integration

#### SYSINFO layout

RomWBW exposes system information through [HBIOS SYSGET] (B = F8h)
and the device drivers. `SYSINFO` in `std.asm` controls assembler
messages. The new SYSINFO command supplies the AVR data those drivers
need. Keep the existing HBIOS calls and register conventions.

Use one CTRL OUT and a fixed-length DATA stream. Offsets and lengths
below are decimal. Absent features never shift a field.

| Offset | Bytes | Contents |
| --- | ---: | --- |
| 0–2 | 3 | 5Ah 38h 01h, ASCII Z8 and protocol revision 1. |
| 3–4 | 2 | Feature bits, low byte first. |
| 5–8 | 4 | ACIA0–3 routes in unit order. |
| 9–10 | 2 | UART0 and UART1 baud codes in physical port order. |
| 11–17 | 7 | Reserved GPB pins for IOX1–7. Zero for a chip with no reserved selects. |
| 18–52 | 35 | Seven [disk records], five bytes per physical unit, including empty slots. |

Report usable services in byte 3. Require the corresponding build
feature for each bit, then apply these availability checks. Return zero
in bit 7 and byte 4. Keep all offsets fixed when bits are clear.

| Bit | Service | When to set it |
| --- | --- | --- |
| 0 | Native FAT | Native file operations are enabled on the pair. |
| 1 | Standalone BDOS | The active launch uses standalone ZSDOS. |
| 2 | CP/NET | Exported-drive BDOS is available outside a standalone launch. |
| 3 | HDSK | J4 enables FDh. Otherwise return seven empty records. |
| 4 | Floppy | J4 enables the 88-DISK register block. |
| 5 | SIMH pseudo-device | J4 enables FEh and `FEAT_SIMH_PSEUDO` is set. |
| 6 | Guest SPI | At least one valid header select is reserved and usable. |

Use the bus decoder's effective J4 mask. Controller availability is
independent of mounted media. Check disk records, BDOS revision and
the SIMH003 signature separately. When guest SPI is unavailable, return
seven zero masks and reject transfers without selecting a header.

#### Which callers need a separate command?

The guest library and CP/NET requester can stop after identification
or the feature word. `aciatest` needs the routes and an SPI program
needs the masks. Give them named offsets into the same reply. Drop the
proposed IDENTIFY, FEATURES, ACIA_ROUTES, SPI_MASKS, HDSK_INFO and
DISK_MASK opcodes.
BDOS clients select their own FCB and DMA addresses. Neither address
belongs in SYSINFO.
No bundled program needs a second disk inventory format.
Keep FDh transfers and the AltairZ80 parameter query for their existing
clients. Defer floppy metadata until a disk utility needs it.

Keep SYS_GET_ARGS and SPI_XFER separate. They transfer caller-specific
data. Keep the timer reads short because HBIOS polls frequently.
HBIOS already owns CPU type, memory banks, boot volume, installed
driver counts, tags and function pointers.

The AVR must serve a consistent reply even if the debugger stops
between bytes. Start with a snapshot of mutable fields on the command
OUT. Share storage with other streams and read constants from flash.
Never open files, access guest RAM or touch pending FDh or FEh requests
to answer SYSINFO. Compare the alternatives in [discovery and timing trials].

#### RTC detection

Use FEh for live CPU speed and RTC access. In z80ctrl builds, skip
SIMRTC entirely when bit 5 is clear. Otherwise verify SIMH003, read
the six-byte ZSDOS clock and validate the BCD date and time before
displaying it or registering the RTC. An all-zero reply or invalid
month means no usable clock. Boot without an RTC in that case.

#### ACIA routes and baud rates

Replace selector 15h and the proposed UART_PAIRS and UART_STATUS with
bytes 5–8. Each byte gives the input in the low nibble and output in
the high nibble. Both use the codes for the [ACIA endpoints].

| Code | Attachment |
| --- | --- |
| 0 | Detached |
| 1 | UART0 |
| 2 | UART1 |
| 3 | File, including a SIMH reader or punch |

At startup, the four route bytes are `11 00 00 00`. Connecting
ACIA1 to UART1 in both directions changes its byte to 22h. Redirecting
only its output to a file changes it to 32h. A terminal can scan all
four bytes for 11h or 22h and use the corresponding ACIA register pair.

Return FFh for each unit if J4 disables the ACIA range. A detached
unit may still have external hardware at its ports. Report attachments
even at file EOF. Read the two endpoint modes directly. Leave the ACIA
status, receive queues, file positions and FEh parser untouched.

For bytes 9–10, encode the rate accepted by `uart_init()` as the
five-bit [RomWBW baud code] (19h for 115200). Return FFh for an unknown
or unrepresentable rate. This is the configured rate. The AVR cannot
measure the peer's speed.

The [simple serial driver] currently returns a fixed SSERCFG for
CIOQUERY. In the z80ctrl builds, use ACIA0's route to select the UART
code for a bidirectional connection. Replace only bits 12–8 of SSERCFG
and preserve the framing and RTS bits. Return DE = FFFFh for a split,
file, detached, disabled or unknown configuration, which [DEVLIST]
displays as undefined. Keep the SSER console on 10h/11h. The route
bytes do not register four HBIOS character devices. Verify CIOQUERY
with UART0 and UART1 at different rates and ACIA0 routed to each.

Keep `aciatest loopback` self-contained. Replace its fixed-pair check
with a check for 11h and 22h at offsets 5 and 6 before exercising
the ACIAs. Keep the [redirected output test] and require that the file
stays empty. Verify IRQ, RTS and the returned byte with UART1 TX wired
to RX. In mocks, cover cross-connected UARTs, split routes, ACIA2 and
ACIA3, disabled ports and changes after SIMH attach and detach. Check
that bit 5 is set on stock firmware and clear with FEh disabled. Verify
that monitor attachments still appear in both builds.

#### ROM compatibility and mount lifetime

Require a matching control interface marker for both the default ROM
and an explicit path passed to `romwbw`. Check it before changing mounts
or loading the ROM. Reject missing, truncated or mismatched markers.
Print the filename, expected revision and the detected revision if
present. An old ROM reads separate timer selectors, so the old B/C
geometry check alone cannot make it safe to boot.

Proposed encoding for the two z80ctrl ROMs is `5A 38 43 49 01` (ASCII
`Z8CI` and revision 1) at file offsets 00FBh–00FFh. Both local builds
at `bf4ca64` have FFh padding there. Assert that the page-zero strings
end before the marker and the next page still starts at 0100h. Leave
the standard ROM signature, its reserved bytes and generic SIMH builds
unchanged. The ROM must still probe SYSINFO when run on older firmware.

At launch refresh automatic `/ROMWBW/HD0.IMG` through `HD6.IMG` mounts
and preserve manual overrides. Inspect B–H. Skip incompatible slots
with a diagnostic identifying the slot and geometry. Slot A stays
private to floppy boot. SYSINFO reports the resulting table without
rescanning the card or changing the selected drive.

Keep the mount table fixed throughout the RomWBW session, including
Ctrl+] and debugger stops. Allow listing mounts. Reject changes before
closing or replacing any image, including attempts through other
monitor commands. To change media, end the session with `reset`, change
the mounts and relaunch `romwbw`. A fresh launch rebuilds the inventory.
Same-size image replacements cannot be detected from capacity and flags.
Freezing the mounts also prevents a 512-byte request from resuming on
a 128-byte image.

#### Disk records

Record `n` starts at decimal offset `18 + 5 × n`. Its position identifies
physical FDh unit 0–6, corresponding to slots B–H. The AVR does the
geometry checks once so the Z80 registration loop can test a single bit.

| Record offset | Meaning |
| --- | --- |
| 0–3 | Usable 512-byte block count, little-endian. Zero if unavailable to RomWBW. |
| 4 | Bit 0 = usable by RomWBW, 1 = read-only, 2 = incompatible AltairZ80 geometry, 3 = capacity clipped. Other bits zero. |

Set bit 0 only for a mounted, validated raw HDSK with nonzero capacity
and an enabled FDh port. Divide the open file length by 512. Return
five zeros for an empty slot, floppy, rejected image, zero capacity
or unavailable controller. For an explicit 128-byte AltairZ80 mount
set only bit 2 and return zero capacity. Use the mount mode to
distinguish that disk from an 8 MiB raw image. For the prepared
49 MiB writable image, unit 0 returns `00 88 01 00 01`.

The [FDh controller] currently limits raw transfers to 8,192 tracks of
256 blocks, or 2,097,152 blocks (1 GiB). Mount accepts larger files.
Report the smaller of the file count and this limit and set bit 3 if
clipped. Share the limit with the transfer path. Test the last accessible
block and the first rejected one. Keep the existing transfer geometry,
status IN, cancellation of staged writes and file-bound checks.

#### Read directly into the HBIOS device table

Both z80ctrl configurations use [the HDSK driver]. Its two static
17-byte device data blocks (DDBs) assume 1 GiB apiece. Use seven
17-byte DDBs in physical order. This costs 85 additional table bytes
before any code savings. Keep generic SIMH builds unchanged.

1. At PREINIT, have one z80ctrl routine read and validate the 18-byte
   SYSINFO header with INIR. Use temporary storage such as the 32-byte
   HB_TMPBUF while the routine owns it. Expect 35 bytes left. Keep the
   console setting and feature bits needed later. Finish the stream
   before any timer read, diagnostic output or other use of CTRL.
   Reject a bad signature or count before using any DDB. If HDSK is
   disabled, cancel the suffix and skip HDSK registration. Keep the
   normal timer and console paths available on that valid configuration.
2. Read the remaining 35 bytes directly into the DDBs. In z80ctrl
   builds use the constant HDSK_IOBASE (FDh) for display, DIODEVICE,
   reset and transfers. Reuse the old I/O base byte at +16 for flags.
   This places each five-byte reply exactly at [DDB_DSKCAP] (+12)
   through +16. Start HL at the first capacity, C at DATA and DE at
   12. Repeat `LD B,5`, `INIR`, `ADD HL,DE` seven times with a separate
   loop counter. Check CTRL = 0 before accepting the table. No second
   inventory buffer, per-unit OUT or capacity conversion is needed.
3. At HDSK INIT, skip entries with bit 0 clear. Pass each usable DDB
   to DIO_ADDENT and save its assigned unit in DDB_UNIT. Keep the
   physical index in DDB_DEVNUM even across holes. HBIOS has 16 disk
   unit slots including MD and other drivers. Leave the registration
   and reporting paths below in HBIOS.
4. Use the boot inventory for DIOMEDIA and HDSK reset. Preserve FDh
   error recovery and report actual device errors. Skip SYSINFO on
   these calls, including the DIOMEDIA check inside EXT_SLICE. No
   per-unit refresh, second inventory or media generation field is
   needed while the mounts are fixed.

| RomWBW call | Source after discovery |
| --- | --- |
| SYSGET DIOCNT (F8h/10h) | E holds the count of all registered disks, including MD. |
| SYSGET DIOFN and DIOTAG (F8h/11h and F8h/13h) | HBIOS resolves the registered function and DDB pointers or builds a tag such as HDSK6 from the physical number. |
| DIODEVICE and DIOMEDIA | Return the HDSK type, physical unit and FDh base, then media status through the existing driver calls. |
| DIOCAP and DIOGEOM | HB_DSKCAP returns the count in DE:HL with BC = 512. HB_DSKGEOMLBA derives geometry from the same field. |

Use that capacity for the startup display and `EXT_SLICE`. Check full
LBAs before serializing the low three bytes on FDh, accounting for
the HBIOS bit 31 LBA marker. Show read-only media in the listing
without repurposing DIODEVICE attribute bits. Reject writes with
ERR_READONLY while retaining a usable device for reads. Keep the AVR
check as the final authority.

The staged combo image inspected on 2026-12-22 contains 51,380,224 bytes
(100,352 blocks, 49 MiB). Its type 2Eh partition starts at block 2,048
and advertises 1,048,576 blocks. The actual file holds six complete
16,384-block slices after the prefix. `hbios.asm` checks both the
partition and the device capacity. Verify that `invntslc.asm` stops at
the first out-of-range slice without issuing a failing sector read.
Check CP/M drive assignments after removal of the phantom disk. Capture
new `D`, `S` and boot transcripts for the [RomWBW guide].

Leave FDh command 04h available to the packaged AltairZ80 BIOSes.
It returns a 19-byte default DPB even for an absent unit. Treat it as
a geometry query. Changing the absence reply requires separate proof
that both installed BIOSes still enumerate and boot their disks.

#### Layout checks

On 2026-12-22 a host calculation checked the 53-byte layout against
RomWBW `bf4ca64` and the staged HD0.IMG. For all 128 combinations of
populated slots, copying five bytes at a stride of 17 preserved DDB
bytes 0–11 and put each record in the correct physical slot. The staged
image gave 100,352 blocks. The 32 baud constants in `std.asm` include
115200 at 19h. Firmware, assembled driver sizes and timings remain
to be tested.

### Timer and RomWBW

#### Share one millisecond clock

Use `timer_millis()` in `firmware/lib/avr/avr_timer.c` for native and
SIMH timing on both AVR families. Make it available even with
`FEAT_SIMH_PSEUDO=0`. Remove the separate 50 Hz counter, divider and
`mmc_set_timer_hook` plumbing. Use the same simulated clock in the
integration board.

Start with the existing 100 Hz interrupt. It adds 10 ms per interrupt
and the reader includes the fraction of the current period and a
pending interrupt. This already gives millisecond resolution and keeps
the SD timeout and performance counters in 10 ms units. See
[discovery and timing trials] for the 1 kHz alternative.

#### Native callers

Latch a coherent 32-bit value at the command OUT. CTRL then reads 4, 3,
2, 1, 0 as the caller consumes bytes. Repeating the command takes a new
snapshot. The proposed writable timer is a stopwatch. Initially GET_MS
equals UPTIME_MS. SET_MS stores the requested value minus the current
uptime at the fourth write, modulo 2³². Writing zero starts a new
interval. Clear the offset on Z80 reset and normal guest exit. Uptime,
SIMH deadlines, SD timeouts, the RTC and HBIOS time keep advancing.

With exclusive use of the pair, a guest can set and sample the timer
using a four-byte little-endian buffer.

```asm
        ld      hl, value
        ld      bc, 0406h       ; B = 4, C = DATA
        ld      a, 12h          ; SET_MS
        out     (05h), a
        otir
        ld      hl, sample
        ld      bc, 0406h
        ld      a, 11h          ; GET_MS
        out     (05h), a
        inir
```

Check HL advances by four and B and CTRL finish at zero for each
transfer. Update `ticks.asm` and the MBASIC example to reissue the
command for each sample. One byte wraps in 256 ms. For a one-second
wait read at least the low **two** bytes and compare the unsigned
difference modulo 65,536 with 1,000. The next OUT discards unread bytes.

#### RomWBW callers

In both z80ctrl configurations, finish the shared SYSINFO read before
sampling at PREINIT in `Source/HBIOS/z8ctmr.asm`. Require revision 1.
On a mismatch stop before time-dependent code and report the error
through early console output. Read UPTIME_MS
with one OUT and four INs into DE:HL, preserving BC. Compare with INIR into
a buffer. Keep HBIOS polled with interrupts disabled. Its frequency
result in C is one byte, so retain `TICKFREQ = 50`.

1. Save the last raw sample and a remainder of 0–19 ms. Compute the
   unsigned 32-bit elapsed milliseconds across wrap. Sample at least
   once per 49.7 days. Divide the delta by 20, add the saved remainder
   to the new remainder and carry a whole tick when needed. Dividing
   first avoids overflow near 2³². Never round each poll independently.
2. Feed whole ticks to the existing tick and seconds accumulation.
   Keep the 50 Hz fraction returned by `SYS_GETSECS`. Update elapsed
   time before either setter. `SYS_SETTIMER` changes only ticks and
   `SYS_SETSECS` changes only seconds. Neither writes SET_MS.
3. Verify 19 + 1 ms yields one tick, 1,000 one-ms polls yield 50 ticks
   and one second, and a sample crossing FFFFFFFFh behaves identically.
   Check independent setters, guest stopwatch resets, long gaps and
   `TIMER /Z` clearing seconds while ticks advance.

### IOX and SPI

#### Eight commands per external expander

Encode the chip, bank and register in CTRL. Use
`80h + 8 × chip + 4 × bank + register` for chips 1–7 and banks A = 0
and B = 1. One DATA read or write completes the command. This gives
independent byte access to all 14 banks without a persistent chip
selector or extra Z80 ports. Commands 80h–87h must always return to
idle without any SPI activity on behalf of the guest.

| Offset | Read | Write |
| --- | --- | --- |
| 0 DDR | Direction, 1 = output | Invert for IODIR. Preload outputs before enabling them. |
| 1 PIN | Sample GPIO | Write OLAT, including preloads for inputs. |
| 2 PULLUP | GPPU | Enable weak pull-ups for selected inputs. |
| 3 CONTROL | Input inversion mask | Use IPOL, one bit per pin, 1 = invert input. |

| Chip | Bank A | Bank B |
| --- | --- | --- |
| 1 (usual U2) | 88h–8Bh | 8Ch–8Fh |
| 2 (usual U3) | 90h–93h | 94h–97h |
| 3 | 98h–9Bh | 9Ch–9Fh |
| 4 | A0h–A3h | A4h–A7h |
| 5 | A8h–ABh | ACh–AFh |
| 6 | B0h–B3h | B4h–B7h |
| 7 | B8h–BBh | BCh–BFh |

For example, write 89h to CTRL and read DATA for U2 pins A0–A7.
On U3 the board labels the banks C and D. Keep a software copy of
output latches for bit updates because PIN reads actual levels. Preserve
`ioxrd` and `ioxwr` monitor syntax and use the same checked register
helpers for both interfaces.

Input inversion lets active-low buttons read as pressed when a bit is
set. Initialize it to zero. Never expose raw register addresses, IOCON,
BANK, SEQOP, HAEN, interrupt routing or any IOX0 register. Validate
the full chip number before masking or issuing SPI. Keep address zero
and its shadow private to the bus driver. Reading an absent chip is
an unreliable presence test.

#### Restore guest SPI

The AVR shares SPI between the SD card, expanders and optional DS1306.
The old guest transfer was removed in `5d40b1b`. Restore its in-place
exchange on the shared pair. Check SYSINFO bytes 11–17 for reserved
selects. Send 60h to CTRL and four bytes to DATA. The final byte
schedules a single DMA handoff. Read one status byte from DATA.

| DATA byte | Meaning |
| --- | --- |
| OUT 0 | Bits 0–2 are the U2 address (1, 3, 5 or 7). Bits 3–4 select SPI1–4 as 0–3, corresponding to GPB4–7. Bit 5 selects 156.25 kHz (0) or 10 MHz (1) on stock Rev 6. Bits 6–7 must be zero. |
| OUT 1 | Length 1–255, or zero for 256 bytes. |
| OUT 2–3 | Buffer address in mapped guest RAM, low byte first. Received bytes replace outgoing bytes. |
| IN 0 | 00h complete, 02h invalid selection or range, 04h unreserved header, FFh missed handoff. |

Validate reserved bits, chip, select and address wrap before touching
the header. Rejected requests leave the buffer unchanged. Success
means the AVR clocked the bytes. It cannot prove that a peripheral
answered. Use FFh as outgoing padding to clock a reply.

Use `IOX_SPI_MASKS` in chip order. Stock reserves no pins. Require zeros
for U3 and allow only GPB4–7 on U2. Force reserved pins to outputs with
latches high, pull-ups and inversion off at initialization and on every
monitor and guest GPIO write. The transfer handler alone can assert a
reserved select.

1. Copy the complete transmit buffer from guest RAM before selection.
   Memory access also uses SPI for IOX0. Measure the old 256-byte
   scratch buffer's peak stack cost and reuse safe workspace if available.
2. On the [Rev 2 board], lower one reserved latch via IOXCS, preserving
   other outputs. Releasing IOXCS selects AUXCS2. U1 gates the selected
   line to the header. Clock all bytes full duplex, mode 0, MSB first,
   under one continuous select.
3. Restore the expander speed, select IOXCS to release the header and
   raise the latch before writing the reply to guest RAM. Ensure every
   exit restores the bus. Never leave a select asserted across guest
   I/O, SD or RTC access. The DS1306 uses AUXCS1. The decoder idles on
   AUXCS2, so follow the [warm-reset checks] before attaching devices.

### Experimental procedures

#### Baseline and comparison method

Capture the [starting point] again before changing the AVR image.
Preserve the stock firmware, guest binaries, ROM and disk. Use the
same compiler, features, 10 MHz Z80, Rev 6 board, disposable SD card
and images throughout. Include a manual mount and a read-only copy
of HD0.IMG.

Run the [direct requests] and [BDOS builds] in mocks first. Bracket
each prototype with stock runs on the board. Include controls without
SD access. For real media report medians and ranges, including slow
samples. Record guest cycles, worst-case /WAIT, linked flash and
static SRAM deltas, peak stack watermark, HBIOS occupancy and guest
sizes. Check file contents after reopening.

Reject incorrect results or a reproducible sequential slowdown.
When results overlap, prefer the smaller, simpler implementation.
Record the formats selected, measurements and tradeoffs before
freezing revision 1.

#### Cost of direct operands

The [Rev 6 measurements] used 4,096 iterations at 10 MHz without SD
operations. They measured two different port decoders. Both included
the I/O cycles and /WAIT. Neither tested the proposed parser or the
extra instructions needed to load real operands.

| Work beyond the common command OUT | Time | Basis |
| --- | ---: | --- |
| One extra operand OUT | 4.7–5.4 µs | Measured |
| Two address OUTs | 9.4–10.8 µs | Estimate from the individual OUTs |
| Read a 12-byte mailbox during a handoff | 26.6 µs | Measured |
| Read it and write the three-byte BDOS reply | 43.7–43.9 µs | Measured |
| Read and return the native FAT mailbox | 49.1–49.3 µs | Measured |
| Native FAT mailbox plus two address OUTs | About 59–60 µs | Estimate |
| Empty DMA handoff | 22.7 µs | Measured |

Roughly five extra I/O cycles cost a mailbox read. Replacing the
explicitly addressed FAT request **and reply** puts the crossover near
10–12 accesses. The Z80 still pays for argument loads, saving registers
and reading results. OTIR setup can erase a saving on short requests.
Count the 22.7 µs only when the whole handoff goes away. A path pointer
still requires a bus grant. Changing the page of a buffer can also
change [expander traffic].

#### Native loop costs

The [prepared native loop] reduced the stock median for 260 reads
from 194 to 181 ms. Both write medians were 305 ms. Preparing one
request helped reads even with the mailbox. Recreate that control on
stock firmware by setting the handle and buffer address once, restoring
the requested count before each 07h submission and checking status and
actual count after each call. Rebuild the inputs if another call uses
the shared mailbox. The earlier port trials also reused operands but
still read status and both count bytes.

The superseded direct proposal sent a handle, address and length on
each transfer. It cost nine IORQs through the 16-bit count, including
the command OUT. The following counts include command OUTs and required
result INs. They exclude CTRL polls, open, close and terminal EOF.
Repeated rows start with the settings in place.

| Workload | Earlier direct proposal | Configured transfers |
| --- | ---: | ---: |
| First full read or write including setup | 9 | 8 |
| Repeat with both settings unchanged | 9 | 2 |
| Change only address or only length | 9 | 5 |
| Change both settings | 9 | 8 |
| Copy one full block with a shared buffer | 18 | 4 |
| 260 full reads including setup | 2,340 | 526 |
| Next directory entry after OPENDIR | 5 | 2 |

The 260-read loop saves 77.5% of port accesses against that proposal.
Five omitted OUTs and two omitted INs suggest roughly 33–37 µs saved
per repeated full transfer using the earlier decoder timings. Neither
figure predicts the elapsed-time gain over stock. Compare the installed
wrappers and the prepared mailbox with the new loop on Rev 6. Measure
setup, full blocks, tails, EOF, failures, sync and close separately.
Include both unchanged and moving buffers. Check the cost of reading
zero, one or two count bytes after the outcome.

Time sequential FAT reads and writes with fixed, moving and page-crossing
buffers. Compare 128-, 256- and 512-byte blocks and larger requests.
Use [CAT] with console output suppressed as one read workload. Include
two-handle copies with full and partial final blocks and scans of empty
and populated directories. Trace one OUT and one IN per full transfer
or directory entry and four IORQs per full copy block. Exclude initial
discovery from timed loops.

If measurements justify a mailbox for a native operation, evaluate a
record addressed on that request alone. Leave BDOS state intact.
The existing sizes are 12 bytes for FAT and eight for arguments. The
earlier SPI proposal used seven. Validate the actual span and overlaps
for each format. Select one wire format for each opcode before release.

#### BDOS submission cost

Compare stock, direct commands with both addresses explicitly set
on each record, and direct commands with only changed addresses sent.
Use the same guest dispatch paths in the two prototypes. The middle
build isolates the cost of comparing and retaining addresses. Keep
the stock [installed BDOS service] only as a baseline.

| Successful record with one status IN | Port operations |
| --- | ---: |
| Select both addresses and transfer | 8 |
| Change one address and transfer | 5 |
| Repeat with unchanged addresses | 2 |
| 260 repeats including initial selection of both addresses | 526 |

Stock uses a single OUT per record plus a mailbox read and RAM reply.
The [Rev 6 measurements] put those two memory transfers at 43.9 µs
and one status IN at 5.4 µs on the old decoder. The FCB, payload and
bus acquisition costs remain. Measure actual elapsed time and linked
sizes on the new pair. Include guest comparisons and address updates.

The [paired no-SD measurements] found 304.6 µs per stock fixed read
and 260.3 µs with a dedicated sequential entry and cached DMA update.
Changing both addresses cost 351.4 and 386.0 µs respectively. That
hybrid still used a full mailbox for some calls. Its [mixed callers]
failures explain why the new settings belong exclusively to one client
and native commands must leave them untouched. The [PIP traces] show
2,042 of 2,047 adjacent successful calls on the large CP/M 3 K: to K:
copy had identical inputs, even though the FCB contents changed.

Run fixed and moving buffers, repeated function 26, page crossings,
alternating FCBs, both addresses changing and installed PIP copies in
both directions. Report reads and writes separately. If alternating
addresses regress, compare supplying changed addresses directly with
the transfer in a prototype. Keep one production encoding for each
operation and resolve regressions before freezing revision 1.

#### Discovery and timing trials

Replace the selector sweep in `benchio` before enabling the new decoder.
With a prototype, repeat SYSINFO exactly 4,096 times. Check CTRL = 53
each time and discard the unread reply with the next command. Confirm
zero DMA callbacks. Report snapshot cost separately from old selector
timings. Measure a signature-only probe and a complete inventory.
Compare with latching one disk at a time only if the reply stays
consistent across debugger stops. Measure discovery code and data in
both z80ctrl ROM configurations.

Measure drift, read cost and interrupt latency during disk and SPI
traffic with the existing 100 Hz interrupt. If a true 1 kHz interrupt
improves timing, compare both implementations on Rev 6.

At 1 kHz increment by one, adjust pending-interrupt accounting, remove
interpolation and call `mmc_disk_timerproc` every tenth interrupt. Check
prescaler error, missed ticks, UART overruns and record throughput before
increasing interrupt frequency tenfold.

#### SPI sampling

Use SPI_XFER for MCP3008 sampling. A dedicated three-byte exchange
would take six writes and four reads, an estimated 46–52 µs before SPI
work. Reconsider it only if the buffer transfer limits sampling.

### Implementation and acceptance

1. **Establish the baseline.** Record the [proposed commands], counts
   and reset transitions as test vectors. Save the matching binaries
   and repeat the [baseline measurements][baseline and comparison method].
   Replace the unsafe selector sweep before testing the new decoder.
2. **Choose the formats.** Run the [experimental procedures] and record
   which prototypes pass. Resolve any slowdown or data mismatch before
   migrating callers.
3. **Implement the pair and migrate DMA together.** Pass the
   [decoder checks] and [session checks] for setup, execution, pause
   and reset.
4. **Migrate every caller.** Verify the [guest migration] on both sides
   of the interface. Run the [native acceptance checks] and
   [BDOS acceptance checks](#bdos-acceptance-checks).
5. **Exercise the timer, IOX and SPI.** Verify [timing and peripherals]
   in mocks and on Rev 6.
6. **Validate disk inventory.** Check [RomWBW discovery] on both
   configurations and preserve the AltairZ80 boot paths.
7. **Verify the matched release.** Check both [packaged clients] and
   compare sizes and timings with the baseline.
8. **Document and ship.** Update references, publish matching binaries
   together and verify [upgrade and rollback].

#### Decoder checks

Update the bus decoder, J4 and wrap assertions, `survey`, benchmark
classification, control parser and deferred dispatch. Retire port 07h,
SET_MB, the default mailbox and its relocation state.

Test all 256 opcodes with mocks and no real media. Cover reserved
gaps including 53h, wrong directions, repeated CTRL reads, opcode-valued
operands, disabled features and abandoned requests at each byte. Check
the two-phase count for 50h with zero, one and two extra operands.
Check zero handoffs for setters and probes and exactly one per valid
record transfer. Test grant failure after a successful write and
ensure no stale result or repeated write.

Check SYSINFO counts 53, 50, 35 and 0 after the OUT, signature,
header and final record respectively.
Compare SYSINFO with the active port decoder for every J4 setting that
exposes the pair. Include FDh and FEh compiled in but unreachable, no
reserved SPI headers and one valid reservation. Check the BDOS bits at each launch.

#### Session checks

- Stop with Ctrl+] and debugger breakpoints during setup, after a
  completed WRITE before its reply, and between reply bytes. Resume
  without an address. Verify the original reply, file position and
  contents with exactly one write. Repeat with a pending FDh write
  before status IN. A reset at that point must discard the write.
- Enter another monitor command while paused. Check SYS_GET_ARGS after
  resume, then repeat with a standalone COM and a CP/NET copy. Verify
  the user, drive, protection, FCB and DMA settings survive.
  Confirm cleanup on exit, reset and replacement, including releasing
  handles before the next program starts.
- Pause RomWBW and try unmounting a disk, swapping in a same-size
  image, changing sector geometry and filling a hole. Verify rejection
  leaves all mounted files and DDBs intact. Resume and read the original
  data. End the session, replace the image, relaunch and verify new
  contents even when the SYSINFO records are identical.

#### Guest migration

Update `guest/z80ctrl.asm`, `zsdos.asm`,
the monitor's matching Z8ZS runtime signature (revision 6 to 7),
timer and IOX examples, guest suites and embedded board probes.
Migrate `aciatest` to the [route query]. Check old and new guest binaries.

Check callers outside the guest build. Under `firmware/test/`,
`rev6/checks.py` embeds FAT_STAT_STUB and `run_disk_bench.py` embeds
CHMOD in `chmod_image()`. Replace the 07h writes and FEF0h result
reads together. Rebuild the HDSK_CREATOR bytes in `rev6/simh.py`
for both board tests and the disk benchmark. Confirm creation of an
8 MiB image, the initialized directory, file metadata and read-only
changes on disposable media. Update the `05-07 z80ctrl` survey checks
in `io_mock_test.c`, `integration/guests.py` and `rev6/checks.py`.

Change `Source/CPNET/z80ctrl/snios.asm` for both requesters. Check
SYSINFO and probe BDOS revision 1 with function FFh. Check the fixed
configuration table and relocation offsets in `mkndos3.py` against
the rebuilt SNIOS.SPR and NDOS3.COM. Replace every mailbox access,
including network reset, error and search paths. Check that a changed
FCB at the same resident address takes effect on the next request.

Test revision 7 with the seven-byte header and a complete BIOS table.
Reject revision 6, truncated and wrapping images. Retire `cpmuser`
from the CLI handler, command table, help, mocks and guides. Document
the change for scripts. Programs needing a nonzero user can set it
with function 32 after launch. Run CPNTEST as the sole BDOS owner.

Keep deliberate benchmark failure injection and FGETFREE timing.
Time GETFREE from the CTRL write through the required reply.
Exclude startup checks from timed loops. Update host and embedded
probes for dispatch on the CTRL write when there are no operands
and on the last DATA write otherwise.

#### BDOS acceptance checks

- Replace relocation tests with independent FCB and DMA setup, partial
  replacement and reset checks. Test exact fits at FFDFh for 33 bytes,
  FFDCh for 36 and FF80h for 128. Reject starts one byte higher.
  Check 0000h and FEF0h as ordinary addresses. Exercise bank changes,
  FCB rewinds, overlapping buffers and record and extent boundaries.
- Interleave native GETCWD, FAT transfers and SYSINFO between CALL 5
  reads. Verify the next record, FCB position and destination. Test
  function 103 and both clocks without changing DMA. Exercise all
  record commands, EOF, short directory replies, extended errors,
  abandoned reply suffixes and failed setters before writes.
- Start at user 0, select user 31, open and create files and verify
  S1, directory entries and access to the same files after switching
  back. Check explicit and default drives, failed selects, temporary
  and permanent protection, both reset policies and error modes.
- Test both SNIOS builds with invalid users, all-user scans, Search
  Next from another user, record reads and writes and alternating
  request and reply buffers. Switch from ZSDOS to RomWBW and back.
  Check for stale settings at launch, network restart and teardown.
  Trace one OUT and one IN on repeated successful sequential calls.

#### Native acceptance checks

Exercise every documented result, including abandoned reply suffixes.

- Verify independent setters, reversed setup order, incomplete
  replacements, zero length, wrapping buffers and changed bank mappings.
  Check that a failed setup cannot write through stale settings.
  Verify no handoff on setup and exactly one per valid transfer.
- For a 129-byte file and a 128-byte buffer, expect 00h, FEh with
  count 1, then FDh. Seek to zero and get another full block without
  restoring the length. Check CAT output across a split CRLF. Test
  counts in mocks at 255, 256 and 65,535, including a short read of 256 bytes
  whose low count byte is zero. Discard unread bytes with the next OUT.
- Inject a failure after 178 of 260 bytes written. Expect the error
  and count 178. Check partial reads, short writes, failed flushes,
  missed grants, invalid handles and disabled FAT. Reopen and compare
  copied data byte for byte. Verify no duplicated or stale tail.
- Exercise all four file handles and both directory cursors, exhaustion,
  close and reuse. Reject an invalid guest handle before forming an
  opcode. Check handle zero, encoded open errors and FFh. Inject multiple
  close errors and verify CLOSE_ALL returns the first, attempts every
  handle, frees all slots and succeeds on a second call. Interleave
  scans of several hundred entries with file copies. Check path and
  record bounds, directory end, STAT with and without a record,
  clipped SEEK and GETFREE field order.

#### Timing and peripherals

Test atomic reads across byte carries
and 32-bit wrap, partial writes interrupted at every byte, one-second
waits, operation without an RTC or FEh and independent HBIOS counters.
Cross the 65,536 ms boundary with both stopwatches running. Verify
that only the SIMH result wraps there. Set a nonzero native time and
reset the SIMH stopwatch separately. Neither may change the other
counter or HBIOS time. Check RTC registration with a valid clock,
an unavailable or malformed reply, a failed SIMH003 probe and FEh
disabled. Verify zero SIMRTC port accesses when bit 5 is clear.

Verify both banks of each IOX register with the SPI mock, including chip 0
rejection, absent chips, all reserved masks and warm reinitialization.
On hardware, use an external expander, A0–A1 loopback and a logic
analyzer for select pins. Follow the [IOX validation] procedure.

In mocks, verify 1, 255 and 256 bytes at both rates and no select
on invalid fields or address wrap. Restore the MCP3008 guest example
on U2 address 1, SPI1. Send `01 80 00` at the slow rate. Check one
select spanning 24 clocks, readings near 0 and 1023 with channel 0
at ground and reference respectively, then SD, GPIO and RTC access.

#### RomWBW discovery

Exercise empty, single, sparse (0 and 6),
high-only, manual, read-only, wrong geometry and oversized images.
Reject older and malformed ROMs before discovery, including explicit
filenames. Test both rebuilt ROMs against old firmware. Confirm
HBIOS maps each request to its original physical unit.

With only units 0 and 6, expect two additional disks beyond MD and
tags HDSK0 and HDSK6. Check SYSGET, CIOQUERY, DIODEVICE, DIOMEDIA,
DIOCAP and DIOGEOM through HBIOS. Trace one SYSINFO OUT at PREINIT
and none on DIOMEDIA, HDSK reset, slice scans or record I/O. Compare linked
discovery code and data sizes with the original driver in each ROM.

Check last-block reads, rejected writes and data readback. Boot both
z80ctrl ROM configurations, verify the generic SIMH build, and run
the packaged AltairZ80 CP/M 2.2 and 3 clients on FDh.

#### Packaged clients

Run Rev 6, host checks, guest assembly
and SjASMPlus comparison, integration and the [RomWBW boot tests].
Build the ROM and combo disk cleanly and incrementally. Verify both
installed clients and copies extracted from user 4 archives
`CPN12Z8C.LBR` and `CPN3Z8C.LBR`. Run integration-all on the
extracted release and [hardware validation] on Rev 6. Check discovery
and a real request for each service. Compare sequential ZSDOS reads
with fixed and moving buffers, both directions of PIP copies, and
port timings. Report signed flash and static SRAM deltas, peak stack,
HBIOS occupancy and guest sizes. Investigate any repeatable slowdown.

#### Upgrade and rollback

Update the port and guest references, examples,
monitor help, hardware setup, source map, test descriptions and
upgrade guide. Record the fork commit, update the submodule pin and
matching source links. Verify links, Doxygen and Pages. Package the
firmware, rebuilt PRGs, ZSDOS runtime, ROM and CP/NET clients together.
Explain how to replace clients on an existing disk without overwriting
user files. Test both upgrade directions on disposable images. Keep a
matched older set available for rollback.

## Completed DMA trials

**Historical evidence · 2026-12-21.** The commands, build instructions
and recommendations below describe experiments on z80ctrl `5d40b1b`
and RomWBW `0cc665f`. Stock firmware and both installed CP/NET
clients were restored and verified. Use the [implementation details]
for the current proposal. The earlier trials did not test this
combination of native file transfers and direct BDOS commands.

### Outcome of the earlier trials

**Keep the existing DMA protocol and stock ZSDOS.** Write 50h to port
07h for BDOS and read the reply from the mailbox. Keep 05h and 06h
for register I/O.
A 12-byte mailbox read costs 26.6 µs, about [five operand OUTs].
Sending nine operands and reading status took 53.5 µs, against 43.9 µs
for the mailbox read and reply combined. Cached commands saved more
time on fixed addresses, but [mixed callers] could get a successful
result with the wrong data.

#### How much does reading status on 07h save?

Compare the two builds with a dedicated ZSDOS entry for sequential I/O.
Both pack the same private context and supply the current FCB and DMA
addresses on every call. One uses 50h and reads the mailbox reply. The
other uses 51h or 52h and reads status on 07h. The stock row shows how
much of the total improvement came from guest code.

| Rev 6 build | Fixed read / write without SD, µs per call | 260 fixed reads, ms (range) | 260 moving-buffer reads, ms | ZSDOS occupied bytes vs stock |
| --- | ---: | ---: | ---: | ---: |
| Stock | 304.6 / 295.2 | 232 (232–235) | 245 | 0 |
| Guest only, separate timestamp entry | 297.4 / 287.8 | 231 (231–240) | 244 | −16 |
| Guest only, sequential entry | 294.7 / 285.2 | 230 (229–230) | 243 | +30 |
| Same entry strategy, smaller status firmware | 284.4 / 275.1 | 229 (227–229) | 242 | +82 |

These are medians from the [file trials] and [no-SD trials]. Against
the fast guest-only control, port status saved about 10 µs per call
without SD access. With files, the median saving was **1 ms per 260
reads** for both fixed and moving buffers, about 0.4%. The fixed-read
ranges overlap. The larger status build had a 227 ms fixed-read median
in three runs, at a cost of 292 extra flash bytes. The smaller build's
fixed-write median rose from 305 to 316 ms against the guest-only
control. SD stalls make the write results hard to rank.
[Installed PIP copies] showed no repeatable improvement on either CP/M
version, even with [counters] confirming use of the new commands.

The smaller extension adds 154 bytes of AVR flash, four bytes of
static SRAM, 52 occupied ZSDOS bytes over the fast guest-only control
and 75 resident bytes per CP/NET client. Both reply paths would need
support. Guests must probe for the extension and fall back on older
firmware. The AVR must distinguish the idle A5h signature from a pending
result, handle a second IN after FFh and discard abandoned replies.
These rules apply even with no cached operands. The measured file and
copy gains do not justify that extra protocol or the [code growth].

#### Guest-only options

- **Native FatFs.** In a loop that owns the mailbox, prepare the handle
  and buffer once and restore the requested count before each call.
  All five 260-record read trials fell from 194 to 181 ms (6.7%).
  Both write medians were 305 ms. The [CAT] example grew by four bytes.
  The timing excludes console output. Using this optimization in a
  program requires managing mailbox ownership and restoring the
  request if another caller uses it. The narrow read improvement
  was insufficient to justify those additional rules in guest code.
  Keep the standard FatFs wrappers.
- **ZSDOS.** Keep the stock submission routine. Packing the private
  fields and giving function 103 its own timestamp entry saved 70
  T-states per call. The median for 260 fixed reads improved by just
  1 ms (0.4%), within the observed run-to-run variation. The 16 bytes
  saved became padding in the same 3,645-byte image. The fastest
  guest-only build saved 2 ms over stock (0.9%) but duplicated mailbox
  setup and added 30 occupied bytes. Neither gain warrants changing
  ZSDOS for this workload.

The [hybrid timings] and [hybrid sizes] include all variants. The
[alternatives], [run order] and [earlier measurements] document how
the experiments led to this recommendation.

### Original DMA proposal

After the [SIMH migration], the initial proposal was to replace the
mailbox with [HDSK]-style port writes, read status from the command
port and remove `SET_MB` and the FEF0h reservation. The first trials
used `5d40b1b` and RomWBW `0cc665f`. Mailbox removal is now set aside.
Keep every [BDOS and FatFs operation], native launch arguments and
byte registers. Leave FDh and FEh unchanged.

Require identical CALL 5 results, CP/NET packets and file contents.
Rank correct designs in this order.

1. Maximize speed on common operations, especially sequential reads and
   writes. Include the Z80 work, port accesses and AVR service time.
2. Reduce linked AVR flash and static SRAM. Report both separately.
3. Reduce Z80 code in the native library, ZSDOS and both CP/NET clients.
4. Prefer the simpler interface when the measurements are close.

Port count and the number of memory transfers are both negotiable.

### Alternatives tested

For BDOS functions 20 and 21 decimal, DE points to the file control
block (FCB). DMA is the address of the 128-byte record buffer. The
**context** is the user, default drive, read-only mask and error mode.
Stock [ZSDOS] copies the function, both addresses and context into the
active mailbox, writes 50h to 07h, then reads the result from guest RAM.

The hybrid builds kept all other BDOS operations, FatFs and launch
arguments on the [existing interface]. The last two rows show two ways
to handle a buffer change in the same repeat design.

| Build | What the guest sends on a successful sequential call | Advantage | Cost or failure |
| --- | --- | --- | --- |
| Stock | Full mailbox, 50h, mailbox reply | No saved operands on the AVR. Any address can change. | Rebuilds the request and transfers 12 bytes in and 3 back on every record. |
| Guest reuse | Same wire format. Update only fields that need changing. | Saves Z80 instructions without changing firmware. | Another caller can overwrite persistent fields. Restoring them may cost the saving. |
| Port status | Same mailbox inputs, dedicated read or write command, status IN | Removes the reply transfer without caching any operands. | Still reads 12 bytes. Must coexist with the A5h probe and return extended errors. |
| Both addresses | Command, DE, DMA, status IN | Handles changing files and buffers without comparing either address. | Four operand OUTs, address loads and saved context on the AVR. |
| FCB only | Command, DE, status IN | Handles changing FCBs for a fixed buffer. | Also saves DMA. A buffer change requires a full mailbox call. |
| Repeat | Command and status IN when DE and DMA are unchanged | Least port traffic for long runs. | Saves both addresses. Checking DE and tracking changes can consume the gain. Either address change needs a full call. |
| Repeat with DMA update | Same repeat, plus a command carrying DMA when only the buffer changes | Avoids a full call on a moving buffer. | Adds a command, two operand OUTs and state to update. A DE change still needs a full call. |

For the last four builds, **start with an ordinary 50h mailbox call**.
Capture the raw inputs before [bdos.c] resolves the user or overrides
the error mode. Retain them only on success. A change to any context
field requires a fresh mailbox call. The command selects read or write.
A full call on a change transfers that record once and starts a new
sequence. Never repeat the same write as a setup step. On every path
read the live 33-byte FCB in the current mapping and let the existing
[file engine] and AVR update CR, allocation and extent fields.

#### Estimated cost per successful record after setup

These are **transport estimates** from the [07h measurements], before
guest preparation, comparisons and any extra parser work. OUT counts
include the common command. Costs exclude that OUT, the shared bus
grant and record work. A full fallback costs the stock transfers plus
any checks already made.

| Path | OUTs | INs | Mailbox bytes read / written | Estimate |
| --- | ---: | ---: | ---: | ---: |
| Stock or guest reuse | 1 | 0 | 12 / 3 | 43.9 µs |
| Port status | 1 | 1 | 12 / 0 | 32.0 µs |
| Both addresses | 5 | 1 | 0 / 0 | 26.9 µs |
| FCB only or a DMA update | 3 | 1 | 0 / 0 | 16.1 µs |
| Unchanged repeat | 1 | 1 | 0 / 0 | 5.4 µs |

The estimate for port status adds a 26.6 µs read and a 5.4 µs IN.
The predicted saving of 11.9 µs per record was close to the 10 µs
measured with the refined guest dispatchers. Prototypes A and B added
14.8 µs of Z80 work per repeat even before external waits.

#### Port choices

The hybrid builds used the [existing three ports]. They shared 07h
between DMA commands and status. Prototype B moved operands to 04h,
which reduced the cost per byte but still left full requests over the
mailbox budget. It kept status on 07h.

Two layouts remained proposals. A separate result port would keep the
A5h signature unambiguous at the cost of another address, dispatch and
discovery. Combining DMA with byte I/O would free addresses but require
new rules for register selection and polling during DMA requests.

#### Native FatFs

The [FatFs handler] overwrites the requested length with the actual
count. The [guest library] normally rebuilds the request. The native
trial measured the cost of restoring just the count when the same
caller keeps the handle and buffer across consecutive requests.

### Benchmark run order

1. Build stock and the three mailbox-free prototypes. Measure the
   extra port accesses and memory transfers with paired callbacks,
   then time the [file loops]. Trace stock [PIP] on both CP/M slices.
2. On the same [Rev 6 test setup], run stock three times, then five
   runs each of packed, aliased, port status, both addresses, FCB only,
   repeat and DMA update. Finish with two more stock runs. Include
   the first record, check results and reopen each file for verification.
3. Run the two refined guest-only controls three times each. Compare
   stock and prepared native requests in five paired runs. Run the
   refined status, repeat and DMA-update dispatchers three times each.
   Measure guest instructions and I/O with the host model. Use the
   [compatibility cases] and mixed-caller tests to identify failures.
4. Measure the same dispatch paths without SD access in 4,096-call
   batches. Take a final stock control after the initial series. Test
   the smaller status firmware separately with three diagnostic
   batches and five file runs. Use ordinary builds for linked sizes.
5. Test both [SNIOS requesters] on the host for each hybrid protocol.
   Limit physical PIP comparisons to stock and the smaller status
   extension after the cached designs fail the mixed-caller tests.
   Use separate counter builds to verify dispatch and expander traffic.
   Repeat the CP/M 3 stock run after restoring the original clients.

In the [hybrid timings], each summary row gives the sample count in
`run`, the median in `elapsed_ms` and signed median differences in
milliseconds. Negative differences mean less elapsed time. The
`native` rows compare the two loops within the same program. Each PIP
iteration counts one payload record, even when K: to K: involves both
a read and a write. Host command counts include EOF. The board counters
cover successful records only.

### Exploratory results on 2026-12-21

These results cover stock firmware and the three mailbox-free
prototypes. Only the stock protocol ran PIP on hardware in this
first series. The hybrid results follow in the next section.

The [raw timings] cover the port tests, file loops and stock PIP
copies. The [PIP traces] pair host counts with board measurements.
The Rev 6 ran at 20 MHz with a 10 MHz Z80, the full I/O wait range
and the same disposable card. The stock HEX matched both the checkout
build and installed firmware. The original firmware was restored and
verified after testing.

#### What changed in the trials

These labels identify the earlier builds in the CSVs. All three
replaced 50h mailbox submission with port arguments. For native I/O,
42h selected the handle, buffer and length for 32h and 33h transfers.

| Build | How it worked | Tradeoff observed |
| --- | --- | --- |
| A, command first | Send command and operands on 07h, then read results there. Compare eight input bytes before using 51h or 52h. | One port for DMA. The Z80 comparison and ten OUTs on a miss made buffer changes expensive. |
| B, operands first | Send operands on 04h, command and status on 07h, extra results on 04h. Same comparison as A. | Cheaper operand OUTs and readable status, but needs another free port. Full calls still exceeded the mailbox budget. |
| C, persistent selections | Use 07h. Select context, DE and DMA independently with 53h, 54h and 55h. Check status for each. Retain selections across general calls and EOF. | Smaller penalty on a DMA change. Largest guest and AVR code, more state to invalidate. |

#### How many port accesses replace one DMA transfer?

**A 12-byte mailbox read costs about five extra OUTs on 07h.** A
record request already owns the bus. Adding the read at FEF0h costs
26.6 µs. Four operand OUTs and one status IN cost 26.9 µs. Both
versions need the command OUT, so it cancels. An unchanged repeat
adds only the status IN.

Removing both the request and the three-byte BDOS reply saves
43.9 µs in the same loop (43.7–44.2 µs). The combined cost is less
than the sum of the separate measurements because the reply leaves page FEh
selected for the next request. The nine-operand path exceeds that
budget even before comparing operands. Repeated calls must be common
enough to recover the setup cost.

With operands on 04h, the read costs about 5.6 OUTs. Four OUTs and
status cost 22.9 µs. Five plus status cost 27.8 µs. Changing
the high address twice added about 1.7 µs in the FCB control. Even
one more OUT would cost more than those two high bytes.

The table gives median differences in microseconds per request. A uses
07h for operands and results. B passes operands and extra results on
04h and keeps command and status on 07h.

| Added work | A (µs) | B (µs) |
| --- | ---: | ---: |
| One extra operand OUT | 5.4 | 4.7 |
| First status IN | 5.4 | 4.6 |
| One further result IN | 4.8 | 4.7 |
| Two operand OUTs and status | 16.1 | 13.7 |
| Four operand OUTs and status | 26.9 | 22.9 |
| Five operand OUTs and status | 32.2 | 27.8 |
| Nine operand OUTs and status | 53.5 | 46.4 |
| Nine operands via OTIR and status | 66.7 | 60.1 |
| Status and native 16-bit count | 14.9 | 14.2 |
| Read 12 bytes on the FCB page | 24.9 | 24.9 |
| Read 12 bytes before each record | 26.6 | 26.6 |
| Write three bytes after each record | 19.0 | 19.0 |
| Read and reply around each record | 43.9 | 43.7 |
| Read and reply around a native transfer | 49.1 | 49.3 |
| Schedule an empty DMA callback | 22.7 | 22.7 |
| Schedule DMA and read 12 bytes alone | 47.6 | 47.4 |

For each of three runs, a native guest timed 4,096 iterations per case
with the SIMH FEh millisecond timer. It checked the number of completed
callbacks and a sentinel on mailbox reads. One timer tick per batch is
0.24 µs per request. No SD operations ran inside the timed loops.
In the timing CSV, `minus_case` names the control in the same run.
`delta_us` is the difference per iteration.

- For port costs subtract the same command with no operands or results
  from the same run. Both commands schedule an empty DMA callback.
  Immediate OUTs reuse the accumulator, giving a lower bound on argument handling.
  The OTIR case includes loading HL and BC. Estimate the cost per
  additional OUT from nine versus one and per extra IN from seven
  versus one. The port figures include base I/O cycles and /WAIT.
- For memory costs use the same callback with and without each transfer.
  Each record request reads 33 bytes at 4040h, writes 128 at 4080h and
  writes CR at 4060h. The mailbox read precedes those calls and the
  reply at FEF7h follows them. The same-page control uses a mailbox
  at 40F0h with the FCB alone. The native control writes the record
  without the FCB and uses a 12-byte reply.
- The difference between the empty callback and a plain command
  includes scheduling, bus acquisition, the callback and release.
  Only count that saving if the entire DMA callback goes away.

#### File loops on Rev 6

Each entry gives median **read / write milliseconds** for 260 records
of 128 bytes (33,280 bytes per direction), five runs per build.
The order was three stock runs, five each of A, B and C, then two
more stock runs. The FEh timer included the first sequential request,
repeat checks, status and record number checks. The moving cases
included CALL 5 function 26 on each record. The timer excluded open,
close and a separate full readback after reopen. All bytes matched.
The host ran each guest against its matching firmware first.

Each record held its little-endian number (0–259) followed by 126
bytes of 5Ah. The two-file loop split even and odd numbers between
the files. The FCBs were at 4040h and 4140h.

| Loop | Mailbox | A | B | C |
| --- | ---: | ---: | ---: | ---: |
| CALL 5, FCB at 4040h and buffer at 4080h | 232 / 313 | 231 / 349 | 230 / 335 | 230 / 338 |
| Buffer at 5000h | 233 / 320 | 231 / 327 | 231 / 313 | 231 / 327 |
| Buffer at 5081h, crosses page | 236 / 314 | 234 / 341 | 234 / 329 | 234 / 329 |
| Alternate 5000h and 5100h every record | 245 / 317 | 264 / 329 | 261 / 320 | 251 / 333 |
| Alternate both files and buffers | 555 / 1,571 | 572 / 1,573 | 584 / 1,567 | 570 / 1,586 |
| Native FatFs, fixed 5000h | 193 / 331 | 175 / 351 | 175 / 324 | 176 / 351 |

Fixed BDOS reads improved by only 1–2 ms. With a new buffer every
record A lost 19 ms (+7.8%), B lost 16 ms (+6.5%) and C lost 6 ms
(+2.4%). The moving reads ranged from 244–246 ms on stock, 263–264
on A, 261–262 on B and 251–253 on C. Writes varied too much to rank
the transports. Even stock same-page writes ranged from 302 to
2,077 ms. Keep the slow samples in the report.

The stock native wrapper clears and fills the mailbox on every call.
Reusing a prepared mailbox brought stock to **178 / 310 ms**. It is
safe in this loop because each transfer returned the full requested
length. Restore the requested count after a short transfer. All native
loops checked status and the 16-bit count and skipped the position.
Much of the native read gain came from preparing the request once.

#### PIP and the expander

The packaged CP/M 2.2 and banked CP/M 3 clients ran on the host with
the stock mailbox. PIP copied 130 records from K: to A:, back to K:
and between files on K:. A second K: to K: copy used 1,024 records.
Each output matched its source. Across both slices the trace captured
5,136 successful sequential calls.

| Copy | Adjacent successes with identical inputs, slice 0 | Slice 3 |
| --- | ---: | ---: |
| K: to A: or A: to K:, each | 129/129 | 129/129 |
| K: to K:, 130 records | 258/259 | 258/259 |
| K: to K:, 1,024 records | 2,038/2,047 | 2,042/2,047 |

All nine input bytes matched on those pairs, including the function.
They were consecutive BDOS calls. The large copies alternated batches
of up to 255 or 369 records. The two files used the **same FCB address**
within each slice. No adjacent pair had identical 33-byte FCB contents.
This favors reusing operands while rereading the FCB on every call.

On both slices 130 reads needed 651 guest memory calls and 651 page
spans. The FCB and destination shared a page. The 130 writes needed
780 calls and 910 spans. Every incoming write buffer crossed a page.

On a separate Rev 6 run, counters in the expander driver recorded
GPIO write frames after the shadow check, from the mailbox read through
the reply. They exclude bus direction changes and failed or EOF calls.
Both slices gave the same counts and both round trips matched.

| Successful records per slice | GPIO write frames | Frames carrying A8–A15 |
| --- | ---: | ---: |
| 130 reads | 1,302 | 260 |
| 130 writes | 1,690 | 650 |

These counts match the address changes within the traced requests.
The preceding reply already left the mailbox page selected. A frame
that sets both the address and /MREQ counts once in each column.

Stock Rev 6 ran three 16,640-byte round trips per slice on the installed
test card. Each return file matched the source byte for byte. These
are command-to-prompt times including PIP and disk I/O. The port
prototypes used standalone ZSDOS and native FatFs. They did not replace
the packaged CP/NET clients.

| Slice | Direction | Mean ms | Range ms | Bytes/s at mean |
| --- | --- | ---: | ---: | ---: |
| CP/M 2.2 | K: to A: | 3,915.7 | 3,908–3,922 | 4,250 |
| CP/M 2.2 | A: to K: | 3,656.2 | 3,653–3,662 | 4,551 |
| CP/M 3 | K: to A: | 3,076.2 | 3,067–3,081 | 5,409 |
| CP/M 3 | A: to K: | 2,538.1 | 2,480–2,620 | 6,556 |

Applying the isolated 43.9 µs saving to 130 successful records gives
about **5.7 ms** before paying for guest setup or status. A PIP copy
alone cannot reliably resolve that difference. Use the paired loops
to judge the transport and PIP to check the whole system.

#### Linked and assembled sizes

All Rev 6 builds used the same flags, features and AVR-GCC 7.3.0.
Static SRAM excludes stack and heap. The trial code converted requests
to the current handlers' structures and kept separate operand and
result arrays. The totals apply only to these prototypes.

| Build | Flash bytes (change) | Static SRAM bytes (change) | ZSDOS code change |
| --- | ---: | ---: | ---: |
| Mailbox | 88,556 | 4,662 | 0 |
| A | 89,250 (+694) | 4,692 (+30) | +136 |
| B | 89,240 (+684) | 4,691 (+29) | +136 |
| C | 89,310 (+754) | 4,692 (+30) | +223 |

SjASMPlus and z80asm agreed on all four 3,645-byte ZSDOS images. Padding
hid the growth. Replacing 12 mailbox bytes with 10 private bytes gave
net occupied increases of 134 bytes for A/B and 221 for C. This includes
fetching the initial user and bounding the error vector. The scratch
builds kept the revision 6 loader layout and required paired guests.
The native test probed the port. The mailbox-free trials stopped before
production discovery, feature variants, full reset and failure tests,
peak stack measurements or native library and CP/NET client sizing.

The host Z80 model timed CALL 5 through the next HALT fetch, including
base I/O cycles and excluding external waits and AVR service. A repeat
costs A/B 148 extra T-states, or 14.8 µs at 10 MHz, **before** the
additional wait for status. When combining these figures, add only the
wait time for instructions already counted by the Z80 model.

| Successful sequential call | Mailbox T-states | A/B | C |
| --- | ---: | ---: | ---: |
| First | 743 | 1,122 | 1,130 |
| Unchanged | 743 | 891 | 894 |
| Only DE changes | 743 | 1,180 | 1,018 |
| Only DMA changes | 743 | 1,238 | 1,030 |
| Both DE and DMA change | 743 | 1,180 | 1,154 |

### Hybrid experiments on 2026-12-21

The new builds retained the general mailbox. The stock Rev 6 image
matched the previous 88,556-byte flash and 4,662-byte static SRAM
baseline exactly (SHA-256
`35448d57d3b314d6afb1772bb9b4786c9511cd0de9f10fd8b1f4a48fa0c03063`).
The builds use the same source revisions and AVR-GCC 7.3.0 flags as
the first series. Trial sources, scripts and logs are under
`scratch/dma-hybrid/`. Its `build.py` generates the initial paired
firmware and guests, `lean.py` and `packed_simple.py` generate the
shorter dispatch paths, and `status_lite.py` builds the final stateless
firmware. `board.py`, `phase2.py` and `nosd_run.py` drive the verified
record loops. `cycles.c`, `suites.py`, `ownership.py`, `ownro.py`,
`overlap.py` and `timeout.py` contain the host checks. The `snios.py`,
`piphost.py`, `pipboard.py` and `count_lite.py` scripts test and
instrument the requesters. `report.py` regenerates both hybrid CSVs
and `tables.py` regenerates the summary tables. The [hybrid timings]
and [hybrid sizes] record the measurements.

The guest-only packed build reorders private user, drive, protection
and error-mode bytes to copy them with two word stores. It retains
the original authoritative private state. The reuse build instead
aliases those fields and the addresses to the live mailbox. Its
mixed native FatFs and BDOS suite fails with a drive error because
native calls overwrite the stored inputs. Directly clearing that
mailbox also changes the application's DMA pointer from 0080h to
0000h. This disqualifies unprotected aliasing of persistent state.

The five hybrid protocols use 07h for DMA. A 7Eh command returns
D2h once to a new guest. An ordinary 50h request keeps its original
mailbox reply. New 51h and 52h commands perform sequential reads and
writes with the input method chosen for that build. For the DMA-update
build, 53h and 54h carry just the replacement buffer address.
Old firmware ignores the extension probe, and new guests use the
ordinary path in that case. This is a trial encoding shared by the
matched binaries. It is unsuitable for distinguishing the five
different experimental builds.

The first host checks completed with these results.

- Stock, packed and all five hybrid builds passed the 13-case
  BDOSTEST suite. The aliased reuse build failed.
- Both firmware/guest version mismatches passed the file loops for
  each extension. Framing tests exercised discovery, mailbox
  relocation, partial new commands and unselected requests.
- A mock skipped the scheduled DMA callback to model a bus grant
  failure. All five variants returned 01FFh rather than a previous
  success. Builds with BDOS disabled rejected the extension.
- The eight initial builds and the four refined sequential entries
  returned identical results and all 36 FCB bytes for 5,469 traced
  sequential operations per build.
  The smaller stateless firmware also matched stock for a rewound
  FCB, an overlapping record buffer and an address-wrap failure.
  Each host workload checked reopened file contents.
- Matched SNIOS.SPR and NDOS3.COM files were assembled with RMAC and
  LINK. Both packaged CP/M slices completed all four PIP copies,
  including 1,024 records K: to K:, for every hybrid build.
  Host counters confirmed actual new commands and full fallbacks.

#### Mixed callers

Two standalone programs establish a sequential read sequence, then
perform another raw request before the next CALL 5 read. One calls
native GETCWD. The other submits a successful ordinary BDOS read
using a different FCB and buffer. The second CALL 5 read must return
the next record of the first file in its original buffer.

| Build | After native GETCWD | After raw BDOS read |
| --- | --- | --- |
| Stock, packed private state | Correct | Correct |
| Aliased mailbox state | Wrong data | Wrong data |
| Port status, private state | Correct | Correct |
| Both addresses | Disk error | Correct for the same context |
| FCB only | Disk error | Wrong buffer |
| Repeat, DMA update | Disk error | Success with wrong data or FCB |

A native request invalidates the AVR cache even when the ZSDOS client
still considers it valid. A successful legacy sequential request
can instead silently replace the cached selection. Passing both
addresses does not protect a saved user, drive or protection mask
from another caller. A second raw BDOS read with a different
temporary read-only mask made the subsequent ordinary write fail in
every cached build, including the one sending both addresses. A cache
would need an owner across calls and a way to reject stale requests
before doing any I/O. Retrying a write whose completion is uncertain
could duplicate it.

The eight initial builds, including stock, used the same 260-record
write and read loops. Two additional cases alternated just the FCB with
a fixed buffer, and called function 26 repeatedly with the same
buffer. Each build ran five times, including three stock runs
before and two after the candidates.

#### Shorter guest paths and native reuse

The initial hybrid builds shared the packed private-state code.
Two guest-only variants refined it independently. One gave function
103 a separate entry that loads the timestamp buffer, so ordinary
requests could load the DMA address without checking the function.
The other routed functions 20 and 21 to a dedicated handler. It stored
the FCB address directly from DE, skipping the reload from `arword`,
the call to `submit` and its timestamp check. Both variants rebuilt
the mailbox inputs on every call and read the same mailbox reply.

The refined hybrid builds probed for the extension at boot and installed
the sequential handlers in the CALL 5 table on success. This skipped
the general function check and repeated discovery check.
The first group ran five samples per case. These refinements ran three
samples per case before selecting the smaller stateless firmware.

| Guest build | First read (T) | Repeat (T) | New DE (T) | New DMA (T) |
| --- | ---: | ---: | ---: | ---: |
| Stock | 743 | 743 | 743 | 743 |
| Packed private state | 705 | 705 | 705 | 705 |
| Aliased mailbox | 559 | 559 | 559 | 559 |
| Port status | 800 | 800 | 800 | 800 |
| Both addresses | 974 | 753 | 753 | 753 |
| FCB only | 974 | 731 | 731 | 998 |
| Repeat | 974 | 747 | 1,036 | 1,060 |
| DMA update | 974 | 747 | 1,036 | 815 |
| Packed, separate stamp entry | 673 | 673 | 673 | 673 |
| Packed, sequential entry | 644 | 644 | 644 | 644 |
| Port status, sequential entry | 665 | 665 | 665 | 665 |
| Status, smaller firmware (same guest) | 665 | 665 | 665 | 665 |
| Repeat, sequential entry | 897 | 635 | 935 | 959 |
| DMA update, sequential entry | 897 | 635 | 935 | 703 |

These host T-states include CALL 5 dispatch and return, with the same
mock timing boundaries as the first experiments. Function 26 costs
450 T-states on stock, 466 if the cached builds compare and retain
an unchanged DMA address, and 510 when they mark a changed address.
The calls setting the user, protection and error mode ran through
the real guest setters. Firmware bus waits are measured separately.

For native FatFs the safe prepared loop restores the 128-byte count
before each transfer. This preserves BC and the status flags and
permits retrying after known short reads. It ran five times on stock
firmware. The read median fell from 194 to 181 ms per 260 records
(6.7% less elapsed time, 171.5 to 183.9 kB/s). The write medians were
both 305 ms. A CAT build using a prepared buffer grew from 1,191
to 1,195 bytes with both assemblers, and produced identical text
for a 129-byte mixed-line-ending input.

The native tests returned 128, 1 and 0 bytes from a 129-byte file,
with positions 128, 129 and 129. A seek to zero followed by another
read returned 128. Closed handles returned 09h and retained their
input count, as specified by the wire format. Read-only writes and
wrapping buffers returned the expected errors and zero counts. A
separate FatFs mock injected a disk error after 178 of 260 bytes
were written. The partial count and position were 178, and the
next explicitly requested 128-byte transfer advanced the position to
306. Production FatFs code was unchanged throughout these tests.

#### Hybrid Rev 6 file timings

Median read / write elapsed milliseconds for 260 records. The same
page, separate page, crossing and moving-buffer cases match the first
experiments. Alternating FCBs alone uses the same 5000h buffer. The
last case calls function 26 on every record with an unchanged address.
Each trial verified the reopened files. The [hybrid timings] also
include means, ranges, throughput and deltas from stock and both
safe packed controls. Writes sometimes stalled for more than a
second. Keep all samples when comparing means.

| Build | Samples | Same page | Separate page | Crossing | Moving DMA | Both move | Moving FCB | Same DMA set again |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Stock | 5 | 232 / 329 | 233 / 319 | 235 / 324 | 245 / 328 | 572 / 1573 | 563 / 1546 | 244 / 344 |
| Packed | 5 | 231 / 303 | 231 / 308 | 234 / 311 | 244 / 305 | 571 / 1537 | 563 / 1554 | 244 / 306 |
| Aliased mailbox | 5 | 229 / 319 | 229 / 307 | 233 / 309 | 242 / 297 | 572 / 1555 | 563 / 1531 | 242 / 303 |
| Port status | 5 | 232 / 305 | 232 / 306 | 235 / 323 | 245 / 306 | 574 / 1531 | 565 / 1585 | 245 / 307 |
| Both addresses | 5 | 229 / 329 | 230 / 311 | 233 / 306 | 242 / 313 | 571 / 1548 | 562 / 1532 | 242 / 322 |
| FCB only | 5 | 227 / 310 | 227 / 310 | 230 / 317 | 256 / 307 | 587 / 1550 | 560 / 1557 | 240 / 318 |
| Repeat | 5 | 225 / 308 | 225 / 308 | 228 / 308 | 258 / 307 | 588 / 1563 | 577 / 1542 | 238 / 315 |
| DMA update | 5 | 225 / 308 | 225 / 307 | 229 / 319 | 244 / 307 | 589 / 1558 | 578 / 1573 | 238 / 318 |
| Packed, separate stamp | 3 | 231 / 349 | 232 / 306 | 234 / 306 | 244 / 332 | 574 / 1543 | 564 / 1525 | 244 / 306 |
| Packed, sequential entry | 3 | 230 / 305 | 231 / 305 | 233 / 314 | 243 / 304 | 572 / 1530 | 563 / 1557 | 243 / 316 |
| Status, sequential entry | 3 | 227 / 339 | 228 / 331 | 230 / 342 | 240 / 326 | 549 / 1583 | 539 / 1567 | 240 / 325 |
| Repeat, sequential entry | 3 | 221 / 323 | 221 / 322 | 224 / 324 | 254 / 337 | 564 / 1622 | 552 / 1589 | 233 / 337 |
| DMA update, sequential entry | 3 | 220 / 363 | 222 / 319 | 224 / 320 | 239 / 322 | 563 / 1594 | 552 / 1615 | 234 / 360 |
| Status, smaller firmware | 5 | 229 / 316 | 230 / 308 | 232 / 306 | 242 / 322 | 575 / 1535 | 560 / 1568 | 242 / 318 |

#### Paired no-SD measurements

A diagnostic build substitutes a 33-byte FCB read, one 128-byte
transfer and a one-byte CR write for the FatFs record engine. The
same assembled CALL 5 guest, parser, bus acquisition and reply
path remain in use. Three 4,096-call batches per case, plus a final
stock control batch, include setup where applicable and return checks.
The changing-DMA cases call function 26 every record. Results are
median read / write microseconds per request. These images have different
code and static data, so use the ordinary file builds for size and
file throughput comparisons.

| Build | Samples | Fixed addresses | FCB changes | DMA changes | Both change |
| --- | ---: | ---: | ---: | ---: | ---: |
| Stock | 4 | 304.6 / 295.2 | 304.7 / 295.2 | 351.4 / 342.0 | 351.4 / 342.0 |
| Packed | 3 | 300.8 / 291.3 | 300.8 / 291.3 | 347.2 / 337.9 | 347.2 / 337.9 |
| Aliased mailbox | 3 | 285.6 / 276.1 | 285.6 / 276.1 | 332.5 / 323.0 | 332.5 / 323.0 |
| Port status | 3 | 297.6 / 288.3 | 297.6 / 288.3 | 344.5 / 335.0 | 344.7 / 335.2 |
| Both addresses | 3 | 290.5 / 281.2 | 291.3 / 282.0 | 337.4 / 327.9 | 338.4 / 329.1 |
| FCB only | 3 | 279.1 / 269.8 | 280.0 / 270.5 | 392.6 / 383.1 | 392.6 / 383.1 |
| Repeat | 3 | 270.8 / 261.2 | 342.8 / 333.3 | 398.7 / 389.2 | 396.0 / 386.5 |
| DMA update | 3 | 271.2 / 262.0 | 342.8 / 333.5 | 341.1 / 331.5 | 396.0 / 386.5 |
| Packed, separate stamp | 3 | 297.4 / 287.8 | 297.4 / 287.8 | 344.2 / 334.7 | 344.2 / 334.7 |
| Packed, sequential entry | 3 | 294.7 / 285.2 | 294.7 / 285.2 | 341.6 / 332.3 | 341.6 / 332.0 |
| Status, sequential entry | 3 | 283.9 / 274.7 | 284.2 / 274.7 | 331.1 / 321.5 | 331.1 / 321.5 |
| Repeat, sequential entry | 3 | 259.5 / 250.2 | 333.0 / 323.5 | 387.9 / 378.4 | 386.0 / 376.7 |
| DMA update, sequential entry | 3 | 260.3 / 250.7 | 332.8 / 323.5 | 329.3 / 319.8 | 386.0 / 376.7 |
| Status, smaller firmware | 3 | 284.4 / 275.1 | 284.4 / 275.1 | 331.3 / 322.0 | 331.3 / 322.0 |

#### Memory usage

These linked images exclude diagnostics and counters. The stock
firmware hash matched the earlier baseline. Static SRAM excludes
stack and heap. ZSDOS occupied bytes include code and private
workspace and exclude padding. All binaries remain 3,645 bytes.
Both assemblers agreed for every variant. The SNIOS and NDOS3
columns give the resident client change relative to stock, before
the CP/M loader's allocation rounding. The shorter stateless firmware
reuses the stock BDOS handler and avoids a separate service frame.

| Build | AVR flash (delta) | Static SRAM (delta) | ZSDOS occupied delta | SNIOS / NDOS3 resident delta |
| --- | ---: | ---: | ---: | ---: |
| Stock | 88,556 (+0) | 4,662 (+0) | +0 | +0 / +0 |
| Packed | 88,556 (+0) | 4,662 (+0) | -11 | +0 / +0 |
| Aliased mailbox | 88,556 (+0) | 4,662 (+0) | -30 | +0 / +0 |
| Port status | 88,848 (+292) | 4,667 (+5) | +58 | +75 / +75 |
| Both addresses | 89,002 (+446) | 4,685 (+23) | +154 | +163 / +163 |
| FCB only | 88,990 (+434) | 4,683 (+21) | +163 | +171 / +171 |
| Repeat | 88,930 (+374) | 4,680 (+18) | +166 | +162 / +162 |
| DMA update | 89,012 (+456) | 4,683 (+21) | +188 | +184 / +184 |
| Packed, separate stamp | 88,556 (+0) | 4,662 (+0) | -16 | +0 / +0 |
| Packed, sequential entry | 88,556 (+0) | 4,662 (+0) | +30 | +0 / +0 |
| Status, sequential entry | 88,848 (+292) | 4,667 (+5) | +82 | +75 / +75 |
| Repeat, sequential entry | 88,930 (+374) | 4,680 (+18) | +153 | +162 / +162 |
| DMA update, sequential entry | 89,012 (+456) | 4,683 (+21) | +175 | +184 / +184 |
| Status, smaller firmware | 88,710 (+154) | 4,666 (+4) | +82 | +75 / +75 |

Disassembly shows the stock and smaller stateless handler both
allocate 62 local stack bytes and save the same registers. The
split service in the initial hybrid builds allocates 50 local
bytes in the service and 12 in its caller, with another call and
register-save frame. This bounds that part of the call path. Peak
stack including FatFs, interrupt frames, and other callers has not
been measured with a watermark.

#### Physical CP/NET copies

Command-to-prompt elapsed milliseconds for 130-record copies, plus
a single large copy on each boot slice. The status client kept the
general mailbox and used the sequential status commands. File
verification followed each batch. The installed stock client files
were backed up, restored and byte-verified.

| Build | Slice | K to A, mean ms (range) | A to K | K to K | 1,024-record K to K (one run) |
| --- | ---: | ---: | ---: | ---: | ---: |
| stock | 0 | 3,165.8 (3,154.6–3,187.7) | 2,591.7 (2,586.0–2,600.9) | 2,385.1 (2,381.0–2,388.3) | 7,092.1 |
| stock | 3 | 3,060.1 (3,044.7–3,071.1) | 2,526.6 (2,477.8–2,608.0) | 1,148.1 (1,137.2–1,158.8) | 4,814.9 |
| status_lite | 0 | 3,167.1 (3,156.5–3,182.5) | 2,607.1 (2,598.0–2,613.4) | 2,388.1 (2,388.0–2,388.3) | 7,133.4 |
| status_lite | 3 | 2,716.0 (2,288.6–3,560.0) | 1,619.6 (1,420.4–2,006.6) | 1,150.1 (1,147.3–1,155.4) | 4,922.1 |
| stock_post | 3 | 2,294.7 (2,279.7–2,307.1) | 1,430.1 (1,427.5–1,433.5) | 1,138.5 (1,124.7–1,150.5) | 4,855.5 |

The CP/M 2.2 copy means changed by at most 0.6%. CP/M 3 initially
appeared much faster on copies involving A:, while the 130-record
K: to K: means were within 2 ms. To check the unexpectedly large
change, we reran stock after byte-verifying the restored clients. The
`stock_post` control matched the mean of the last two status-only
local-disk copy times to within 5 ms, with much shorter elapsed times
than initial stock. All output files matched in every run. The cause of
the variation is unknown. Neither slice demonstrates a repeatable
PIP speedup. The 1,024-record copy has only one sample
per build and slice. Use the paired no-SD loops for resolving the
small record-level change.

### Compatibility checks for the trials

| Risk | Test and expected result |
| --- | --- |
| Legacy discovery | Old firmware ignores unknown commands. Detect support before using any extension. A5h alone proves only legacy support. Test old and new guests against both firmware versions and with BDOS disabled. Fall back to legacy calls when the extension is absent. Keep the BDOS revision probe and ordinary mailbox replies working. |
| Port ownership | Follow the [DMA tests]. Reads between `SET_MB` bytes must still return A5h. A scan must never start I/O. Test unread results, extra INs, an interrupt between bytes, a second caller, opcode values in addresses and interleaved 05h/06h access. Serialize each request through its last result. |
| Stale selection | Change each context field independently. Invalidate on unrelated requests, errors, EOF, reset, exit, mailbox relocation or lost ownership. Reject unselected repeats before I/O. A partial replacement must never reuse the old address for a write. Preserve debugger stop/resume semantics. |
| Guest memory | Rewind CR, edit or replace the FCB at the same address, cross an extent, change banks and exercise overlap and address limits. Compare the FCB and data with stock. SNIOS reads into its reply and writes from the incoming packet. The FCB address alone cannot identify the file. |
| Stale result | Preset failure before [deferred bus work]. Inject a lost bus grant and a short write. Verify the guest cannot see a previous success. Never retry a write whose completion is uncertain. |
| Extended errors | Read the high byte after FFh. Preserve 00FFh for a miss and 01h for ordinary sequential EOF. Preserve CP/NET reason codes. Map a transport failure to 01FFh. Check that ZSDOS bounds the class before indexing its four error vectors. Two FFh reads must never cause a jump through an invalid vector. |

The first host cycle harness checked word results, EOF, 01FFh, a
malformed FFFFh reply, function 103 and C's failed selection. Those
mock checks do not establish recovery on the board. In particular,
the first harness changed private fields directly. The hybrid tests
used the CALL 5 setters for DMA, user, protection and error mode.

### Expander traffic on Rev 6

On [Rev 6], A8–A15 and the control signals occupy the two ports of the
same MCP23S17. The [expander driver] remembers output values. At the start
of a [memory transfer] it sends a changed high byte and asserts /MREQ in
one four-byte SPI frame. If the high byte already matches, it sends only
the three-byte control frame. Releasing /MREQ still costs another frame.
Crossing a 256-byte page requires another high byte within the transfer.

For example, the default FCB at 005Ch, its CR byte at 007Ch and
the buffer at 0080h–00FFh all fit on page zero. On a repeat,
the AVR can read the FCB, write the record and update CR without changing
the high byte between those accesses. A 128-byte buffer at 4081h crosses
a page even if the AVR makes only one call to copy it.

| Typical successful BDOS read, only CR changes | Guest memory calls | Bytes |
| --- | ---: | ---: |
| Current request, FCB, record, CR and reply | 5 | 177 |
| Mailbox request, FCB, record and CR, status via IN | 4 | 174 |
| Repeat with FCB, record and CR | 3 | 162 |

These counts follow from [bdos.c]. One bus grant covers all the calls.
The [earlier PIP traces] put the best possible saving from pairing two
same-page FCB writes at about 4.3 ms per 130-record copy.

#### Instrumented status-only CP/NET result

Each slice completed a separate 130-record round trip using the
smaller stateless firmware with the same post-shadow counters as
used for stock. All 130 successful reads and writes per slice used
the sequential status command. Both files matched. Counts exclude
bus direction changes and unsuccessful or EOF operations.

| Direction | Build | Memory calls | GPIO write frames | Frames carrying A8–A15 |
| --- | --- | ---: | ---: | ---: |
| Read | Stock | 651 | 1,302 | 260 |
| Read | Status | 521 | 1,172 | 519 |
| Write | Stock | 780 | 1,690 | 650 |
| Write | Status | 650 | 1,430 | 649 |

Removing the reply saves one memory call per record in both
directions. The read saves 130 GPIO frames and adds 259 high-byte
writes. The write saves 260 frames and one high-byte write. The
additional 130 read frames above twice the memory-call count
show one extra page crossing per record. The client layout grew
by 75 resident bytes, and eliminating the reply also changes
which page remains selected between records. Count actual frame
traffic and consider packet alignment when evaluating the final
client. Reducing memory calls alone does not guarantee fewer high
address writes.

### Verification and limitations

These are prototype results for `5d40b1b` and RomWBW `0cc665f`. The
trials used disposable images and temporary client installs. They
verified returned data, selected operations and file contents. They
did not establish byte-for-byte equality of every CP/NET packet or
measure peak stack use with a watermark. The Rev 6 build and host
checks passed. Missing Clang prevented the AVR header checks.

The decision completes all five benchmark stages. The alternatives
were evaluated against the original priorities using the measured
speed, linked AVR flash and static SRAM, guest size and interface
complexity. The original implementation proposal was dropped.
Production protocol compatibility, full packet equivalence, peak
stack watermarking and installed-package verification applied to
possible implementations and were deferred when those implementations
were declined. The guest-only trials also remain exploratory. There
are no outstanding implementation milestones or required follow-up
checks for the 2026-12-21 study.

[pinned fork]: ../../../../.gitmodules
[build Rev 6]: ../../firmware-build.md#build-rev-6
[assemble and compare the guests]: ../../../../guest/README.md#build-the-guest-software
[integration tests]: ../../host-integration.md#run-the-integration-tests
[stage the card]: ../../../../guest/README.md#stage-an-sd-card
[build the ROM and combo disk]: ../../romwbw-port.md#build-the-rom-and-disk-image
[package tests]: ../../host-integration.md#test-a-package-before-copying-it-to-a-card
[handlers and mocks]: ../../firmware-build.md#handlers-and-matching-tests
[guest suites]: ../../guest-tests.md#what-the-suites-check
[implementation details]: #implementation-details
[starting point]: #starting-point-and-dependencies
[protocol fundamentals]: #protocol-fundamentals
[native FAT and launch arguments]: #native-fat-and-launch-arguments
[SYSINFO and RomWBW integration]: #sysinfo-and-romwbw-integration
[timer and RomWBW]: #timer-and-romwbw
[IOX and SPI]: #iox-and-spi
[experimental procedures]: #experimental-procedures
[baseline and comparison method]: #baseline-and-comparison-method
[discovery and timing trials]: #discovery-and-timing-trials
[decoder checks]: #decoder-checks
[guest migration]: #guest-migration
[timing and peripherals]: #timing-and-peripherals
[RomWBW discovery]: #romwbw-discovery
[packaged clients]: #packaged-clients
[upgrade and rollback]: #upgrade-and-rollback
[current wire reference]: ../../../reference/dma-and-byte-io.md
[monitor's attach command]: ../../../reference/monitor-commands.md#serial-attachments
[SYSINFO layout]: #sysinfo-layout
[route query]: #acia-routes-and-baud-rates
[disk records]: #disk-records
[HBIOS SYSGET]: https://github.com/jblang/RomWBW/blob/bf4ca6412ec49bb2ab3a5baa6711b8fe6d1c13df/Source/HBIOS/hbios.asm#L6118
[RomWBW baud code]: https://github.com/jblang/RomWBW/blob/bf4ca6412ec49bb2ab3a5baa6711b8fe6d1c13df/Source/HBIOS/std.asm#L439
[simple serial driver]: https://github.com/jblang/RomWBW/blob/bf4ca6412ec49bb2ab3a5baa6711b8fe6d1c13df/Source/HBIOS/sser.asm#L146
[DEVLIST]: https://github.com/jblang/RomWBW/blob/bf4ca6412ec49bb2ab3a5baa6711b8fe6d1c13df/Source/Apps/devlist/devlist.asm#L277
[the HDSK driver]: https://github.com/jblang/RomWBW/blob/bf4ca6412ec49bb2ab3a5baa6711b8fe6d1c13df/Source/HBIOS/hdsk.asm
[DDB_DSKCAP]: https://github.com/jblang/RomWBW/blob/bf4ca6412ec49bb2ab3a5baa6711b8fe6d1c13df/Source/HBIOS/std.asm#L590
[ACIA endpoints]: ../../../../firmware/lib/emulation/simh/acia.h
[SIMH reader and punch]: ../../../reference/dma-and-byte-io.md#simh-files-and-paper-tape
[SIMH pseudo-device]: ../../../reference/dma-and-byte-io.md#simh-pseudo-device-feh
[redirected output test]: ../../../../firmware/test/integration/guests.py
[proposed commands]: #proposed-command-map
[direct requests]: #direct-requests
[guest sessions]: #guest-sessions
[session checks]: #session-checks
[file transfers]: #file-transfers
[native loops]: #native-loop-costs
[native acceptance checks]: #native-acceptance-checks
[prepared native loop]: #shorter-guest-paths-and-native-reuse
[BDOS interface]: #bdos-interface
[function 44]: https://bitsavers.org/pdf/digitalResearch/cpm_plus/CPM_Plus_Programmers_Guide_Apr83.pdf#page=138
[shared directory tests]: ../../../../firmware/test/bdos_files_mock_test.c
[BDOS builds]: #bdos-submission-cost
[implementation and acceptance]: #implementation-and-acceptance
[completed DMA trials]: #completed-dma-trials
[FatFs operations]: ../../../reference/dma-and-byte-io.md#native-fat-files-and-directories-0x300x41
[22-byte metadata record]: ../../../reference/dma-and-byte-io.md#path-and-directory-operations
[installed BDOS service]: ../../../reference/dma-and-byte-io.md#shared-bdos-service-0x50
[paired no-SD measurements]: #paired-no-sd-measurements
[expander traffic]: #expander-traffic-on-rev-6
[Rev 2 board]: ../../../hardware/io-expander.md#spi-connectors
[warm-reset checks]: ../../../hardware/io-expander.md#reserve-populated-spi-headers
[FDh controller]: ../../../reference/dma-and-byte-io.md#simh-hard-disk-controller-fdh
[RomWBW guide]: ../../../guides/romwbw.md#operating-systems-on-the-prepared-disk
[Rev 6 measurements]: #how-many-port-accesses-replace-one-dma-transfer
[IOX validation]: ../loose-ends/iox-hardware-validation.md
[RomWBW boot tests]: ../../romwbw-port.md#verify-a-change
[hardware validation]: ../../hardware-validation.md
[sandbox build instructions]: ../../agent-workflow.md#run-platformio-in-the-sandbox

[five operand OUTs]: #how-many-port-accesses-replace-one-dma-transfer
[mixed callers]: #mixed-callers
[file trials]: #hybrid-rev-6-file-timings
[no-SD trials]: #paired-no-sd-measurements
[installed PIP copies]: #physical-cpnet-copies
[counters]: #instrumented-status-only-cpnet-result
[code growth]: #memory-usage

[hybrid timings]: control-interface/hybrid-trials.csv
[hybrid sizes]: control-interface/hybrid-sizes.csv
[alternatives]: #alternatives-tested
[run order]: #benchmark-run-order
[earlier measurements]: #exploratory-results-on-2026-12-21
[compatibility cases]: #compatibility-checks-for-the-trials
[07h measurements]: #how-many-port-accesses-replace-one-dma-transfer
[file loops]: #file-loops-on-rev-6
[existing interface]: ../../../reference/dma-and-byte-io.md#make-a-dma-transaction
[SNIOS requesters]: ../../romwbw-port.md#cpnet-on-the-combo-disk
[PIP]: ../../hardware-validation.md#time-a-cpm-file-copy
[Rev 6 test setup]: ../../hardware-validation.md#run-the-checks
[DMA tests]: ../../../../firmware/test/dma_mock_test.c
[raw timings]: control-interface/trials.csv
[PIP traces]: control-interface/workloads.csv
[SIMH migration]: ../complete/firmware/simh-pseudo-device.md#retiring-redundant-dma-services
[BDOS and FatFs operation]: ../../../reference/dma-and-byte-io.md
[Rev 6]: ../../../../firmware/lib/bus/bus_rev56.h
[expander driver]: ../../../../firmware/lib/iox/mcp23s17.c
[memory transfer]: ../../../../firmware/lib/bus/memory.c
[bdos.c]: ../../../../firmware/lib/emulation/bdos/bdos.c
[earlier PIP traces]: ../complete/firmware/iorq-optimization.md#individual-file-and-bus-operations
[HDSK]: ../../../reference/dma-and-byte-io.md#simh-hard-disk-controller-fdh
[deferred bus work]: ../../firmware-architecture.md#from-a-port-write-to-a-dma-reply
[existing three ports]: ../../../reference/dma-and-byte-io.md#default-ports
[file engine]: ../../../../firmware/lib/emulation/bdos/record.c
[FatFs handler]: ../../../../firmware/lib/emulation/fat/fat.c
[guest library]: ../../../../guest/z80ctrl.asm
[CAT]: ../../../../guest/cat.asm
[ZSDOS]: ../../../../guest/zsdos.asm
