# Disk I/O optimization

**Complete · 2026-12-20.** Fast-seek maps, six ranked optimizations and three
follow-up milestones shortened disk and file operations on Rev 6. Two RomWBW
copies on slice 3 now take about half as long as on the original firmware.
Host and board checks passed, with the exceptions under [Limits](#limits).

The final build in `2cb86d8` used 85,886 bytes of flash and 3,873 bytes of
static SRAM, not counting stack and heap (HEX `83f411bbf2ad`). The
[code size work] later reduced both. The [full plan] has the original
instructions, every results table and the longer design notes.

## Outcome

**What changed.**

- **Cluster maps.** FatFs walks the whole FAT chain to seek backward. Mounting
  an image now builds a two-extent map, so seeks need no FAT reads. Hard disks
  came first (`a22d0cd`). Floppy images later used the same slots
  (`e469503`).
- **SPI and bus setup.** The AVR SPI clock went back to 10 MHz, the buffer
  loops overlap the SPI shift, and redundant port expander writes are skipped
  (`7c3f622`). Page copies between the AVR and the guest save four cycles per
  byte (`4f7bf1d`).
- **CP/M files on FAT.** A record read from an open file no longer rebuilds
  its path (`0e51361`). Opening a file walks the directory once instead of
  twice, and asking for a file's size no longer syncs it (`2cb86d8`).
- **Disk image sync.** A RomWBW block write commits the data to the card
  without rewriting the FAT directory entry. Returning to the monitor syncs
  every mounted image in full (`2cb86d8`).

**Upgrading.** `mount` opens only existing files of a
[recognized size](#recognized-fixed-image-sizes) and never extends them.
Prepare blank images on the PC before copying them to the card. See the
[monitor commands] for the current rules.

### Results

Regular Rev 6 firmware, means of three runs. K is the CP/NET drive and A is
the disk image. Slice 0 runs CP/M 2.2 and slice 3 runs CP/M 3. Debugger and
port I/O work landed between the two series, so each has its own baseline.

| Measurement | Ranks 1–6, `8631492` → `e469503` | Milestones 1–3, `d6fdab0` → `2cb86d8` |
| --- | ---: | ---: |
| Flash, bytes | 83,094 → 83,682 (+588) | 85,822 → 85,886 (+64) |
| Static SRAM, bytes | 4,099 → 4,123 (+24) | 3,871 → 3,873 (+2) |
| Slice 0 K to A, s | 3.199 → 2.917 | 2.923 → 2.741 (−6.2%) |
| Slice 0 A to K, s | 2.551 → 2.290 | 2.298 → 2.299 |
| Slice 3 K to A, s | 2.321 → 2.107 | 2.114 → 1.946 (−7.9%) |
| Slice 3 A to K, s | 1.329 → 1.186 | 1.175 → 1.485\* |
| SIMH floppy check, s | 8.873 → 6.598 (−25.6%) | 6.532 → 6.544 |
| BDOSTEST, s | 0.594 → 0.471 | 0.470 → 0.462 |

\*One run stalled at 2.042 s. The others took 1.194 and 1.218 s.

Before either series, the first cluster maps cut the pair of slice 3 copies
from 6.810 to 3.714 s (−45.5%) and the slice 0 pair from 6.188 to 5.834 s
(−5.7%).

### Decisions

Flash and SRAM changes are against the previous kept build.

| Stage | Change | Decision | Flash | SRAM | Reason |
| --- | --- | --- | ---: | ---: | --- |
| Fast seek | Two-extent maps on hard disk images | Kept, `a22d0cd` | +812 | +236 | Slice 3 copies −45.5%, slice 0 −5.7% |
| Rank 1 | 10 MHz SPI and overlapped buffer loops | Kept, `7c3f622` | −2 | 0 | 512-byte reads about −28%, writes −43% |
| Rank 2 | Shorter port expander writes | Kept, `7c3f622` | +186 | 0 | Port and byte access −41% to −47%, copies about −1% to −2% |
| Rank 3 | Simpler page loops | Kept, `4f7bf1d` | −12 | 0 | Block writes −23.0%, record reads −23.3% |
| Rank 4 | `FF_FS_TINY=0` | Rejected without a board trial | | +11,264 | Leaves about 1,021 bytes for stack and heap |
| Rank 4 | 512-byte read cache for CP/M files | Reverted | +466 | +520 | Under 0.5% on real programs |
| Rank 4 | Benchmarks for repeated copies, standalone files and compilers | Kept, `efad9d5` | 0 | 0 | Needed to judge the cache |
| Rank 5 | Direct match for an open file | Kept, `0e51361` | +280 | +24 | About 2,250 cycles less per record read |
| Rank 6 | Maps for floppy images | Kept, `e469503` | +136 | 0 | Floppy reads −35.5%, writes −58.9% |
| Milestone 1 | Fixed image sizes | Kept, `2cb86d8` | † | † | A mount can't create or extend an image |
| Milestone 1 | `zero` command | Dropped | | | User decision. No other reason was recorded |
| Milestone 2 | Sync the card, not the FAT entry, after each block | Kept, `2cb86d8` | † | † | Sync time −54.8% to −62.2% against `e469503` |
| Milestone 3 | One directory walk per open | Kept, `2cb86d8` | † | † | Opens −36.8% against `e469503` |
| Polish | Code layout and merged error paths | Kept, `2cb86d8` | −254 | 0 | See [the breakdown](#polish) |
| Polish | `resolve_file()` for file size and close | Reverted | +314 | | Helps only uncached files while another slot is open |
| Polish | Inline Altair sector write | Reverted | +42 | | Saves under 1 ms per Altair copy |

†Milestones 1–3 together added 318 bytes of flash and 2 bytes of SRAM before
the polish.

### Lessons

- **A second caller can cost far more than its call.** Calling `disk_ioctl()`
  from the disk image code stopped GCC 7.3 from specializing it for its only
  other caller. That kept 890 bytes of code. A separate `disk_sync()` brought
  back 764 of them.
- **Measure real programs before adding a buffer.** The read cache cut a
  worst-case copy by 67.3% and left the compilers and assemblers unchanged.
- **Find the slow part first.** Seeks took 46.8% of a slice 3 copy, and 83% of
  floppy read time was in 549 sector loads. Neither was in the byte loop.
- **Coalescing alone can lose.** Combining expander writes slowed single port
  accesses until the helpers they call were forced inline.
- **Compare times taken the same way.** The menu and Altair times come from two
  sources. See [the timing change](#timing-change).
- **SD cards stall.** Occasional writes take a second or more. Keep them in
  the mean, show the range and don't draw conclusions from the affected row.

### Limits

- All board runs used one prepared card and one Rev 6 board. The maps were
  tested on fragmented images only on the host.
- The third `d6fdab0` compiler run reset the AVR in `zas.com`, so that
  baseline has two runs. A Rank 5 diagnostic run also reset the AVR during the
  RAM disk check. Neither cause was recorded. Later runs passed.
- Clang wasn't installed, so the `avr-headers` check was skipped.
- The long sync samples [described below](#where-the-current-copies-spend-time)
  were never explained.

**When to reopen.** Reconsider building maps at mount only if
[startup becomes a problem](#deferred-romwbw-startup-experiment) with several
images. Reconsider file buffering if a real program spends its time in
alternating small reads and writes. No follow-up is required.

## Original plan

Speed up RomWBW disk images, standalone CP/M programs on FAT, CP/NET and
Altair floppies, in that order, without giving up correctness or sequential
speed. The first pass was to leave the FatFs code and the disk adapter alone
and work through [configuration options] and hot paths. The
[shared acceptance checks] applied to every trial.

- Rank changes by time saved across a verified workload. Judge speed on
  regular firmware and use diagnostic builds to find the cost.
- Run each trial on the host first, then compare at least three board runs.
- Stop if fewer calls or faster byte transfers leave the regular workload
  unchanged.
- Keep sync after every block write, error recovery, media changes and shared
  access correct. Check the files again after a remount.
- Keep slow samples and include the final close in each total.

The follow-up milestones widened the scope to the disk adapter and to `mount`.
They were to stop rewriting the FAT directory on every block, sync images on
return to the monitor, remove the extra directory walk and fix image sizes.
FatFs itself changed only in its configuration.

The follow-up also proposed `zero <file> <size> [fill]` to create blank
images on the board. It would have refused to overwrite a file and written in
small chunks to limit stack use. It was dropped before implementation.

## Follow-up Milestones 1–3 results (vs `d6fdab0`)

| Build | Flash | Static SRAM | HEX |
| --- | ---: | ---: | --- |
| `d6fdab0` | 85,822 | 3,871 | `8715b0bdab1a` |
| Milestones 1–3, sync through `disk_ioctl()` | 86,904 (+1,082) | 3,873 (+2) | `6bce5046b460` |
| Milestones 1–3 with `disk_sync()` | 86,140 (+318) | 3,873 (+2) | `e1770bebc8ee` |
| Final | 85,886 (+64) | 3,873 (+2) | `83f411bbf2ad` |

**Why `disk_sync()` exists.** `ff.c` was the only caller of `disk_ioctl()`, so
link-time optimization could reduce it to the sync case. A second call from
`diskimg.c` kept `mmc_disk_ioctl` (774 bytes) and an out-of-line
`rcvr_datablock` (116 bytes). Adding `mmc_disk_sync()` (44 bytes) and
`disk_sync()` removed both and saved 764 bytes. An earlier estimate of +192
bytes for the milestones was wrong. It counted all 116 bytes of
`rcvr_datablock` as bloat, although 90 of them had only moved out of
`mmc_disk_read`.

**Regular firmware.** Seconds, three runs each except as noted.

| Workload | `d6fdab0` | Final [range] | Change |
| --- | ---: | --- | ---: |
| Slice 0 K to A | 2.9228 | 2.7414 [2.7316–2.7481] | −6.2% |
| Slice 0 K to A, repeated | 2.9097 | 2.7441 [2.7363–2.7481] | −5.7% |
| Slice 3 K to A | 2.1142 | 1.9464 [1.9463–1.9466] | −7.9% |
| Slice 3 K to A, repeated | 2.1325 | 1.9656 [1.9512–1.9809] | −7.8% |
| Slice 3 A to K | 1.1749 | 1.4847\* [1.1941–2.0417] | +0.3098 s\* |
| `seqread.com` | 0.1910 | 0.1852 [0.1851–0.1854] | −3.0% |
| `pip.com` on FAT | 0.5032 | 0.5108 [0.4853–0.5249] | +1.5% |
| `altcopy.com` | 1.1958 | 1.1979 [1.1667–1.2347] | +0.2% |
| Altair `PIP` | 1.7706 | 1.7722 | flat |
| HI-TECH C build | 67.422 | 67.172 [67.122–67.248] | −0.4% |
| All compiler and assembler builds | 89.404\* | 87.996 [87.813–88.157] | −1.6%\* |

\*Includes an SD card stall. The one in the `d6fdab0` builds was about 2.2 s
in the M80 and L80 run. The `d6fdab0` build times have two samples. The
HI-TECH C ranges don't overlap.

**Diagnostic firmware**, against `e469503`. Sync for the 37 blocks written in
each K to A copy fell from 262–274 ms to 101–118 ms (−54.8% to −62.2%). The
12 opens in BDOSTEST fell from 75.33 to 47.59 ms (−36.8%). Opening the file
in `seqread.com` fell from 12.61 to 6.53 ms (−48.2%). In one run the `altcopy`
reads took 2.605 s against 0.841 and 0.871 s.

These figures come from the raw samples. The original table averaged running
means instead of the three samples and gave −52.8% to −62.4% for sync and
−36.7% for opens.

### Polish

These changes took the build from 86,140 to 85,886 bytes. The individual
figures were measured at the time and don't add up exactly.

| Kept | Flash |
| --- | ---: |
| `prepare_block_slot()` out of line, so the slot offset is computed once | −74 |
| One error path in `diskimg_sync_all()`, plus its message string | −32 and about −29 |
| `detect_format()` out of line. `diskimg_mount` needs 5 slot multiplies instead of 11 | −50 |
| One cache scan in `op_open()` and `open_cached()` | −30 |
| File attribute stored before the path, within reach of short instructions | −14 or more |
| Sync handled before the card status check | −8 |

### Sizing and sync policy

This is the design as completed. Later work moved the code. The disk image
handler is now split between [image.c] and [sector.c], the CP/M file code is
under [bdos/][cache.c], and `diskimg_sync_all()` is `simh_image_sync_all()`.

#### Recognized fixed image sizes

| Format | Lengths in bytes |
| --- | --- |
| Altair and SIMH floppies, 137-byte sectors | 337,568 (77 tracks) or 1,113,536 (254 tracks) |
| RomWBW floppies, 512-byte sectors | 368,640, 737,280, 1,182,720, 1,228,800 or 1,474,560 |
| RomWBW hard disks, 512-byte sectors | Any other nonzero multiple of 512, up to the block limit |

Neither 137-byte size is a multiple of 512, so the formats can't collide.
RomWBW floppy sizes are matched before hard disks. The SIMH work later added
a hard disk layout with 128-byte sectors, and the monitor now rejects the
512-byte floppy sizes.

#### Write and sync behavior across storage paths

| Path | During writes | On close or unmount | On return to the monitor |
| --- | --- | --- | --- |
| RomWBW blocks | Write to the card, then `disk_sync()` | Flush and close | Full `f_sync()` |
| Altair and SIMH floppies | Buffered by FatFs, no sync per sector | Flush and close | Flush and full `f_sync()` |
| CP/M files on FAT | No sync per record | Close, or eviction from the cache. A search syncs before reading the directory | All files closed |
| Monitor and ACIA files | No sync per write | Close, detach or explicit sync | All files closed |

A block write never changes an image's length or clusters, so the directory
entry can wait for the full sync on return.

### Deferred RomWBW startup experiment

Building a map reads the whole cluster chain. In a host test with three
images it took 197 sector reads per image, even for one that was too
fragmented to map. An unused image costs the same at startup. This was
accepted and the experiment was not run.

Revisit it only if startup becomes a problem with several images.

1. Trace the first block request on each unit through the first prompt and
   both copies. If the guest touches every drive at startup, deferring the map
   only moves the wait.
2. If some images stay idle, compare mapping at mount with mapping on the
   first valid access. Try once per mount and clear the state on remount.
3. Check the drive mask, late reads and writes on an idle drive, read-only
   media and injected map errors.

Only a map with too many extents may fall back to ordinary seeks. Reject a
change that hides a media error or improves only the menu time.

## Current baseline

The `d6fdab0` and final builds above superseded the `e469503` baseline that
ended Ranks 1–6. Use the [code size work] for the build that followed them.
These `e469503` times (HEX `24547a9e20ba`, 83,682 bytes of flash and 4,123 of
SRAM) are the reference for Ranks 1–6. Menu, prompt and session start at
`romwbw`, and a session ends after the second copy.

| Slice | Boot menu | CP/M prompt | K to A | A to K | Both copies | Session |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 2.044 | 3.691 | 2.917 | 2.290 | 5.207 | 12.395 |
| 3 | 2.044 | 3.826 | 2.107 | 1.185 | 3.292 | 9.601 |

RAM disk copies, which don't touch the card, took 2.858 and 2.185 s. They
changed by less than 2% from `8631492` to the final build.

### Timing change

Before Trial 1a, regular runs recorded only the copy times. Menu and Altair
times had to come from the event log, which includes typing the command to the
guest. Later runs also record them from the final Enter, a change committed in
`db8121c`. The K and A copy times always started at Enter and are comparable
throughout. Typing adds about 0.07 s to the menu and 0.29 s to an Altair `PIP`.
The logs of later runs give both times.

| Altair `PIP`, s | `8631492` | `7c3f622` | `e469503` | `83f411bbf2ad` |
| --- | ---: | ---: | ---: | ---: |
| Event log | 3.076 | 2.683 | 2.092 | 2.066 |
| Runner | | 2.393 | 1.802 | 1.772 |

Ranks 1–6 therefore cut the Altair copy by 32.0% in event log time. The
original summary compared 3.076 with 1.802 s, which overstates the gain.

### Supporting evidence

| Data | Coverage |
| --- | --- |
| [Trial builds] | Sizes and HEX prefixes from `8631492` to the final build, including reverted trials. No size was recorded for the superseded `e4676dcdd3cd` |
| [Trial runs] | Run IDs, with failed and superseded runs |
| [Trial timings] | Each sample from regular smoke and compiler runs |
| [Trial diagnostics] | Each sample from the diagnostic builds |
| [Cache sectors] | Host sector counts for the Rank 4 buffering options |
| [Fast seek samples] | `016ca8e` against `a22d0cd` |
| [Earlier diagnostics] | File, block, record and floppy timings by run |
| [Isolated file calls][primitives] | Early host and board times per FatFs call |
| [Block timing] | Block, seek and sync times before the maps |
| [Host seeks], [mapped seeks] and [block ranges] | Sector traffic and request order on the host. In the mapped seeks, offset 4294967295 requests map creation, and empty copy fields mark calls outside the four timed copies. |
| [Stock samples] | Original firmware timings |
| [Run log] and [firmware images] | Full run details and hashes for the kept builds |

The trial tables were extracted from the raw board reports, which are kept
only on the development PC. The FatFs upgrade has its own [comparison] from
`a22d0cd` to `f115218`.

### Where the current copies spend time

This breakdown is from `f115218`, after the first maps and before Ranks 1–6.
Times are milliseconds per copy, from three diagnostic runs. Sync is part of
the write time. Running the guest and reading file metadata also take time. The
last column covers only the 130 successful CP/NET records.

| Slice, copy | Block reads | Block writes | Sync | Backward seeks | Forward seeks | CP/NET records |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0, K to A | 718.52 | 903.75 | 832.42 | 0.76 | 0.36 | 180.68 |
| 0, A to K | 662.19 | 0 | 0 | 0.28 | 0.36 | 255.81 |
| 3, K to A | 331.12 | 360.47 | 289.41 | 0.49 | 0.24 | 182.61 |
| 3, A to K | 227.07 | 0 | 0 | 0.18 | 0.12 | 203.34 |

**Keep the long sync samples.** The same 37 sync calls on slice 0 took 1.914,
0.309 and 0.274 s in the three runs. With the slow run, the pair of copies
averaged 9.83% longer than on `a22d0cd`. The cause is unresolved. It happened
again in the Rank 4 baseline, with totals of 1.896 s on slice 0 and 0.990 and
1.890 s on slice 3.

The four copies make 240, 221, 114 and 77 block reads. Saving one cycle per
byte would gain 11.8 ms on the slice 0 pair and 4.9 ms on slice 3. The runs
themselves varied by 16.4 and 34.4 ms, so a change that small can't be seen
in copy times.

### PIP automation still needed

This work was finished in Rank 4 (`efad9d5`). The smoke test in [checks.py]
now does the following.

- Repeats each copy without remounting, using `RPT0.BIN` and `RPT3.BIN`.
- Runs `SEQREAD.COM`, `PIP.COM` and `ALTCOPY.COM` as standalone programs on
  FAT. `ALTCOPY` alternates one read with one write.
- Checks the size and timestamp of the standalone copy.

The `--apps` option in [apps.py] builds programs with M80 and L80, Z80ASM and
SLRNK, and HI-TECH C 3.09. Before this, the only standalone `PIP` time was a
single 0.648 s check at `f115218`.

## Rank 1 and Rank 2 results

Commit `b712f96` had cleared `SPI2X` on the classic AVRs and halved the
ATmega1284P's SPI clock from 10 to 5 MHz. Rank 1 set it again for fast
devices and left slow devices alone. It then started each SPI byte before
storing the last one.

Rank 2 skipped expander writes that change nothing, combined writes to the A
and B ports, and forced the chip-select and SPI helpers inline. The combined
writes alone slowed port and byte access by 26–45 cycles. Inlining more than
recovered that.

AVR cycles per operation at 20 MHz. The `59975d0` column is from the
[earlier diagnostics], the last set before Rank 1.

| Operation | `59975d0` | 10 MHz | Overlapped | Streamlined | Combined | Inlined |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 512-byte file read, slice 0 | 38,561 | 30,116 | 27,595 | 27,631 | 27,637 | 27,636 |
| 512-byte file write | 28,299 | 19,265 | 16,009 | 15,996 | 15,987 | 15,971 |
| Port read | | 619.4 | | 400.6 | 440.4 | 334.2 |
| Guest byte read | | 722.6 | | 503.8 | 548.4 | 423.5 |
| `sys-info` request | | 4,118.9 | | 3,614.7 | 3,467.0 | 3,219.8 |
| Debugger step | | 1,531.5 | 1,528.0 | 1,215.0 | 1,058.0 | 882.5 |

The two ranks together cut RomWBW copies by 7.1% to 10.0%, the Altair `PIP` by
12.8% and BDOSTEST by 19.0%. Rank 1 gave all of the Altair gain and about 75%
to 84% of the copy gains. Rank 2 took the slice 0 K to A copy from 2.999 to
2.962 s and left the Altair `PIP` at 2.68 s. Its value is in short port, memory
and debugger operations.

SD card stalls affected two of the three runs with the 10 MHz clock alone
(copies of 3.083, 3.847 and 4.716 s) and one BDOSTEST with overlapped loops
(0.942 s against 0.508 and 0.476 s). They remain in the samples.

## Rank 3 results

The page loops tested both the end address and wraparound on every byte.
Computing `stop = end + 1` once and looping until `start` reaches it, modulo
256, needs one test. The write loop went from 16 to 12 cycles per byte and the
read loop from 14 to 10. New tests cover single bytes, full pages, unaligned
blocks, bus direction and a failed read that must leave guest RAM alone.

Each of the 652 block reads in a run of four copies writes one full page and
two partial pages of guest RAM. The [bus benchmark] gained 512-byte writes at
both offsets that occur, 4064h and 406Ch, to time exactly that.

| Operation, cycles | Before | Write loop | Both loops | Change |
| --- | ---: | ---: | ---: | ---: |
| 512-byte block write at 4064h | 8,906.4 | 6,861.3 | 6,860.2 | −23.0% |
| 128-byte record write | 2,385.0 | 1,876.7 | 1,876.1 | −21.3% |
| 128-byte record read | 2,198.0 | 2,195.9 | 1,686.5 | −23.3% |

On regular firmware the menu appeared 0.081 s sooner and `loadbin` took 4.3%
less time. Three of the four copies improved by 0.01 to 0.02 s, within their
spread. The fourth had a stall of 3.142 s against 2.302 and 2.303 s.

## Rank 4 results

FatFs shares one sector window among all files (`FF_FS_TINY=1`). Alternating
reads and writes keep displacing it.

**Private buffers were ruled out.** `FF_FS_TINY=0` adds 512 bytes to each of
22 static files, or 11,264 bytes. That leaves about 1,021 bytes for stack and
heap, or 838 on diagnostic builds. Files on the stack grow too, which
overflows it in ZMODEM, XMODEM, `f_copy` and the alias checks. It was used
only on the host as a reference for sector counts.

**A shared read cache was tried and reverted.** One 512-byte cache for CP/M
files cost 466 bytes of flash and 520 of SRAM. On the host it cut sector reads
for a one-for-one copy of 130 records from 267 to 58, and writes from 166 to
69.

| Workload, s | Without cache [range] | With cache [range] | Change |
| --- | --- | --- | ---: |
| `altcopy.com` | 1.2477 [1.2388–1.2650] | 0.4084 [0.3931–0.4184] | −67.3% |
| `seqread.com` | 0.2042 [0.2010–0.2059] | 0.1997 [0.1996–0.1998] | −2.2% |
| `pip.com` | 0.5339 [0.5215–0.5424] | 0.5353 [0.5156–0.5518] | +0.3% |
| M80 and L80 | 16.623 [16.562–16.709] | 16.594 [16.564–16.634] | −0.2% |
| Z80ASM and SLRNK | 4.493 [4.467–4.522] | 4.475 [4.452–4.491] | −0.4% |
| HI-TECH C build | 67.677 [67.598–67.737] | 68.420\* [67.647–69.902] | +1.1%\* |

\*Includes a stall in `linq.com` (20.509 s).

Real programs buffer their own files and spend their time in the Z80. The
fastest runs differed by less than 0.1 s in 88.6 s. One slice 3
copy with the cache stalled and took 3.790 s. One without it took 2.038 s.

## Rank 5 results

Every record request rebuilt the file's path to find its cached handle. Each
slot now holds the 11-character CP/M name and the directory length, and
`open_record()` compares those first. Anything uncertain falls back to the
original lookup in a separate function. Taking the path buffer out of the
common route cut the stack frame of `record_io()` from 204 to 153 bytes.
Tests cover attribute bits, other spellings, invalid names, the root
directory, access upgrades, directory changes and remounts.

| Measurement | `4f7bf1d` | `0e51361` | Change |
| --- | ---: | ---: | ---: |
| `seqread` record read, cycles | 19,119.9 | 16,872.1 | −11.8% |
| CP/NET record read, slice 0, cycles | 20,722.1 | 18,464.7 | −10.9% |
| `altcopy` record write, cycles | 39,934.2 | 36,043.7 | −9.7% |
| `seqread.com`, s | 0.2042 | 0.1911 | −6.4% |
| All compiler and assembler builds, s | 88.793 | 88.310 | −0.5% |

The build ranges don't overlap. Stalls make three rows unreliable.
`altcopy.com` averaged 1.833 s because one run took 3.096 s (the others took
1.193 and 1.209 s). The `pip` record writes averaged 6.3% slower. The baseline
CP/NET writes had their own stalls, up to 978 ms, so their apparent gains of
28% to 67% shouldn't be credited to this change.

## Rank 6 results

A temporary counter split the 75,213 floppy reads in a boot and copy. Loading
a sector took 2,157.4 ms over 549 calls, 83.0% of the time. The other 74,664
reads came from the buffer and took 442.2 ms. Each load was about 7.8 times
slower than an isolated 137-byte read, because only hard disk images had
cluster maps. Floppy images still walked the FAT chain on every backward seek.
The counter was removed afterward, since the existing `floppy-control` row
already tracks the cost per byte.

The fix gave floppy images the same map slots, so it used no more SRAM. It
also skipped seeks to the current position.

| Measurement | `0e51361` | `e469503` | Change |
| --- | ---: | ---: | ---: |
| Floppy read, cycles | 693.0 | 447.1 | −35.5% |
| Floppy write, cycles | 513.0 | 211.1 | −58.9% |
| Boot `CPMTEST.DSK`, s | 0.7550 | 0.6404 | −15.2% |
| Altair `PIP`, s | 2.3930 | 1.8023 | −24.7% |
| SIMH floppy check, s | 7.8113 | 6.5980 | −15.5% |

RomWBW and RAM disk times didn't change beyond their usual spread. The
isolated 137-byte read was 4.3% slower, also within its spread.

## Earlier measurements

These predate the maps and explain why positioning came first.

### Integrated benchmarks

The timed smoke test collects 71 rows from one diagnostic build. At `7e0fc5d`
with the benchmark changes, diagnostic image `a09707dcb127` used 95,554 bytes
of flash and 4,050 of SRAM, and the regular HEX didn't change. The file test
adds 694 bytes to the stack. See the [integrated results] for all rows.

Milliseconds per copy on the board. Block totals include seeks and sync.

| Slice, copy | Whole copy | Local blocks | Backward seeks | Share of copy | Sync | CP/NET records |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0, K to A | 3,481.5 | 1,281.9 | 104.2 | 3.0% | 301.9 | 180.7 |
| 0, A to K | 2,741.7 | 796.6 | 56.4 | 2.1% | 0.0 | 218.2 |
| 3, K to A | 4,637.9 | 2,938.6 | 2,168.4 | 46.8% | 303.5 | 182.7 |
| 3, A to K | 2,243.3 | 1,068.3 | 813.3 | 36.3% | 0.0 | 232.1 |

On slice 3, backward seeks were the largest opportunity. On slice 0, sync took
longer than all the backward seeks. That led to the maps first and to
Milestone 2 later.

In BDOSTEST (618.3 ms), opens averaged 8.34 ms, closes 4.20 ms, searches
3.45 ms, reads 1.26 ms and writes 8.59 ms. Booting and copying on the Altair
floppies made 68,089 data reads (3,074.6 ms), 552 writes (16.7 ms) and 80,143
control accesses (618.8 ms).

### Stock workload timings

Regular firmware `cbeb0bb5e55d` at `016ca8e` is the original reference. Slice
0 copies took 3.462 and 2.726 s, and slice 3 copies 4.613 and 2.197 s. The
menu took 2.320 s. BDOSTEST took 0.619 s and the Altair `PIP` 3.308 s in event
log time. The same `PIP` took 4.484 s with diagnostic timing, so judge speed on
regular builds.

### Isolated file calls

Board means per call from temporary image `fcae9d942ebe`.

| FatFs call | Mean, ms |
| --- | ---: |
| Seek back 16 blocks, slice 0 and slice 3 | 10.894 and 222.424 |
| Seek forward 16 blocks | 0.122 and 0.123 |
| Read 512 bytes in sequence | 1.928 and 1.931 |
| Write 512 bytes | 1.408 |
| Sync after a 512-byte write | 8.588 |
| Read 128 and 137 bytes | 0.584 and 0.682 |
| `f_stat` or read-only `f_open` | 7.560 |

Directory contents, allocation and cache state affect these times. The seek and
512-byte read tests (`back-*`, `forward-*` and `read512-*`) open the image
read-only **without a map**, so they stay slow in later builds. Use the
`slice-*-back` rows for mapped seeks.

### RomWBW host profile

Host traces explain the slow seeks. The host's image layout can differ from the
card's, so they show where to measure and not how long it takes. During the
slice 3 copy to A, `PIP` read the directory at blocks 51,232–51,245 six times
and wrote block 51,246 four times. Eight backward seeks accounted for 808 of
the 831 sectors read while seeking. The slice 0 copies needed 92 and 50 such
reads, and the slice 3 copy back needed 314.

Caching the directory was considered. Holding only its first block would move
the backward seek to the second, and the whole range needs 7,168 bytes. A map
avoids the seeks without holding any data.

A separate board build measured 271 ms for each backward seek on slice 3. See
[block timing].

### Evaluate FatFs fast seek

With `FF_USE_FASTSEEK`, every `FIL` gains a pointer to an optional cluster
map. Each of the eight image slots reserves 24 bytes, enough for two extents.
An image with three or more keeps ordinary seeks. Any other error fails the
mount.

| Regular build | Flash | Static SRAM |
| --- | ---: | ---: |
| Stock `cbeb0bb5e55d` | 82,314 | 3,867 |
| Option alone `a1d3790a5771` | 83,018 (+704) | 3,911 (+44) |
| Option and maps `93d4c8909706` | 83,126 (+812) | 4,103 (+236) |

With RomWBW disabled, both HEX files matched.

Seconds on the board, three runs per build. The prompt and session include a
0.2 s delay in the runner.

| Interval | Stock slice 0 | Mapped slice 0 | Stock slice 3 | Mapped slice 3 |
| --- | ---: | ---: | ---: | ---: |
| Boot menu | 2.320 | 2.737 | 2.320 | 2.737 |
| First CP/M prompt | 4.110 | 4.465 | 5.546 | 4.603 |
| K to A | 3.462 | 3.256 | 4.613 | 2.363 |
| A to K | 2.726 | 2.578 | 2.197 | 1.351 |
| Both copies | 6.188 | 5.834 | 6.810 | 3.714 |
| Session | 14.185 | 14.011 | 16.053 | 10.904 |

**The menu got slower.** It came 0.417 s later. That includes ROM loading and
guest startup, so it only estimates the cost of building the maps. Slice 3 made
that up before its first prompt, which came 0.943 s sooner. Slice 0 reached its
prompt 0.354 s later and saved only 0.174 s over the session. The slice 3 gain
justified the cost.

Diagnostic image `b4cdb55b65f7` confirmed the cause. The eight backward seeks
in the slice 3 copy to A fell from 2,168.4 to 0.486 ms, with the same number
of seeks. BDOSTEST and Altair `PIP` times overlapped the stock ranges.

Host tests used FAT12 images and three 51,380,224-byte FAT32 images with one,
two and three extents. Reading block 51,232 and then 51,230 took 2 sector reads
on the mapped images and 204 on the third. Writes survived a remount in every
case. Other tests covered read-only images, independent drives and a read error
while building the map.

## Verification

- The host suite passed on each kept build. The final tree passed all C mocks,
  71 Python tests, the integration suite, 11 RomWBW cases, the Doxygen audit
  of 7 profiles and the link check.
- Integration tests include undersized and empty floppy images, which `mount`
  must reject.
- Every smoke run counted above passed readback by SHA-256, the clock and
  cleanup. The Altair copy was checked again after a second boot.
- Failed runs are listed with the others in [trial runs]. Besides the two AVR
  resets, one run found no CP/M prompt, one ended when the PC went to sleep
  and one timed out in `m80.com`. Three stopped during setup.

[full plan]:
  https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/firmware/disk-io-optimization.md
[code size work]: code-size-optimization.md
[shared acceptance checks]:
  firmware-optimization.md#choose-and-verify-a-code-optimization
[monitor commands]: ../../../../reference/monitor-commands.md
[bus benchmark]: ../../../measuring-performance.md#time-bus-operations
[configuration options]: ../../../../../firmware/lib/fatfs/ffconf.h
[image.c]: ../../../../../firmware/lib/emulation/simh/image.c
[sector.c]: ../../../../../firmware/lib/emulation/simh/sector.c
[cache.c]: ../../../../../firmware/lib/emulation/bdos/cache.c
[checks.py]: ../../../../../firmware/test/rev6/checks.py
[apps.py]: ../../../../../firmware/test/rev6/apps.py
[trial builds]: disk-io-optimization/trial-builds.csv
[trial runs]: disk-io-optimization/trial-runs.csv
[trial timings]: disk-io-optimization/trial-timings.csv
[trial diagnostics]: disk-io-optimization/trial-diagnostics.csv
[cache sectors]: disk-io-optimization/cache-sectors.csv
[fast seek samples]: disk-io-optimization/fast-seek.csv
[earlier diagnostics]: disk-io-optimization/diagnostics.csv
[primitives]: disk-io-optimization/primitives.csv
[block timing]: disk-io-optimization/block-timing.csv
[host seeks]: disk-io-optimization/host-seeks.csv
[mapped seeks]: disk-io-optimization/mapped-seeks.csv
[block ranges]: disk-io-optimization/block-ranges.csv
[stock samples]: disk-io-optimization/stock.csv
[integrated results]: firmware-optimization/integrated-means.csv
[run log]: firmware-optimization/runs.csv
[firmware images]: firmware-optimization/images.csv
[comparison]:
  ../guest-software-and-storage/fatfs-upgrade/comparison.csv
