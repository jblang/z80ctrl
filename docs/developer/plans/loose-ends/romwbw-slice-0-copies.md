# Slow RomWBW slice 0 copies

**Open · 2026-12-23.** Some Rev 6 runs copy files on RomWBW slice 0 about 0.8
to 1.7 s slower than usual. The cause is unknown. Next, repeat the smoke test
on current firmware with the same card.

## Original plan

Find out whether the firmware, the ROM or the SD card causes the slow copies.
If it's the firmware or ROM, fix it. If it's the card, say so in the
[timing instructions] so that nobody mistakes it for a regression. Work starts
from `e6184ff`.

## What the runs show

The smoke test uses `PIP` to copy 130 records from K: to A: and back, then
repeats the pair. Times are in seconds. [copies.csv] has all 104 passing runs
from December 18 to 21 that recorded both pairs.

| Run | Firmware | K: to A: | A: to K: | Repeat K: to A: | Repeat A: to K: |
| --- | --- | ---: | ---: | ---: | ---: |
| Usual range | Several builds | 2.73–2.96 | 2.28–2.37 | 2.73–2.98 | 2.28–2.38 |
| `20261218-162343` | Disk work, before the SIMH changes | 4.615 | 2.509 | 2.971 | 2.339 |
| `20261220-095700` | Stock `2edb69e`, third of three runs | 3.522 | 3.372 | 2.794 | 2.306 |
| `20261220-105640` | `1to1` partition trial, third of three runs | 3.542 | 3.488 | 2.796 | 2.309 |
| `20261221-002640` | SIMH trial, 85,922 bytes | 3.524 | 3.459 | 2.786 | 2.285 |
| `20261221-004822` | SIMH trial, 85,646 bytes | 3.528 | 3.324 | 2.789 | 2.284 |
| `20261221-094256` to `124341` | Four SIMH builds | 3.50–3.57 | 3.36–3.42 | 3.51–3.55 | 3.37–3.46 |
| `20261221-140846` | `5d40b1b` (88,556 bytes) with a new ROM | 3.933 | 3.705 | 3.906 | 3.693 |
| `20261221-172046` | Same firmware source, next ROM | 2.749 | 4.015 | 2.784 | 2.319 |

- **Unchanged firmware can be slow.** The first two runs of the same stock
  build on December 20 took 2.82 and 2.80 s from K: to A:. The third took 3.52.
- **It predates the SIMH work.** The slowest first copy was on December 18.
- **The same firmware source gave different results.** Slice 0 repeats were
  slow in the first run with a new ROM and normal in the next one.
- **The slow times cluster.** On December 20 and 21, before the ROM changed,
  slow K: to A: copies took 3.50–3.57 s, with nothing between them and the
  usual range.
- **Later runs differ from earlier ones.** In the five slow runs up to 00:48 on
  December 21, only the first pair was slow. The next runs, from 00:59 to
  01:08, were normal. From 09:42 to 14:08 the repeats were slow too. The SIMH
  clock and interrupt build was installed in between.
- **Single copies can be slow.** In five runs, only the repeat to K: was slow
  on slice 0, at 3.14–3.17 s. The usual range leaves these out.
- **The RAM disk rules out a general slowdown** in most runs. `MD0:` copies on
  slice 0 took 2.85–2.89 s whether or not the card copies were slow. The
  exceptions were 2.974 s at 09:42 and 3.436 s in the first run with a new ROM.
  That ROM used 50 Hz interrupts and the next one a [polled timer], which may
  explain the slower RAM disk.
- **Slice 3 varies separately.** On December 20 and 21 its usual times were
  about 1.97 and 1.19 s and its slow times about 2.74 and 2.25. Three first
  copies on December 18 and 19 took about 3.8 s.

The timing varies with unchanged firmware, which points to the card or the
position of the files on it. That is not proven, and it doesn't explain why
four consecutive builds were slow on every slice 0 copy. The [compiler flag
trials] also recorded isolated slow card writes and one write that waited long
enough to overflow the record timer.

The runner records the host's Git revision, not the installed firmware. Several
of these runs used trial builds from uncommitted sources.

## Steps

1. The two runs on December 22 (`20261222-125941` and `20261222-152221`)
   stopped because `/TESTS/WORK/MARK.TXT` was missing. Check which card is
   fitted and [prepare it][prepare the card] if necessary.
2. Run the current firmware five times with `run_board.py run --repeat 5` and
   compare the runs with [copies.csv]. Note the firmware hash.
3. If any run is slow, use the [diagnostic build] to count SD waits and sectors
   for a slow and a normal copy. Equal sector counts with longer waits point to
   the card. More sectors or seeks point to the firmware, ROM or file layout.
4. Repeat with a fresh copy of the same files on a newly formatted card, then
   on a different card.
5. If the slow copies follow a build rather than a card, alternate that build
   with its predecessor. Start with the first clock and interrupt build.

This is finished when repeated runs show what the slow copies follow and the
result is either fixed or explained in the timing instructions.

[compiler flag trials]: ../complete/firmware/avr-compiler-flags.md
[copies.csv]: romwbw-slice-0-copies/copies.csv
[diagnostic build]: ../../measuring-performance.md#time-debugger-operations-and-sequential-records
[polled timer]: ../complete/firmware/simh-pseudo-device.md#changes-since-completion
[prepare the card]: ../../hardware-validation.md#prepare-the-card
[timing instructions]: ../../measuring-performance.md#compare-timings
