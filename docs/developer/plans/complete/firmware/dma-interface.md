# Simplify the DMA interface

**Complete · 2026-12-21.** The benchmarks supported retaining the
existing DMA interface and stock guest software. All proposed changes,
including native FatFs mailbox reuse, were declined. Stock firmware
and both installed CP/NET clients were restored and verified.

## Outcome

**Keep the existing DMA protocol and stock ZSDOS.** Write 50h to port
07h for BDOS and read the reply from the mailbox. Keep 05h and 06h
for register I/O.
A 12-byte mailbox read costs 26.6 µs, about [five operand OUTs].
Sending nine operands and reading status took 53.5 µs, against 43.9 µs
for the mailbox read and reply combined. Cached commands saved more
time on fixed addresses, but [mixed callers] could get a successful
result with the wrong data.

### How much does reading status on 07h save?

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

### Guest-only options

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

## Original plan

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

## Alternatives tested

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

### Estimated cost per successful record after setup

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

### Port choices

The hybrid builds used the [existing three ports]. They shared 07h
between DMA commands and status. Prototype B moved operands to 04h,
which reduced the cost per byte but still left full requests over the
mailbox budget. It kept status on 07h.

Two layouts remained proposals. A separate result port would keep the
A5h signature unambiguous at the cost of another address, dispatch and
discovery. Combining DMA with byte I/O would free addresses but require
new rules for register selection and polling during DMA requests.

### Native FatFs

The [FatFs handler] overwrites the requested length with the actual
count. The [guest library] normally rebuilds the request. The native
trial measured the cost of restoring just the count when the same
caller keeps the handle and buffer across consecutive requests.

## Benchmark run order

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

## Exploratory results on 2026-12-21

These results cover stock firmware and the three mailbox-free
prototypes. Only the stock protocol ran PIP on hardware in this
first series. The hybrid results follow in the next section.

The [raw timings] cover the port tests, file loops and stock PIP
copies. The [PIP traces] pair host counts with board measurements.
The Rev 6 ran at 20 MHz with a 10 MHz Z80, the full I/O wait range
and the same disposable card. The stock HEX matched both the checkout
build and installed firmware. The original firmware was restored and
verified after testing.

### What changed in the trials

These labels identify the earlier builds in the CSVs. All three
replaced 50h mailbox submission with port arguments. For native I/O,
42h selected the handle, buffer and length for 32h and 33h transfers.

| Build | How it worked | Tradeoff observed |
| --- | --- | --- |
| A, command first | Send command and operands on 07h, then read results there. Compare eight input bytes before using 51h or 52h. | One port for DMA. The Z80 comparison and ten OUTs on a miss made buffer changes expensive. |
| B, operands first | Send operands on 04h, command and status on 07h, extra results on 04h. Same comparison as A. | Cheaper operand OUTs and readable status, but needs another free port. Full calls still exceeded the mailbox budget. |
| C, persistent selections | Use 07h. Select context, DE and DMA independently with 53h, 54h and 55h. Check status for each. Retain selections across general calls and EOF. | Smaller penalty on a DMA change. Largest guest and AVR code, more state to invalidate. |

### How many port accesses replace one DMA transfer?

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

### File loops on Rev 6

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

### PIP and the expander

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

### Linked and assembled sizes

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

## Hybrid experiments on 2026-12-21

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

### Mixed callers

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

### Shorter guest paths and native reuse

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

### Hybrid Rev 6 file timings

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

### Paired no-SD measurements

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

### Memory usage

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

### Physical CP/NET copies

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

## Compatibility checks for the trials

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

## Expander traffic on Rev 6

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

### Instrumented status-only CP/NET result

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

## Verification and limitations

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
checks for this plan.

[five operand OUTs]: #how-many-port-accesses-replace-one-dma-transfer
[mixed callers]: #mixed-callers
[file trials]: #hybrid-rev-6-file-timings
[no-SD trials]: #paired-no-sd-measurements
[installed PIP copies]: #physical-cpnet-copies
[counters]: #instrumented-status-only-cpnet-result
[code growth]: #memory-usage

[hybrid timings]: dma-interface/hybrid-trials.csv
[hybrid sizes]: dma-interface/hybrid-sizes.csv
[alternatives]: #alternatives-tested
[run order]: #benchmark-run-order
[earlier measurements]: #exploratory-results-on-2026-12-21
[compatibility cases]: #compatibility-checks-for-the-trials
[07h measurements]: #how-many-port-accesses-replace-one-dma-transfer
[file loops]: #file-loops-on-rev-6
[existing interface]: ../../../../reference/dma-and-byte-io.md#make-a-dma-transaction
[SNIOS requesters]: ../../../romwbw-port.md#cpnet-on-the-combo-disk
[PIP]: ../../../hardware-validation.md#time-a-cpm-file-copy
[Rev 6 test setup]: ../../../hardware-validation.md#run-the-checks
[DMA tests]: ../../../../../firmware/test/dma_mock_test.c
[raw timings]: dma-interface/trials.csv
[PIP traces]: dma-interface/workloads.csv
[SIMH migration]: simh-pseudo-device.md#retiring-redundant-dma-services
[BDOS and FatFs operation]: ../../../../reference/dma-and-byte-io.md
[Rev 6]: ../../../../../firmware/lib/bus/bus_rev56.h
[expander driver]: ../../../../../firmware/lib/iox/mcp23s17.c
[memory transfer]: ../../../../../firmware/lib/bus/memory.c
[bdos.c]: ../../../../../firmware/lib/emulation/bdos/bdos.c
[earlier PIP traces]: iorq-optimization.md#individual-file-and-bus-operations
[HDSK]: ../../../../reference/dma-and-byte-io.md#simh-hard-disk-controller-fdh
[deferred bus work]: ../../../firmware-architecture.md#from-a-port-write-to-a-dma-reply
[existing three ports]: ../../../../reference/dma-and-byte-io.md#default-ports
[file engine]: ../../../../../firmware/lib/emulation/bdos/record.c
[FatFs handler]: ../../../../../firmware/lib/emulation/fat/fat.c
[guest library]: ../../../../../guest/z80ctrl.asm
[CAT]: ../../../../../guest/cat.asm
[ZSDOS]: ../../../../../guest/zsdos.asm
