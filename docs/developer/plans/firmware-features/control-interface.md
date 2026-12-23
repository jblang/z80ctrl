# Control interface

**In progress · 2026-12-22.** The final revision 1 build passed
host checks and all 13 CPU/RAM board smoke checks. Targeted clock
stop and invalid ROM failure cases remain host-tested only.

**Next action.** RomWBW `a415768` is published on the fork's `z80ctrl`
branch. Verify that a clean checkout can reproduce the
[release package](#release-checks). The locally rebuilt ZIP now names
that revision and passed host integration.

## Outcome

Native programs, standalone ZSDOS and RomWBW now share a pair of ports.
A guest can discover the running configuration, choose its own buffers
and transfer successive records without rebuilding a request in RAM.
RomWBW boots the prepared card as one 49 MiB disk with six slices.
Previously it assumed two 1 GiB disks.

**Upgrade firmware and guests together.** The port assignments,
native PRG header, ZSDOS runtime, RomWBW ROM and both CP/NET clients
changed. Rebuild third-party PRGs. On an existing disk, replace the
installed clients **and** their library copies. An old archive can
silently put an incompatible client back at the next installation.
Keep a matched backup. Standalone programs now start at user 0.
Remove `cpmuser` from startup scripts. See the [installation guide]
and [existing disk upgrade][RomWBW guide].

### Decisions that mattered

| Decision | Why we kept it |
| --- | --- |
| One discovery reply on CTRL (05h) and DATA (06h) | A snapshot gives drivers consistent routes, reserved pins and disk sizes. A guest can read just the prefix it needs. Port 07h is free. |
| Reuse addresses and lengths | The AVR still reads the live file control block (FCB). Two files can use the same FCB address, and a caller can change the record number between requests. |
| Deliver arguments directly to Z80 RAM | The monitor can reuse its input buffer during a pause. Guest-owned arguments survive that pause and avoid a second 256-byte buffer on the AVR. |
| Use sector-sized native copies | With 512-byte requests, a 16 KiB fixed read took 76 ms on stock and 60 ms with the new sector-sized buffer. Larger requests showed little further read gain in single runs. |
| Keep one millisecond clock | Native programs can reset their stopwatch without affecting RomWBW time. The existing 100 Hz interrupt sufficed in the initial measurements. |
| Preserve a paused session | A write can finish before the guest reads its result. Finish any pending I/O once, preserve the reply and keep mounted media fixed until exit. |
| Stop file access after a failed disk reset | The guest and AVR must agree on the drive and write protection before another file operation. Otherwise a default-drive write can go to the wrong disk. |

### What the tests establish

- **Correctness.** Both packaged CP/NET clients and ZSDOS passed host
  and board checks. All 48 measured copies in the main physical PIP
  comparison matched their inputs. The CPU/RAM board also passed the
  reset, pause, banked launch and read-only disk tests. The final build
  passed the standard board smoke test, including file readbacks and
  fixture cleanup. See the [final smoke record].
- **Performance.** Shorter guest paths and fewer sector operations
  helped repeated transfers. SD ready waits explain the write reversals
  in the instrumented runs. The apparent 6.9% PIP slowdown disappeared
  in a same-card comparison. First allocation remains sensitive to the
  disk layout. [Measurements](#performance-evidence) give the controls
  and limits of each conclusion.
- **Cost.** The final Rev 6 build uses 91,010 bytes of flash and
  4,654 bytes of static SRAM, **+3,798 and +84** over stock. The final
  size pass saved 98 bytes and releases the 512-byte ROM streaming
  buffer before guest execution. The [flash breakdown](#flash-breakdown)
  explains the major costs. Physical stack watermarks predate the ROM
  loader change.

### Remaining work

1. Finish [release checks](#release-checks). Verify upgrade, rollback
   and the targeted loader and clock failure cases on Rev 6.
2. Close the [equipment-dependent checks](#hardware-still-needed).
   The ROM/RAM board, external peripherals and precise timing still need
   independent physical evidence.
3. Leave the [optional optimizations](#optional-optimizations) for a
   separate change. The largest measured remaining saving is
   consolidation of the duplicate FCB bounds checks.

## Original plan

Replace the three-port mailbox interface. Let native programs, ZSDOS
and CP/NET choose where to keep their data, reduce repeated setup and
preserve sequential throughput. Discover usable hardware before issuing
requests. Make monitor stops safe and ship a matched upgrade.

Keep console traffic on the four ACIAs, disk transfers on FDh and
existing SIMH services on FEh. Share one millisecond source with
RomWBW. Restore guest SPI without exposing the system expander or
allowing GPIO writes to select a device. The unreleased wire format
could change together with the bundled callers.

| Acceptance criterion | Result and remaining limit |
| --- | --- |
| Discover once and address the correct hardware | Host and CPU/RAM boot, sparse units, capacity and read-only checks passed. ROM/RAM first fetch remains open. |
| Reuse settings without stale state or duplicate I/O | Canceled setters, failed resets, missed grants, pause and resume covered. Latest clock change tested on host. |
| Preserve data and sequential performance | Readbacks passed. Fixed, moving and cross-drive comparisons found no repeatable general slowdown. Small timing differences remain workload-dependent. |
| Share time and protect peripherals | Timer and mock exchanges passed. Calibrated drift, signal captures and external loopbacks remain open. |
| Upgrade and recover without losing user files | Staging, incremental builds, installs and readbacks exercised. Repeat with a reproducible release and complete rollback. |

## Release checks

The implementation started from clean z80ctrl `96d36d3` and RomWBW
`bf4ca64`. The parent commit alone builds stock firmware. The fork
progressed through `b53b26e` (control interface), `1e61ca4` (read-only
disk reporting), `fe343d9` (shorter requester) and `a415768`
(discovery and setting reply validation). The last commit's patch
matches the saved patch used to build the tested distribution.
[Image hashes] identify the binaries tested at each stage.

1. Check both worktrees. `a415768` is published. Verify another checkout
   can fetch it. Match the gitlink and `SOURCE.TXT` to the updated
   [port source links][port].
   The [measurement revisions](#measurement-revisions) now identify
   implementation commit `27db328` and the earlier trial bounds.
2. The final local [ROM and disk build][build ROM] stages a new package
   with the updated source manifest. User 0 `SNIOS.SPR` on slice 0
   and `NDOS3.COM` on slice 3 match the build and their members in
   user 4 `CPN12Z8C.LBR` and `CPN3Z8C.LBR` respectively. The
   ROM matches the earlier package. Repeat from a clean checkout
   after publication. A matching ROM hash alone misses requester changes.
3. Run [host checks][checks], [assembler comparisons][guest build] and
   [package integration][package] with `Z80CTRL_CARD` set to the
   extracted `sd_card`. Boot both z80ctrl configurations and build
   generic SIMH. Check discovery, malformed replies and an actual request
   from each installed and archived client. Check the old/new mismatch
   cases before any writes.
4. On disposable media, preserve existing files, upgrade the matched set,
   boot both slices, copy in both directions and compare contents.
   Restore the previous set and repeat. Include native PRGs, ZSDOS,
   the ROM, both installed clients and both archives. Verify the
   [board workload][hardware] and the new failure paths below.
   On 2026-12-22 the [disk update procedure][RomWBW guide] passed in the
   host emulator, taking a disk from fork `c58179c` to the `a415768`
   clients. Both slices then read and wrote a share, and the clients and
   archives matched the build. The board run and rollback remain.
5. All seven [Doxygen profiles][audit] pass after documenting
   `reset_cpu`, `stop_guest` and `z80_reset_loaded`. Rerun links
   and Pages after archiving.

### Hardware still needed

| Setup | Check and expected observation |
| --- | --- |
| CPU/RAM Rev 6 with latest build | Stop during a pending FEh speed change. PWM stays stopped through drain and software stepping. Resume under hardware clock. Reject a short or wrong-size marked ROM before execution. |
| ROM/RAM board | Capture the four window selections, reset and first M1 for a noncontiguous PRG. Boot the 512 KiB ROM. Verify both launch mappings independently of monitor `base`. |
| Stack watermark with interrupts | Repeat full RomWBW boot and PIP, deepest file and debugger paths and 256-byte SPI. The final `cli_romwbw` releases the 512-byte streaming buffer before `z80_run`. Measure the actual peak. |
| Scope and calibrated clock | Capture WAIT and bus handoff around stops. Compare uptime and HBIOS ticks over sustained disk load, carries and wrap. Host command round trips only bound gross drift. |
| UART and external IOX | Run ACIATEST with loopback. Follow [IOX validation], including A0–A1, reserved pins and warm reset. |
| MCP3008 and logic analyzer | U2 address 1, SPI1, slow `01 80 00`. Expect one select for 24 clocks and readings near 0 and 1023 at ground and reference. Recheck GPIO, SD and RTC afterward. |

### Optional optimizations

The final size review retained fixed-width address checks, one ROM
marker comparison and a separate ROM streaming buffer. The remaining
trials below used the pre-optimization Rev 6 baseline (91,108 bytes
flash, 4,654 bytes static SRAM). See the [build register][image hashes]
for every trial and its revision bounds. Size experiments establish
linked costs only. Retest against the current build, preserve sequential
speed and reject any change in data, status or error handling.

| Candidate | What to verify before keeping it |
| --- | --- |
| Consolidate FCB span checks in `read_fcb` and `bdos_control_execute` in [bdos.c] | Saved 78 bytes of flash. Validate the full 33- or 36-byte span, including size and CP/NET open/make replies. FFDFh and FFDCh respectively are legal. Reject the next byte before access. Keep CTRL errors `FF 01 00` and legacy behavior distinct. Measure sequential speed. |
| Remove the redundant `ld a,b` before `ld a,50h` at `select_state_done` in [ZSDOS] | Compare both assemblers, occupied bytes before padding and general CALL 5 results. A fixed-size image can hide the saving. |
| Retire or isolate the old `bdos_execute` mailbox adapter | Its callers are in `bdos_mock_test.c` and `export_bdos.h`. Move coverage to CTRL/DATA or a test-only adapter and compare results. The AVR linker already discards it. |
| Replace the four-byte record opcode table | Arithmetic mapping saved 4 bytes each of flash and static SRAM. Moving the table to flash saved 4 bytes of SRAM at a cost of 8 bytes of flash. Neither merits changing the record path without a timing comparison. |
| Combine BDOS DMA guards or narrow variable-length spans | Saved 8 bytes for the DMA guards, 4 for FAT transfers and 8 for SPI. Keep zero-length FAT transfers and the SPI 256-byte case valid. Merge of BDOS reset-result checks cost 18 bytes. |
| Release PRG loader stack before guest execution | Preventing `dma_load_prg` inlining added 156 bytes of flash. The `launch` frame is 859 bytes. Measure stack watermarks and find a smaller split if headroom warrants it. |

Revisit combined address/transfer commands or auto-increment only if a
real moving-buffer workload still pays a material cost. Define partial
transfer, wrap, cancellation, error and resume semantics before a trial.

## Implementation notes

The [wire reference], [guest calling conventions] and [ZSDOS runtime]
define the current ABI. The notes here explain the choices and identify
cases that an apparently equivalent implementation can break.

### Transactions and ownership

- [control.c] replaces the 05h/06h selector interface and the 07h
  mailbox trigger. CTRL is 05h, DATA is 06h and 07h is free. Both
  ports must be in the enabled J4 range. Low-byte decode allows INIR
  and OTIR as B changes. B = 0 transfers 256 bytes. Avoid blind selector
  sweeps on a live system because commands can change data.
- CTRL reports remaining bytes. The final OUT submits once, including
  the command OUT for zero operands. Early reads return FFh. Stray writes
  leave the reply intact. IOX uses the first DATA access to choose the
  direction. A new command discards partial operands or unread results.
  It cannot undo a completed write.
- Initialize failure status before requesting the bus. A missed grant
  leaves FFh, or `FF 01 00` for BDOS. An unknown BDOS function returns
  `FF 00 00`. Never retry an uncertain write. FDh has its own commit
  point at the status IN for a staged write.
- Serialize access across interrupt handlers. One resident client owns
  BDOS selections. Native FAT selections are independent. Starting a
  setter invalidates just that field until its high byte arrives.
  Completed setters need no bus grant. Validate spans in the current
  64 KiB mapping, including any longer reply. An end of 10000h is legal.

### Launch and native files

Every native PRG starts with the [six-byte header][PRG]. A5h and the
initial bank byte come first, followed by the load/entry address and
argument address. Both addresses are little-endian 16-bit words in
the initial Z80 mapping.

The loader applies the bank byte independently of `base`. Low and high
nibbles select two 32 KiB CPU/RAM pages. ROM/RAM maps each page `n`
to `20h + 2n` and the next 16 KiB page. Unbanked RAM accepts 10h.
Entry zero starts directly. Other entries require a reset jump at 0–2.
Reject entries 1 and 2, empty images and wrapping spans. Account for
aliases when both windows select the same page.

An argument address of zero skips delivery. Otherwise the program
reserves 257 bytes, even inside its image. Copy the NUL-terminated
tokens, including the program name, after the payload and publish the
count last. The guest owns the space and can reuse it. No later AVR
call is needed. Command 1Bh is reserved. Monitor memory commands can
remap a paused guest, so restore its mapping before resuming.

- Host cases include 255-character input, truncated loads, overlap,
  top-of-RAM arguments, both board encodings, reset and first fetch.
  Raw loading of GREET must skip six bytes.
- Rev 6 ran a cross-window 93h PRG. The reset vector and arguments
  appeared at physical 18000h and 48100h. Bank 27h with entry 9000h,
  entry zero and GREET with `base 20000` also worked.
- [Native FAT][FAT] keeps buffer and length across handles, seeks and
  transfers. Encoding the handle in the opcode lets a copier alternate
  files without reselecting a handle. Validate it before forming the
  opcode. The [library] exposes independent setters and prepared
  reads and writes. One status byte suffices on full success. Preserve
  the actual count on short reads, EOF and failures. A mock writes
  562 of 1,024 bytes and checks the untouched suffix after reopening.
  CLOSE_ALL attempts every close and keeps the first failure.
- [CAT] uses 512-byte requests. Its test splits CRLF across a boundary.
  Directory results retain the [22-byte metadata layout][metadata].
  FEh wildcard and paper-tape services have different callers.

A full native transfer costs eight port accesses including setup, five
when changing one setting, and two when reusing both. That gives 526
accesses for 260 full reads. A two-handle copy needs four accesses per
full block after setup. Count extra reads for short transfers and EOF
separately.

### BDOS and clients

| State | Rule to preserve |
| --- | --- |
| Discovery | Require CTRL count 53, `5A 38 01`, the active service bit and BDOS revision 1 via 50h / FFh. SNIOS probes directly before sending any settings. Cache a mask or error mode only after a successful reply to function 28 or 45. |
| Record calls | Select FCB and DMA with 51h and 52h. Commands 54h–57h cover sequential and random reads and writes. Read status first and the reason after FFh. Bound the error class before indexing ZSDOS vectors, even for FF FF. General calls use 50h. Retain the third byte for directory lengths. |
| FCB contents | Read the live FCB on every request. A caller can rewind CR, edit the extent, replace the file or change banks at the same address. Preserve bound user and path flags. Check overlaps and crossing pages. |
| Ownership | Standalone starts at user 0. Retired `cpmuser` and the FEF1h write. ZSDOS handles users 0–31 locally. SNIOS checks users 0–15 and ordinary explicit drives 1–8. All users share each exported FAT root. Preserve the search user and leave a mismatched Search Next available. |
| Reset and protection | Function 13 restores drive and address defaults, including DMA 0080h. Function 37 keeps the selections. Preserve user and error mode. Send the full temporary mask after reset, respecting the preserve bit. Physical and export protection still apply. |
| Special calls | Pass clock and FAT timestamp addresses explicitly. Keep function 40 on the general path. Reserve 53h. CP/M 3 function 44 does not turn the transport into a multi-record operation. Each record is 128 bytes. |
| Runtime | Seven-byte `Z8ZS` header, revision 7. Bootstrap F0FDh, identification F100h, CALL 5 target F106h, BIOS vectors FF00h–FF32h. Validate through the last vector and reject COM overlap. The old FEF0h mailbox no longer defines the layout. |

### Discovery, disks and time

**One inventory per boot.** [SYSINFO] captures feature availability,
ACIA routes, UART baud codes, reserved pins and seven disk records
without opening files or disturbing FDh or FEh. Avoid a separate command
per field or a live stream whose values can change partway through.
RomWBW consumes 18 header bytes at PREINIT. If HDSK is available, seven
five-byte INIRs go directly to offset 12 of successive 17-byte device
records. The flags reuse byte 16 and the driver uses the constant FDh.
Check zero remaining bytes. With HDSK disabled, cancel the suffix.

| Constraint | Consequence |
| --- | --- |
| Physical units 0–6 map to B–H | Retain the physical number across holes when HBIOS assigns logical units. A stays private to floppy boot. Automatic discovery respects manual overrides. DIOMEDIA, resets and slice scans reuse the boot inventory. |
| FDh command 04h supplies a default DPB even for an absent disk | Keep that behavior for AltairZ80. Report incompatible geometry separately. Cap raw devices at 2,097,152 blocks. Validate the full LBA before narrowing it. Preserve AVR write protection. |
| Type 2Eh partition advertises 1,048,576 blocks at LBA 2,048 | The actual file is 51,380,224 bytes, or 100,352 sectors. Only six complete 16,384-block slices fit. Use both capacity and partition bounds. |
| Remounting could change geometry or swap equal-size media | Freeze mounts until session end. Allow listing. A pause or internal RomWBW warm boot keeps the lock. Reset and relaunch to rediscover. |
| ACIA input and output can differ | Report each direction. HBIOS keeps its console on 10h/11h. CIOQUERY uses the baud code for a bidirectional ACIA0 UART route and FFFFh for an unknown or split route. Monitor attachments remain authoritative. |
| SIMH support does not guarantee an RTC | Gate the probe on feature bit 5, SIMH003 and a valid BCD clock. Skip the RTC when unavailable. Preserve the physical RTC work from `470977e` and the [SIMH cleanup]. |

**Clock.** Retain the 100 Hz interrupt and interpolate milliseconds,
including a pending interrupt. This keeps the SD timeout units and
avoids a 1 kHz interrupt. Latch each read on the command OUT. SET_MS
changes the stopwatch offset on its fourth byte. Uptime, FEh's 16-bit
stopwatch, RTC and HBIOS counters remain independent.

HBIOS polls 32-bit uptime with interrupts disabled. Subtract modulo
2³², divide by 20 before adding the saved remainder and carry whole
ticks. This preserves 50 Hz and avoids overflow or drift from rounding
each poll. Sample within 49.7 days. Regression cases include 19 + 1 ms,
1,000 one-ms polls, wrap, separate tick and seconds setters and
`TIMER /Z`. FEh's stopwatch wraps after 65.536 seconds.
If calibrated measurements justify a 1 kHz trial, service SD timeouts
every tenth tick and compare missed ticks, UART overruns and throughput.

**IOX and SPI.** Chip 0 is private. Chips 1–7 have eight commands each.
Protect GPB4–7 according to the reserved masks on odd chips. Stock
masks are zero. Stage the whole exchange before selecting an external
device because guest RAM access itself uses SPI. Mock cases include
1, 255 and 256 bytes at both rates, invalid selections, unreserved
headers and wrapping buffers. See [SPI transfer] and [IOX validation].

## Regression tests for session state

**Disk reset.** A failed reset must leave the guest and AVR in agreement.
In [the guest tests][Guest regressions], select error mode 3, protect
and select B, and set DMA to 7000h. Pause, change to root and rename
A's launch directory. Resume and reset with function 13 or 37 (mask
02h). The submit scan should fail with 01FFh. Check the reported drive,
DMA and both directories. A default-drive create must leave both disks
unchanged.

Block FCB calls and Search Next from submission until a successful
reset and setup. Check both preserve settings and the destination after
recovery. Accept 00FFh for a submit file. [BDOS mocks] cover failed
close and missed bus grant.

**Pause during I/O.** Inject Ctrl+] before and after dispatch on both
clocks. Testing only at opcode fetches misses the interval between WAIT
and dispatch. A pause on the SYSINFO command OUT or either of the first
two DATA reads must still yield `5A 38`. Also check the last length
byte, native writes, unread replies and FDh status with readback.
Reset before FDh status must discard the staged write.

[Stop the clock][stop] and service an outstanding waited cycle once
before reclaiming the bus. Skip an asserted BUSACK or reset. In
[SIMH clock state], `simh_run_drain` allows pending hardware I/O and
interrupt handling while preventing FEh speed command 20h from
restarting PWM. Software stepping must keep PWM stopped.

**Session end.** Open `TEST.BIN` with 30h and flags 06h, consume the
result, HALT and delete it. Both `debug 0` and `run 0` must release
the file on enabled HALT. Reset, replacement and standalone warm boot
also release resources. Breakpoints and Ctrl+] retain handles, settings
and replies. [RomWBW replay] checks the mount lock.

**Launch.** Reject bad discovery counts, revisions and failed settings.
Verify a resend after failure, one cleanup per load and the expected
bank mapping at reset and first fetch.

[The loader] requires `Z8CI` revision 1 at FBh–FFh and the exact ROM
length for the detected board. CPU/RAM (`MM_Z80CTRL`) uses 384 KiB
and ROM/RAM (`MM_Z2`) uses 512 KiB. Rewind and load the same open
file and require successful transfer and close before execution.
Generic [binary loading] also propagates failure and limits reads to EOF.

## Measurement revisions

The [build register][image hashes] maps measurement labels to files,
SHA-256 hashes, linked sizes and commits. A single revision identifies
the source. A pair gives the nearest commits before and after a local
build. Neither endpoint necessarily reproduces that build. In the CSV,
`base` and `next` are separate for z80ctrl and the RomWBW fork.

**2026-12-22.** Stock z80ctrl was `96d36d3`, pinned to RomWBW
`bf4ca64`. All revision 1 AVR, host and standalone guest measurements
fall between **`96d36d3` and `27db328`**, inclusive. This includes the flash
breakdown, memory watermarks, native probes, guest cycles, sector
counts, timing controls, PIP runs and smoke checks. The stock side of
the flash comparison reproduced `96d36d3` exactly. Instrumented stock
controls also contain local test code. Rebuilding `27db328` reproduced
the final installed HEX byte for byte. The final smoke and package rows
identify that source revision directly.

| Measurement | RomWBW source or bounds |
| --- | --- |
| HBIOS occupancy | Stock `bf4ca64` to revision 1 measured between `bf4ca64` and `b53b26e`. The later read-only display change is `1e61ca4`. |
| Original card and initial PIP | The saved stock clients have unknown source. Readback and `NEW` runs fall between `bf4ca64` and `b53b26e`. The stock host trace paired those client bytes with ROM `115b67c`. |
| SNIOS cycles, host PIP and board copies | `hot` and `baseline` match the SNIOS source at `b53b26e` and `1e61ca4`. The `trial2` samples fall between `1e61ca4` and `fe343d9`. Only a comment differs from `fe343d9`. The optimized board files match the measured binaries. |
| Review and final verification | ROM and pre-review requester at `fe343d9`. Updated clients match `a415768` exactly (saved patch hash equals the commit diff). Both same-card controls used these updated clients. |

**2026-12-21.** The [DMA study](#completed-dma-trials) used stock
`5d40b1b` with RomWBW `0cc665f`. Local measurements fall between
z80ctrl `5d40b1b` and `20cb6dd`. The original fork branch ends at
`0cc665f`. The next parent pin was `ca5372f` on the rewritten branch.
Commit `42fb294` archived the measurements. All four original CSVs
still match that commit byte for byte. The additional sizes and cycles
in [the prototype table][Prototype sizes and cycles] come from its report.

## Firmware size

Rev 6, ATmega1284P at 20 MHz, Atmel AVR platform 5.3.0, AVR GCC 7.3.0,
same features and flags. Deltas are bytes from stock. Static SRAM
excludes stack and heap.

| Build | Flash (change) | Static SRAM (change) |
| --- | ---: | ---: |
| Stock `96d36d3` with RomWBW `bf4ca64` | 87,212 | 4,570 |
| Installed on Rev 6 | 90,778 (+3,566) | 4,654 (+84) |
| Clock and loader fixes before size review | 91,108 (+3,896) | 4,654 (+84) |
| Final precommit build | 91,010 (+3,798) | 4,654 (+84) |

The [build register][image hashes] retains the individual link
measurements. From `first` to `scratch128`, flash grew by 680 bytes
and static SRAM fell by 259. Compare loader variants to `scratch128`, dispatch
variants to `scratch512`, and the three review size checks to
`six-byte`. Splitting the loader saved 36 bytes but added a stack
frame. Forced BDOS inlining saved zero bytes. Separate non-inlined
dispatch added 10. Removing redundant load and setter paths saved
70 and 98 bytes separately, or 170 together with the index correction.

The final size pass used the same compiler and flags and reproduced the
91,108-byte baseline HEX exactly. All measurements fall between
`96d36d3` and `27db328`. The accepted changes combine
to save 98 bytes. Local-frame sizes come from linked AVR disassembly.

| Change | Independent flash delta |
| --- | ---: |
| Fixed 22-byte FAT stat bounds with a 16-bit comparison | −62 |
| 16-bit PRG argument destination cursor after span validation | −40 |
| Check ROM magic once and compare revision separately | −20 |
| Separate 512-byte ROM streaming buffer | +22 |
| All four combined | −98 |

The `cli_romwbw` local frame shrank from 575 to 63 bytes. The streaming
routine still holds a sector buffer during loading. Static SRAM and
transfer chunk sizes are unchanged.

HBIOS occupancy rose 456 bytes in both z80ctrl ROMs. Generic SIMH
stayed unchanged. The guest measurements below use the labels in
the [build register][image hashes]. The optimized requester recovered
256 bytes of CP/M 2.2 application space on host and board.

| Client | Resident SNIOS bytes | SPR / NDOS3.COM bytes | CP/M 2.2 TPA limit |
| --- | ---: | ---: | ---: |
| Stock card | — | 1,664 / 4,864 | C700h |
| `baseline` | 1,647 | 2,176 / 5,376 | C500h |
| `trial2` | 1,533 | 2,048 / 5,248 | C600h |
| Installed review package | — | 2,048 / 5,248 | — |

### Flash breakdown

Stock to the 91,108-byte build before the final size pass, including
the 330 bytes added since the earlier board run.
Of the **3,896 extra bytes**, 3,882 are in `.text` and 14 are the
flash copy of initialized SRAM data. The guest binaries live on the
card and contribute nothing to this total.

| Linked code and data | Change (bytes) | Main contributors |
| --- | ---: | --- |
| Native FAT | +742 | Command handling, handle decoding and replies. The transfer loop itself grew only 2 bytes. |
| PRG launch and banking | +742 | Launch path +582, bank mapping +80, diagnostics +80. Includes header checks, loading and argument delivery. |
| ROM and binary loading | +595 | `cli_romwbw` +418, generic loader +8, messages and revision markers +169. |
| BDOS | +509 | The inlined request path occupies 1,738 bytes against 1,252 for the old entry. State, tables and other handlers add 23 net. |
| Stop, reset and cleanup | +495 | Run and debug stops, reset, session teardown and close handling +428, diagnostics +67. |
| SYSINFO | +472 | Snapshot construction +388 and baud encoding +84. |
| CTRL, DATA and shared dispatch | +455 | Port decoding, submission and timer changes +665. Replacing the old DMA dispatcher and argument service with shared dispatch and SPI checks saves 210 here. |
| GPIO | −10 | Smaller linked helpers offset growth in the monitor commands. |
| Monitor command removal | −179 | Removing `cpmuser` saved 96 in code, 47 in command tables and 36 in strings. |
| Other linked changes | +75 | Includes UART initialization, FatFs, SIMH, smaller call-site changes and alignment. |
| **Net flash change** | **+3,896** | **87,212 → 91,108** |
| Final size pass | −98 | FAT −62, PRG −40, ROM +4 combined. |
| **Final net change** | **+3,798** | **87,212 → 91,010** |

**How to read the figures.** [Linked symbols and byte ranges][flash]
account for both comparison images. Rebuilding stock and the pre-size-pass image with the
[module size tool] reproduced the [saved HEX hashes][Image hashes].
Link-time optimization moved FAT and BDOS code into `control.c`.
Its apparent growth of 3,981 bytes includes work previously charged
to other files.

The breakdown uses the branches in `avr-objdump -d` to split the
2,764-byte `execute` into BDOS (1,738), FAT (898) and shared dispatch
and SPI checks (128). It also separates SYSINFO from `control_sel_write`.
The CSV records inclusive byte addresses for those splits. Changed
flash strings count with their callers. These groupings describe the
linked images. Removing a feature can change inlining and call lengths,
so measure a separate build before predicting savings.

### Stack measurements

Independent diagnostic builds added 22 static bytes. Raw watermarks
below cover successful full sessions. No heap motion or overflow.
Verify the copy ran to completion before accepting a watermark.

| Rev 6 workload | Peak stack (bytes) | Minimum heap gap (bytes) |
| --- | ---: | ---: |
| 512-byte copy, 128-byte scratch | 1,875 | 9,834 |
| 512-byte copy, 512-byte scratch | 2,209 | 9,500 |
| CP/M 2.2 boot and both PIP directions | 1,767 | 9,942 |
| CP/M 3 boot and both PIP directions | 1,765 | 9,944 |

The additional 384 local bytes for native transfers cost two flash
bytes and left ample room in this test. Repeat the ROM measurements
after the loader change before quoting a current worst case.

## Performance evidence

Rev 6 ran a 10 MHz Z80 with full I/O waits. Timings below are medians
unless specified. Keep comparisons within a batch. The disk layout,
client placement and even the first allocation after boot affect the
result. Host counters isolate work. Physical runs include bus waits and
card latency. Check the bytes after close, including on slow runs.

### Discovery and call overhead

- [Initial probes] used `STK` stock wrappers, `PRE` prepared stock
  mailbox and `NEW` revision 1 before baud optimization. For 130 records,
  fixed reads took 97 / 89 / 85 ms and moving reads 98 / 90 / 92 ms.
  New writes took 160 / 160 / 184 ms. Alternating copies stayed near
  one second. Raw BDOS fixed/moving reads changed from 183/184 to
  181/187 ms.
- Factoring powers of two in the baud encoder replaced 32 candidate
  shifts. For 4,096 SYSINFO probes, count-only fell from 924 to 247 ms.
  Signature reads fell from 1,021 to 343 ms and full streams from
  2,658 to 1,981 ms.
  Keep one coherent snapshot. Useful CTRL counts are 53, 50, 35 and
  0 after the OUT, signature, header and final disk record.
- Rechecking preallocated writes after baud optimization with stock
  before and after gave overlapping ranges of 192–242 ms for stock
  and 198–238 ms for revision 1. Removing media work with 1,300
  zero-length writes cut 155 to 116 ms.
- Three one-second tests measured 1,000 ms each with about 1.018 s
  round trip. Repeated 4 KiB reads and rewinds over 2 MiB measured
  8,252 ms against 8,261 ms including host command overhead.

[Setter batches] used the same RAM probe, 4,096 calls, no SD activity.
Committing on the final operand bypassed general dispatch. Isolated
buffer/length setters fell from 155/157 to 114/115 ms and FCB/DMA from
145/145 to 115/116 ms. The record controls retained live FCB reads,
128-byte transfers, CR updates and reply checks. Restored slow runs
bracketed the change.

| Record controls, ms per batch | General dispatch, read/write | Direct setters, read/write |
| --- | ---: | ---: |
| Fixed, same page | 1,004 / 965 | 1,004 / 966 |
| DMA changes | 1,160 / 1,121 | 1,131.5 / 1,093 |
| Both addresses change | 1,315 / 1,276 | 1,257.5 / 1,219 |
| Fixed, page crossing | 1,057 / 1,004 | 1,057 / 1,004 |

The saving tracks changed operands, about 7 µs for BDOS and 10 µs for
native FAT. [Guest cycle counts] isolate the Z80 work. Repeated ZSDOS
read/write fell from 1,015/1,029 to 803/803 T-states and changed DE
from 1,123 to 903. SNIOS send fell from 2,526/2,573 to 1,956/1,939.
Receive is measured separately. These comparisons predate the review fixes.

### Native copies

[Host sector counts] used real FatFs on fresh FAT16 images. Both
scratch sizes passed 24 combinations each, including fixed, moving,
aligned and crossing buffers and a partial tail in 16,677 bytes.
With 512-byte or larger requests, reads/writes fell from 66/67 to
35/37. At 128 bytes both used 262/165. Close added one read, two writes
and one sync. Full sectors avoid repeated use of the shared FAT window.

[Physical copies] used 16,384 bytes with a unique index in each record.
Open was outside the loop. Close was timed separately. All times in ms.

| Build / request | Runs | Fixed read | Moving read | New copy | Overwrite |
| --- | ---: | ---: | ---: | ---: | ---: |
| Stock / 128 | 3 | 98 | 99 | 999 | 1,034 |
| Stock / 512 | 3 | 76 | 77 | 252 | 277 |
| 128-byte scratch / 512 | 5 | 74 | 75 | 281 | 283 |
| 512-byte scratch / 512 | 5 | 60 | 60 | 267 | 217 |
| Restored stock / 512 | 2 | 79.5 | 80.5 | 358 | 500.5 |

Increasing the request size accounted for most of the copy gain.
Matching scratch to the sector helped further on reads and overwrites.
The first restored-stock 512-byte run took 371 ms to copy, 295 ms to
close and 735 ms to overwrite. Single runs at other sizes remain
exploratory.

### Why some writes got slower

[Record timings] separate open, transfer and close for 130 × 128 bytes.
The overwrite retained the same allocation. Raw BDOS reads used fixed
and moving addresses. The CSV label `final` identifies the 512-byte
scratch benchmark (`scratch512` in [image hashes]). These measurements
predate the installed build.

| Build | Runs | New write ms (range) | Overwrite ms (range) | Raw reads ms, fixed/moving |
| --- | ---: | ---: | ---: | ---: |
| Stock | 5 | 148 (146–180) | 223 (211–242) | 190 / 191 |
| Control (`candidate`) | 3 | 197 (191–222) | 252 (242–259) | 180 / 186 |
| 512-byte scratch (`final`) | 5 | 159 (159–190) | 204 (190–206) | 185 / 189 |

Host traces of the write loops counted 106/135/2 sector reads,
writes and syncs on stock and 105/135/2 with 512-byte scratch.
Expander frames also fell. This left the 11 ms new-file increase
unexplained.

[SD counters] timed ready polling on the board with Timer1 at 20 MHz
divided by 256. Multiply ticks by 0.0128 for ms. Measure outside the
poll loop and print after each phase. Compare instrumented builds only.
Stock ran before and after. Recreate truncated a preallocated file.
The table uses transfer phases and ordinary runs for overwrite.
Subtract waits **per run** before taking medians.

| Stock → 512-byte scratch | Runs each | Transfer ms | Ready ms | Outside waits ms |
| --- | ---: | ---: | ---: | ---: |
| New | 3 | 178 → 148 | 94.92 → 74.69 | 83.04 → 73.31 |
| Recreate | 2 | 144 → 160.5 | 61.93 → 87.95 | 82.07 → 72.55 |
| Overwrite | 3 | 212 → 220 | 93.39 → 111.18 | 118.61 → 108.77 |

New transfers read 5 sectors, wrote 43 and did no sync. Recreates
wrote 42. Overwrites read 37 and wrote 32. Outside ready waits the
optimized build saved about 10 ms in all three cases. Card latency reversed
the ranking even on reused allocations. Adding a guest delay would
spend that saving. The uninstrumented runs cannot identify the wait
time of an individual write.

### PIP and the first copy

[PIP timings] use command-to-prompt seconds. Slice 0 is CP/M 2.2,
slice 3 is CP/M 3, A is local and K is CP/NET. Direction names give
source first. The batches answer different questions.

| Batch | Builds in the CSV | Interpretation |
| --- | --- | --- |
| `initial` | Stock and revision 1 baseline runs | First copies varied widely. Standalone had one stock sample. Neither establishes a speedup. |
| `followup` | `candidate` control, `optimized` shorter requester and firmware | All four directions. Separate `first` source creation after boot or size change. Two warm runs in reversed order at 130 records, one at 1,025. All 48 measured outputs matched. |
| `review` | `old` and `new` before and after installation. `control-old` and `control-new` hold the updated requester and card constant. | Compare 90,738 against 90,778 flash bytes. Three runs per direction on 130 records. |

Warm K → A / A → K medians in the follow-up fell from 2.768 / 2.308
to 2.646 / 2.212 s on slice 0 and from 2.024 / 1.226 to 1.972 /
1.134 s on slice 3. The first 1,025-record K → A on slice 0 went
the other way, 9.386 to 10.872 s. Archive replacement changes physical
allocation. Do not assign these differences to the requester alone.

**Control for the review regression.** Slice 0 K → A rose from 2.722
to 2.910 s across deployment. Repeating with both firmware versions
on the updated card gave overlapping ranges in both directions.
All returned data matched. This comparison isolates the firmware
change. It leaves the separate effects of client and card state open.

| Same card and requester | Previous median (range), s | Review median (range), s |
| --- | ---: | ---: |
| K → A | 2.919 (2.808–2.925) | 2.911 (2.792–2.935) |
| A → K | 2.323 (2.322–2.344) | 2.330 (2.319–2.351) |

**Host controls.** [PIP traces] use `stock`, `baseline` (control)
and `trial2` (optimized). The stock host used the original
clients and ROM `115b67c`, which differs from `bf4ca64` in the RTC
initialization delay. The mixed suite used copies of the same HD0.IMG.
At 130 records all four directions matched on sector, sync and FDh
counts across builds. Chip 0 traffic varied with packet placement.
Slice 0 K → A used 3,266 / 2,852 / 2,722 frames and 1,098 / 1,092 /
832 high-address writes. Cross-drive cycles between the first and last
relevant I/O changed by less than 2% between the revision 1 clients.

The cold suite ran three K → A → K pairs and erased the local copy
after each. On **every build**, the first A → K read 197 extra sectors
versus the second, 456 vs 259 on slice 0 and 320 vs 123 on slice 3.
Writes, syncs and FDh counts held steady. The trace read FAT LBAs
1–198. The first free cluster was 50,632 in FAT sector 198. FatFs
initially scanned past the allocated combo image, then had a nearby
allocation hint. This explains the host fixture. Confirm the physical
cause with a sector trace and matched allocation state before inferring
the same scan on another card.

Host byte comparisons covered 130, 1,024 and 1,025 records with unique
indices. CP/M 2.2 PIP added a zero record when creating an exact
1,024-record local file, including A → A with both clients. Check this
padding separately. The physical follow-up used 1,025 to avoid ambiguity.

## Verification and recovery record

### Regression cases worth keeping

Repeat these checks when changing the corresponding service.

| Area | Cases that distinguish failures |
| --- | --- |
| [Decoder][parser tests] | Test reserved and disabled commands, wrong directions, partial setters and J4 coverage. Check 50h's changing count. Count zero grants for setters and one for a record. Drop a grant after success. |
| [Native files][file tests] | Check a 129-byte file with 128-byte requests, then seek and reuse the length. Include a short read of 256 with a zero low byte, exact fits, partial writes, exhausted handles, interleaved scans and multiple failed closes. |
| [Shared files][BDOS mocks] | Interleave GETCWD, FAT and SYSINFO with CALL 5. Check DMA at FF80h and rejection at FF81h, FEF0h as ordinary RAM, users 0 and 31, extended errors, alternate packet buffers, all-user search and failed resets. |
| [Packaged guests][RomWBW replay] | Verify a boot and file request on each slice, sparse and incompatible mounts, LDDS with a ticking RTC, independent HBIOS setters and malformed discovery. Check that the wrong client stops before setup. |
| Embedded probes | Keep `FAT_STAT_STUB`, CHMOD and HDSK_CREATOR in the Rev 6 tests and disk benchmark in sync with the guests. Check the 8 MiB image, directory initialization and read-only changes. Time GETFREE from submission through reply and retain deliberate failure injection. |

### Verification by target

| Target | Evidence and limits |
| --- | --- |
| Host and guest builds | Reduced-feature mocks, all 256 opcodes, deliberate benchmark failures, sparse units 0 and 6, incompatible media, mount lock and resume. Both assemblers agreed on 13 guests. RAWDISKBENCH also compared independently. |
| Distribution | Fresh and incremental staging, staged and extracted `integration-all`, board rehearsal and seed 42 RomWBW replay passed. Old raw probe and old ROM rejected. |
| Clock and loader fixes before final size pass | `pio run -e rev6` linked. Host `check` and `integration-all` passed with the new host executable and installed-version guests. |
| Final size pass and source pin | Host `check`, `guest`, `guest-compare`, and `integration-all` passed. Rebuilt local ZIP with RomWBW `a415768`, verified the two installed clients and archive members, then repeated extracted-package integration. |
| Final physical smoke | Rev 6 CPU/RAM, final 91,010-byte image, existing matched guest files. All 13 checks passed and temporary fixtures were restored. Duration 289.506 s. The [final smoke record] preserves command and copy times, RTC readings and readback hashes. No special benchmark or new targeted failure tests ran. |
| Tooling | CI tests, links and strict Pages build passed. Clang unavailable for AVR header checks. Optional sanitizer link lacked ASan and UBSan runtimes. |
| Doxygen 1.18.0 | All seven profiles passed after the last documentation fixes. The five classic AVR profiles report zero warnings. Links, strict Pages build and all 51 CI helper tests passed. |

**CPU/RAM board observations**

- The prepared-card marker was absent. Initial verification also found
  different firmware installed, so the saved stock baseline was flashed
  before comparison. Both slices booted. `S` listed six labels. Unmount
  at a paused prompt was rejected and `run` resumed the same prompt.
- With a disposable 32-block read-only HDSK6 and units 1–5 absent,
  `D` showed disk 2 as HDSK6 with `LBA,R/O`. FDh read block 31,
  rejected block 32 and rejected a write to 31. Reread and full
  ZMODEM comparison confirmed no changes. Reset released the lock.
- GREET, ARGS, CAT, TICKS, CLOCK, BDOSTEST (13), CPNTEST and Z8CTEST
  (9) passed across the installations. ACIATEST passed route/TX and
  skipped loopback. Z8CTEST requires the ascending and descending byte
  pattern in block 1 of the disk fixture. Readback was unchanged.
- The review build passed all four failed-reset cases, debugger HALT
  cleanup and repeated SYSINFO with a halt-key pause under each clock.
  The standard smoke workload ran separately using temporary fixtures
  and copies of the packaged SIMH floppy. All 12 checks and cleanup
  passed in 295 s including staging. The clock check corrected the RTC.
  Upload verification restored the review HEX. Last observed state was
  the root prompt with no mounted images or shares.

**Backups on the tested card.** Keep generations separate. The update
scripts performed one-time changes. Reuse probes on disposable images
and rehearse before batching any new card writes.

| Backup | Displaced files |
| --- | --- |
| `/CIBACK` | Original distribution. Original requesters and archives also saved in user 0 on the CP/M slices. |
| `/CI2BACK` | CP/M backups `CF22OLD.SPR`, `CF3OLD.COM`, `CF12OLD.LBR` and `CF3OLD.LBR` from the `baseline` client set. Both archives came from user 4. The ROM bytes were unchanged. |
| `/PRGBACK` | Eleven files replaced during the mandatory PRG migration, matched to the preceding staged package. |
| `/CIFBACK` | ZSDOS source and binary, both installed clients and both archives from before the review fixes. All six checked against the prior build. Replacement clients and archives read back through CP/NET. |

### Evidence locations

The linked CSVs preserve individual samples, including slow runs.
Empty cells mean the measurement did not apply or was absent.
In [PIP traces], `addrhi` counts high-address writes and `selections`
lists unique hexadecimal setter codes with decimal addresses.
The [build register][image hashes] records file lengths separately
from linked flash and static SRAM. Rows without a file hash preserve
sizes from build logs. See [measurement revisions](#measurement-revisions)
for the source of each comparison.

Local working directories under `scratch/` are ignored by Git. They
contain UART logs, scripts, readbacks and build artifacts for this
checkout. The plan and CSVs stand on their own.

| Directory | Useful files |
| --- | --- |
| `control-interface-implementation/` | Stock `firmware`, early `new.hex`, `new-optimized.hex`, candidate ZIP and `physical-probes/` results, overwrite, deployment and fast-client logs. |
| `control-interface-followup/` | `guestperf/`, `copy-counts-*.csv`, `trace*-results/`, `board-135629/`, `deploy-140525/`, `sdtrace-142700/`, variants and follow-up ZIP. |
| `native-prg-abi/` | `board-144715/` and `z80ctrl-rev6-native-prg-abi.zip`. |
| `control-interface-review/` | `repro.py`, `edge.py`, `pwmEdge.py`, `physical-151215/` including `smoke/report.json`, `final-package/` with `romwbw-local.patch` and `review2-*.log` for later host checks. |
| `control-interface-review/precommit-sizes/` | Matched baseline build, individual and combined size trials, linked ELF files and disassembly. |
| `control-interface-review/precommit-final/` | Final Rev 6, host, guest, documentation and board smoke logs, extracted package, client readbacks and original `smoke/report.json`. |

## Completed DMA trials

**2026-12-21 · historical.** The previous study on z80ctrl `5d40b1b`
and RomWBW `0cc665f` ended with stock firmware and clients restored
and verified. The old port numbers and sizes below apply only to
those trials. The full original procedures remain in this plan at
Git revision `96d36d3`, under this heading.

### How much a mailbox costs

[Port and file trials] used the same Rev 6 clock and full wait range.
Each of three no-SD runs timed 4,096 iterations with FEh and checked
callback counts and a sentinel. `minus_case` identifies the paired
control. Immediate OUTs reused A. OTIR included setup. Port timings
include Z80 base cycles and WAIT. Avoid double counting the base cycles
when comparing with host T-states.

| Added work on 07h | Median µs per record |
| --- | ---: |
| Empty DMA callback including grant and release | 22.7 |
| 12-byte mailbox read within an existing grant | 26.6 |
| Four operand OUTs and status IN | 26.9 |
| Mailbox read and three-byte reply together | 43.9 |
| Nine operand OUTs and status IN | 53.5 |
| Nine operand OUTs on 04h and status IN on 07h | 46.4 |
| Nine operands via OTIR and status | 66.7 |

The command OUT is common. A record still needs the bus for its FCB
and payload. The reply leaves page FEh selected, so adding separately
timed costs overstates the saving. Even eliminating 43.9 µs on every
one of 130 records would save just 5.7 ms before guest setup. Use
paired loops to isolate that effect and PIP to check the application.

### Lessons for future transfer changes

- **Time changing addresses.** In the [file trials][Port and file trials],
  260 fixed reads took 232 ms on stock and 231 / 230 / 230 ms in
  runs A / B / C. Moving reads took 245 ms on stock and 264 / 261 /
  251 ms respectively. Stock writes ranged from 302 to 2,077 ms.
  Alternate 5000h and 5100h via function 26 and include a
  crossing buffer at 5081h. Reopen and check all numbered records.
  Compare [occupied bytes and cycles][Prototype sizes and cycles].
  Padding kept every ZSDOS file at 3,645 bytes despite increases of
  134–221 occupied bytes. A and B repeats added 148 T-states before WAIT.
- **Test ownership across calls.** Matching all 36 FCB bytes on 5,469
  isolated calls per build missed cross-caller corruption. Interleave
  GETCWD between CALL 5 reads. Verify the original buffer, next record
  and protection mask. Only one client may change BDOS selections.
- **Compare against an equally efficient guest.** A 10 µs saving per
  call without SD access amounted to only 1 ms per 260 file reads.
  Restored CP/M 3 stock matched the last two local-copy runs within
  5 ms. The [paired measurements][Hybrid trials] compare `status_lite`
  with `packed_seq`. The [linked sizes] differ by 154 flash, 4 static
  SRAM, 52 occupied ZSDOS and 75 resident bytes per requester.
- **Separate setup from transfer.** Preparing a native request once
  reduced 260 reads from 194 to 181 ms. Writes stayed at 305 ms.
  CAT grew four bytes.
- **Check short transfers.** A 129-byte input with 128-byte requests
  should return counts of 128, 1 and 0. Injecting failure after 178 of
  260 bytes left position 178, then 306 after an explicit 128-byte
  transfer. Verify both the returned count and the next file position.

### Why address placement matters

[Earlier PIP traces] covered 5,136 successful operations. In the large
CP/M 3 K → K copy, 2,042 of 2,047 adjacent pairs had identical request
inputs. **No adjacent pair had identical FCB contents.** This justified
retaining addresses while rereading the live FCB.

On [Rev 6], A8–A15 can share an [expander] frame with /MREQ. A page
crossing needs another high byte. Removing a reply changes which page
is left selected. For 130 reads, omitting the mailbox reply cut memory
calls from 651 to 521 and frames from 1,302 to 1,172, yet high-address writes
rose from 260 to 519. For writes, frames fell from 1,690 to 1,430
and high-address writes from 650 to 649. Measure actual frames after
relocating a client. Memory call counts alone miss this effect.

The study verified files and selected requests. Full packet equivalence,
peak stack and release packaging were outside that study. Local hybrid
scripts and the report generator were under
`scratch/dma-hybrid/`. The restored stock HEX SHA-256 was
`35448d57d3b314d6afb1772bb9b4786c9511cd0de9f10fd8b1f4a48fa0c03063`.

[installation guide]: ../../../guides/firmware-installation.md
[RomWBW guide]: ../../../guides/sd-card.md#upgrade-a-romwbw-disk
[port]: ../../romwbw-port.md
[build ROM]: ../../romwbw-port.md#build-the-rom-and-disk-image
[checks]: ../../firmware-build.md#run-the-host-tests
[module size tool]: ../../measuring-performance.md#measure-flash-and-static-sram-by-module
[guest build]: ../../guest-build.md#assemble-the-programs
[package]: ../../host-integration.md#test-a-package-before-copying-it-to-a-card
[hardware]: ../../hardware-validation.md
[audit]: ../../build-docs.md#audit-conditional-code
[IOX validation]: ../loose-ends/iox-hardware-validation.md
[bdos.c]: ../../../../firmware/lib/emulation/bdos/bdos.c
[ZSDOS]: ../../../../guest/zsdos.asm
[wire reference]: ../../../reference/control-interface.md
[guest calling conventions]: ../../../reference/guest-assembly.md
[ZSDOS runtime]: ../../zsdos-runtime.md
[control.c]: ../../../../firmware/lib/emulation/control.c
[PRG]: ../../../reference/control-interface.md#native-prg-abi
[FAT]: ../../../reference/control-interface.md#native-fat-files-and-directories-30h4fh
[library]: ../../../../guest/z80ctrl.asm
[CAT]: ../../../../guest/cat.asm
[metadata]: ../../../reference/control-interface.md#path-and-directory-operations
[SYSINFO]: ../../../reference/control-interface.md#sysinfo-01h
[SIMH cleanup]: ../complete/firmware/simh-pseudo-device.md#retiring-redundant-dma-services
[SPI transfer]: ../../../reference/control-interface.md#spi-transfer-60h
[stop]: ../../../../firmware/lib/bus/z80.c
[Guest regressions]: ../../../../firmware/test/integration/guests.py
[BDOS mocks]: ../../../../firmware/test/bdos_mock_test.c
[RomWBW replay]: ../../../../firmware/test/integration/romwbw.py
[parser tests]: ../../../../firmware/test/control_mock_test.c
[file tests]: ../../../../firmware/test/fat_mock_test.c
[SIMH clock state]: ../../../../firmware/lib/emulation/simh/simh.c
[The loader]: ../../../../firmware/src/cpm.c
[binary loading]: ../../../../firmware/lib/bus/memory.c
[Rev 6]: ../../../../firmware/lib/bus/bus_rev56.h
[expander]: ../../../../firmware/lib/iox/mcp23s17.c

[Image hashes]: control-interface/images.csv
[final smoke record]: control-interface/smoke-final.csv
[flash]: control-interface/flash.csv
[Initial probes]: control-interface/probes.csv
[Setter batches]: control-interface/setters.csv
[Guest cycle counts]: control-interface/guest-cycles.csv
[Host sector counts]: control-interface/host-copies.csv
[Physical copies]: control-interface/native-copies.csv
[Record timings]: control-interface/records.csv
[SD counters]: control-interface/sd-waits.csv
[PIP timings]: control-interface/pip.csv
[PIP traces]: control-interface/host-pip.csv
[Port and file trials]: control-interface/trials.csv
[Prototype sizes and cycles]: control-interface/dma-prototypes.csv
[Hybrid trials]: control-interface/hybrid-trials.csv
[linked sizes]: control-interface/hybrid-sizes.csv
[Earlier PIP traces]: control-interface/workloads.csv
