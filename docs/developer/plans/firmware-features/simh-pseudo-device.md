# SIMH AltairZ80 pseudo-device on Rev 6

The first thing to get working is a file copy you can do entirely
from the CP/M 2.2 prompt. Use `R.COM` to bring a file in from the SD
card and `W.COM` to write a copy back out. That round trip is worth
delivering on its own. The simpler FEh commands come next. Banking,
interrupts and URL fetching can follow in any order. The separate
HDSK port can wait until banking works.

**In progress (2026-12-21).** The file-transfer milestone, interface reset,
relocated command tails and CPU frequency commands pass on the host and
Rev 6 and are part of the normal smoke suite. Next, implement elapsed
time and RTC. Direct clock-pin and peak
stack measurements and the later independent projects remain open.

### Implementation results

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
  that disk. The reference disk and newer client versions in the table below were
  also verified on Rev 6.
- The host booted from `/SIMH` with the default UART1 route intact and
  refused READ until ACIA1 was detached. From CP/M, READ and WRITE
  round-tripped all 256 byte values in binary mode and 127-, 128- and
  129-byte text files. Binary exports padded to 128, 128 and 256 bytes
  with 1Ah. An empty input had no CP/M directory entry. The source
  `/HELLO.TXT` replaced a longer `/OUT/HELLO.TXT`; the two wildcard
  matches in `/SRC` survived intervening attaches. HDIR listed both
  matches and returned no matches for `SRC/*.BIN`. `RSETSIMH` worked,
  a missing file recovered, and a write to the mounted boot image was
  denied. A warm boot and a subsequent cold boot succeeded. After
  unmounting, mtools compared every exported file to its expected bytes.
- The disk's `CPU 2`, `CPU 4`, `CPU M` and `CPU Z` reported 2000, 4000,
  10000 and 10000 kHz. Exiting restored the monitor's divisor of 4.
  Mocks confirm the requested dividers and the deferred PWM restart.
- Errors after attach are reported on the console. A read error ends the
  tape stream; a short write logs once, discards further punch bytes and
  keeps the device ready so WRITE can detach. Failed closes retain the
  live handle for retry. Directory enumeration and UART protection do
  not depend on CP/M's boot location.

### Rev 6 validation (2026-12-20)

Used the prepared test card `E94E-A264`, CPU/RAM/RTC board, 20 MHz AVR
and UART0 at 115200 baud. The survey reported 512 KiB banked RAM,
all-I/O wait coverage and no external device detected at FEh. The stock
and `FEAT_SIMH=1` images were both uploaded and verified by avrdude. Both
full [hardware smoke tests](../../hardware-validation.md#smoke-test)
passed with cleanup, in 151.735 s and 156.407 s including upload.

The verified feature image SHA-256 is
`212310be74a7dbfdab9f417afa0768f411e7e31833cf5801f28784a1747eaeca`.
Downloaded `cpm2.zip` from Peter Schorn's archive and checked the
extracted system disk against the reference SHA-256 below. Uploaded a
disposable copy to `/SIMHTST/CPMTEST.DSK`; READ 2.26 and WRITE 1.18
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
remains installed, with UART1 routing and the 10 MHz monitor clock
restored. See the [transfer walkthrough](../../../guides/altairz80-disk-images.md#copy-files-between-cpm-and-the-sd-card).

### Automated smoke regression (2026-12-21)

The normal Rev 6 smoke runner now runs `simh_pseudo` before RomWBW when
FEh is enabled. It copies the prepared `CPMTEST.DSK` to a disposable
image, generates the transfer and probe inputs with monitor commands,
checks both UART routes, runs the file and frequency workloads, compares
returned file bytes and restores the monitor state. Existing prepared
cards need no new guest files. Stock firmware records the step as
skipped. See [SIMH pseudo-device hardware checks](../../hardware-validation.md#simh-pseudo-device).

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
The earlier integrated-run serial failures were external contention;
no firmware change was required. The feature-enabled firmware remains
installed and the test card is clean.


### Startup ACIA routing (2026-12-21)

Changed the startup policy at the user's request for every firmware
configuration. ACIA0 connects to UART0 and ACIA1–3 start detached, so
`SYS_INFO` reports `01h` when the ACIA quadrant is enabled. The monitor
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
smoke checks and cleanup passed. Report:
`scratch/simh-pseudo-device/board/state/E94E-A264/runs/20261221-001206-133708361/report.json`.
The updated SIMH-enabled firmware remains installed, with ACIA1 detached
and all test files removed.

### Flash size reduction (2026-12-21)

The monitor and SIMH now share endpoint replacement and close logic,
with FatFs open flags selecting append or truncation. The monitor checks
the candidate before releasing a live attachment. SIMH detaches first
and opens directly into the endpoint's file object, keeping temporary
file storage off the guest attach stack. Command-tail normalization
keeps the original name at a fixed offset for wildcard replies. The
parser and clock division use 16-bit arguments, rejecting nonzero upper
bytes in relocated addresses.

Compared with the linked builds immediately after the startup routing
change, using the same AVR-GCC 7.3.0 toolchain and Rev 6 flags:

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
The optimized enabled image remains installed and the test card is clean.

### ACIA and UART size reduction (2026-12-21)

Use a flat table of eight ACIA endpoints and a directly indexed
attachment byte for each of the four units. The file conflict scan steps
over input endpoints when checking a reader, and checks both directions
for a writer. UART queue operations select either of the two fixed
queues directly, avoiding stride multiplication on status polling.
The SIMH tape ownership and punch failure flags share a byte, and the
reader state identifies pending and exhausted tape input with a common
flag. Both tape and ordinary routes share the data and status paths.
The parser also reuses its argument word for the CPU frequency reply.

Compared with the linked builds at the end of the preceding size
reduction, using the same toolchain and flags:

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
The optimized enabled firmware remains installed and cleanup passed.

### Parser and path cleanup (2026-12-21)

Normalize separators, reject invalid and parent path components, and
locate the final component in one pass over the command tail. The
wildcard prefix length also indicates whether a directory search is
active. Close the directory when the first search fails. Parameter
handling shifts two little-endian bytes into the existing argument
word, checks the upper bytes of a relocated address and uses named
commands for unsupported setters that must consume parameters.

Compared with the preceding linked AVR-GCC 7.3.0 Rev 6 builds:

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

## First milestone — R.COM and W.COM

### Compile-time feature flag

Gate the pseudo-device behind a compile-time feature flag (**`FEAT_SIMH=0`
by default**) so stock builds leave FEh unhandled with zero flash, SRAM or
dispatch cost. Keep the existing floppy controller independent of the
pseudo-device. ACIA1 starts detached in every build. This supersedes the
original UART1 startup default independently of the FEh feature switch.

- [x] Dispatch fixed port `FEh` (optionally overridable via a build-time
  `SIMH_PORT` macro, default `0xfe`) directly inside
  [iorq_dispatch](../../../../firmware/lib/bus/io.c) under `#if FEAT_SIMH`,
  matching the fixed-port design in
  [IORQ and bus transfers](../complete/firmware/iorq-optimization.md#phase-2-fixed-port-dispatch-survey-autodetection-and-gpior0-flags).
  Preserve state across guest resets and returns to the monitor.
- [x] Start ACIA1 detached regardless of `FEAT_SIMH`. On an enabled
  build, a plain boot should allow READ and WRITE without monitor
  attachment commands. Use `attach 1 rw uart1` explicitly when testing
  UART protection and restore `attach 1 rw none` afterwards.
- [x] Check for physical devices at FEh and verify the Rev 6
  [J4 setting](../../../reference/classic-jumpers.md#j4-io-wait-address).
  The usual 00h–3Fh range misses FEh. Select all I/O (pins 11–12)
  to cover FEh, the console, ACIA1 and the floppy ports together.

### Transfer workload

With `FEAT_SIMH=1` built and ACIA1 detached,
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

- [x] Start with version and reset (06h, 0Eh), reader and punch
  (03h–05h, 10h–11h), path separator and wildcard listing (1Ch–1Dh).
  Reply to 06h with `SIMH003` and a terminating zero. Handle the
  [bootstrap](../../../../guest/assets/SIMHBOOT.BIN) sequence of repeated 0Eh,
  16h and 12h. Return zero for unbanked memory on 12h. Initially accept
  CPU selection (13h, 14h), timer stop (16h) and idle (1Bh) as no-ops.
  Confirm single-file transfers first, then wildcard batches.
- [x] Replay `R SRC/*.TXT` with two matches. READ sends 1Dh twice before
  the first IN, then repeats 1Dh before each subsequent byte. Advance
  only on IN. Preserve the prefix, pattern and position across 04h and
  05h. [FatFs](../../../../firmware/lib/fatfs/ff.c) stores a pointer to the
  pattern in `f_findfirst`, so keep it separate from the attach buffer.
- [x] Add a small parser under [emulation](../../../../firmware/lib/emulation).
  Test idle IN, unsupported commands, interrupted replies and reset mid-command.
- [x] Use the [dispatcher's deferred callback](../../../../firmware/lib/bus/io.c)
  to read filenames from guest RAM after acquiring the bus. Prepare
  replies before the next IN. Set failure as the initial result since
  a bus timeout skips the callback. Check that a failed read request
  cannot feed stale file data or queued UART bytes to `R.COM`.
  Preserve state across debugger stops. Clear partial commands and release
  session resources on a fresh launch or final exit.

### ACIA1 file attachments

Check [ACIA1](../../../../firmware/lib/emulation/acia.c) input and output
independently on every FEh tape command, including after a debugger
stop. Use the existing [serial attachment](../../../reference/monitor-commands.md#serial-attachments)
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

- [x] Keep the monitor's existing `attach` behavior. Ports `12h` and `13h`
  stay fixed for ACIA1 and are gated by `acia_attached(1)`, so after
  `attach 1 rw none` the first SIMH file attach re-enables the pair for
  transfers. Keep the pair active between transfers while attached.
- [x] If close fails, report failure and retain the handle for retry.
  If the new open fails after a successful close, leave that direction
  unattached. On exit or abort, close only files still owned by SIMH.
  Never reconnect a UART or reopen a replaced file automatically.
- [x] Decide where to report a transfer or close failure after attach.
  Test a full card and a failed close without hanging the polling loop
  or losing track of an open file.
- [x] Use the SD card root `/` as the host directory for reads, writes
  and wildcard searches, independent of the monitor's current directory
  and the boot image's location. With the monitor in `/SIMH`, verify
  that `R HELLO.TXT` reads `/HELLO.TXT` and `W OUT/HELLO.TXT T` writes
  `/OUT/HELLO.TXT`. A bare `W HELLO.TXT` can replace the original at
  `/HELLO.TXT`. Use a separate output directory for round-trip tests.
- [x] Resolve paths without changing the monitor's working directory.
  Read the length at 0080h by default, mask off bit 7 and skip the first
  command-tail character. Bound all reads and paths. Return zero on a
  successful attach and nonzero on failure. Support relative subdirectories
  and stream wildcard results across intervening attaches. Reject traversal
  and check open files and mounted images **before** creating or truncating.
- [x] Apply tape status only to the direction serving SIMH. Set bit 1
  for punch-ready and bit 0 while the reader has a file and has yet
  to encounter EOF. The first read past EOF returns 1Ah and clears bit 0.
  Later reads return zero. Preserve embedded 1Ah bytes. `W.COM` replaces
  the destination after the ownership checks. Ordinary monitor
  attachments retain append mode and the existing ACIA status behavior.
- [x] Extend the [ACIA mock](../../../../firmware/test/acia_mock_test.c) with
  UART0 and UART1 refusals, mixed routes, file replacement in both
  directions, monitor changes during a stop, control writes before
  attach, EOF and rewind, replacing a longer file, failed opens, short
  writes, close errors, abort and repeated transfers without monitor
  intervention.

### Verify the first milestone

- [x] In the [I/O mock](../../../../firmware/test/io_mock_test.c), check
  `FEAT_SIMH=0` (FEh unhandled / `FFh`, zero impact on stock builds) and
  `FEAT_SIMH=1` (FEh handled, with external hardware still able to share
  the bus when absent). Check that plain `boot` preserves the detached
  startup route and that explicit UART1 routing is protected. Verify
  that the first transfer activates ACIA1 `12h` and
  `13h`. Check that replacing the only attached file keeps ACIA1 active,
  ACIA0 still serves the console, and a fresh launch starts with a clean
  parser.
- [x] Run the [host checks](../../firmware-build.md#run-the-host-tests) and [integration tests](../../host-integration.md)
  and repeat the CP/M 2.2 transfers with the packaged firmware assets,
  disposable disks and actual clients on Rev 6. Compare binary transfers
  containing all byte values and text files of 0, 127, 128 and 129 bytes
  against the reference. Verify persistence after unmount and reboot.
  Recheck CP/M 2.2 boot, ACIA1 and RomWBW after leaving SIMH.
- [x] Check that a failed open leaves existing files intact and that a
  second transfer succeeds after EOF or an error. Repeat the round trip
  after a warm boot.

## Next — simple commands

Start with commands that reuse the transfer code and existing firmware
services. Test each independently. If a feature needs more extensive
timer or driver changes, leave it for a separate follow-up.

- [x] Verify interface reset with `RSETSIMH.COM`. Use `HDIR.COM` to check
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
- [ ] If pursued, gate FDh behind a separate compile-time flag
  (`FEAT_SIMH_HDSK=0` by default) on fixed port FDh. Reuse the [disk image slots](../../../../firmware/lib/emulation/diskimg.h)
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
- [ ] Repeat the copy on Rev 6 with `FEAT_SIMH=0` and verify that the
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

With `FEAT_SIMH=1`, the implemented commands are 03h–06h, 0Eh,
10h–12h, 1Ch–1Dh, 1Fh–20h and 22h. The unbanked bank-count query returns
zero. Attach replies contain one byte (zero for success). The reader
returns 1Ah on its first read past EOF and zero thereafter. The CPU
frequency reply is latched in kHz, low byte first, and a zero frequency
request selects the maximum speed. CPU selection, timer stop and idle
are accepted without action. Unimplemented parameter commands consume
their documented parameter bytes. URL commands consume the URL and
return an empty stream.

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
