# AVR compiler and linker flags

**Open · 2026-12-17.** The initial comparison is complete. Keep uniform
`-Os`, LTO, shared call prologues and linker relaxation. Preserve the
explicit inline and noinline directives during code experiments.
The [current baseline](firmware-optimization.md#current-baseline)
is `f115218` with 83,260 flash bytes and 4,103 static SRAM bytes.

**Next.** Wait for the [code trials](firmware-optimization.md#work-order)
to finish. Then [repeat the screen](#recheck-the-avr-settings-on-the-final-code)
on that revision. Reuse the host tests for identical source and features.
AVR flag changes need AVR measurements.

See the [flag reference](#flag-reference) for a short explanation of
each setting and links to the compiler and linker manuals.

## Selection record

The baseline before fast seek used 82,314 flash bytes and 3,867
static SRAM bytes. The three size flags were `-mstrict-X`,
`-flto-partition=1to1` and `-fno-move-loop-invariants`.

| Finalist | Flash change | Evidence and decision |
| --- | ---: | --- |
| Three size flags and local `-O2` on `bus/io.c` | −966 | Selector round trips improved 3.12%. All four PIP ranges overlapped. Slower watches, counted hits and sequential reads ruled it out. |
| `-mstrict-X` with `-O2` on `bus/io.c` and `bus/z80.c` | −16 | The short trials looked promising. The full test exposed a repeatable watch slowdown and long SD waits made copy times variable. |
| `-O2` on those two bus modules alone | +322 | Long step tests improved about 3.4%. No clear gain in regular file copies. Keep the simpler uniform flags. |

Compare file workloads and regressions individually. A mean percentage
across unrelated microbenchmarks can help screen builds but cannot
decide which one to ship. Keep FatFs configuration and source fixed
when comparing flags. Test any promising module-specific setting alone
before combining it with a code change.

## Ranked experiments

Run these on the final accepted code. Use one
[build comparison](../../firmware-build.md#compare-avr-compiler-and-linker-options)
for the named candidates. Compare each with uniform `-Os` first, group
identical HEX files and reserve board time for distinct finalists. The earlier
[selection record](#selection-record) still applies during code work.

| Rank | Experiment | Potential payoff | Effort |
| ---: | --- | --- | --- |
| 1 | Apply `-O2` to one changed hot module | A shorter transfer loop could help every block or record | Low. Existing candidates isolate each module. |
| 2 | Recheck shared prologues and relaxation | Thousands of flash bytes were at stake in the first screen | Low. Four linked builds, usually no extra board runs. |
| 3 | Isolate the three size flags | Earlier individual savings ranged from 252 to 706 bytes | Low to build, moderate to rule out regressions |
| 4 | Compile only FatFs `ff.c` at `-O2` | Useful across file workloads only if CPU work accounts for appreciable time | Moderate. Requires a separate build and file timings. |
| 5 | Recheck explicit inlining on a new flag set | Recover flash or reduce calls without inflating every DMA stack frame | Many builds, fewer distinct images to inspect |

1. **Changed loops.** Compare `O2-bus-memory`, `O2-emulation-dma` and
   `O2-bus-io` separately, and also include the hot modules rewritten in
   Order 2 (`lib/avr/avr_spi.c`, `lib/iox/mcp23s17.c`,
   `lib/emulation/cpmfs.c`, and `lib/emulation/diskimg.c`). Start with the
   module that accounts for the most time in the final disk and bus profiles.
   Inspect the linked loop or dispatcher, then compare cycles per operation
   and both PIP directions on both slices. Drop a larger image if the only
   gain is in a selector microbenchmark.
2. **Link layout.** Compare `Os`, `no-prologues`, `no-relax` and
   `no-prologues-no-relax`. Measure flash deltas from `Os` on this
   revision and compare them with the [earlier deltas](#avr-compiler-and-linker-settings).
   Count short calls in the changed paths. Keep both settings if disabling
   either still costs flash and leaves the hot paths unchanged.
3. **Size flags.** Try `no-loop-invariants`, `strict-x` and
   `partition-1to1` individually. Look for extra work inside transfer
   loops, register saves and longer calls in the [watch path](#follow-up-flag-comparison).
   Relink a promising partition change three times from the same objects
   and record each checksum. Combine only settings that survive the
   record, I/O and debugger checks on their own.
4. **File library.** First separate CPU time from SD waits in the
   [file calls](../complete/firmware/disk-io-optimization.md#isolated-file-calls). If CPU
   time warrants a test, replay the recorded build changing only the
   optimization level for `lib/fatfs/ff.c`. This needs a separate
   trial outside the script's five hot modules. Keep FatFs source,
   configuration, disk adapter and link flags fixed. Compare 128-byte
   records, 512-byte reads and full copies through close. Reject extra
   flash without a repeatable gain in regular file operations.
5. **Inlining after a flag change.** Hold the new flags fixed for the
   [one-directive comparisons](#recheck-inlining-after-flag-changes).
   Inspect `record_io` and `bdos_execute` first, and include the directives
   added in Order 2 (`always_inline` CS/SPI helpers in `mcp23s17.c` and
   `NOINLINE open_record_slow` in `cpmfs.c`). Compare the stack reserved by
   `execute` even for `SYS_INFO`. Reject savings that reproduce the large
   frame on every request. Verify the surviving directives together before
   selecting the final build.

## Original plan

Assess compiler and linker settings before and after code changes.
Measure distinct finalists under the [shared test procedure](firmware-optimization.md#schedule-the-comparisons).
Preserve correct behavior, hot-path speed and readability. Prefer the
smaller linked image when performance is equivalent.

## AVR compiler and linker settings

The first builds at `7e0fc5d` used separate output directories. The
compiler and linker commands confirmed the selected flags. All four
images differed and used 3,867 bytes of static SRAM (+0).

| Shared prologues | Relaxation | Flash bytes | Δ vs stock |
| --- | --- | ---: | ---: |
| On | On | 82,314 | +0 |
| On | Off | 83,242 | +928 |
| Off | On | 88,282 | +5,968 |
| Off | Off | 89,084 | +6,770 |

### Screen compiler and linker options

The initial [flag comparison](../../firmware-build.md#compare-avr-compiler-and-linker-options)
covered global flags, combinations and per-module overrides beyond
the original project settings.
The extended screen produced 75 distinct HEX files from 85 builds
including stock. It reproduced all 68 images from the initial screen.
Ten options matched stock byte for byte. Skip those board runs.

| Change from stock | Flash delta | Static SRAM delta |
| --- | ---: | ---: |
| `-mstrict-X` | −338 | +0 |
| `-flto-partition=1to1` | −252 | +0 |
| Both | −588 | +0 |
| `-fno-move-loop-invariants` | −706 | +0 |
| All three | −1,174 | +0 |
| `-O2` throughout | +11,480 | −4 |
| `-O3` throughout | +44,030 | −23 |
| `-O2` for the five hot modules | +1,022 | +0 |
| `-O3` for the five hot modules | +6,022 | +0 |
| `-O2` for `bus/io.c` only | +214 | +0 |
| First two flags with `-O2` for `bus/io.c` | −372 | +0 |
| All three with `-O2` for `bus/io.c` | −966 | +0 |

Global `-O2` and `-O3` cost too much flash to pursue before the local
options. Applying `-O2` separately to `bus/memory.c`, `bus/z80.c`,
`emulation/dma.c` and `util/disasm.c` cost 176, 108, 212 and 308 bytes
respectively. Inspect each function and its callers. Check the loops
for extra work when disabling loop-invariant motion. Include `-O3`
where the resulting code justifies the extra space. Compare each
distinct finalist on the board and [reevaluate inlining](#recheck-inlining-after-flag-changes).

Keep shared prologues and relaxation in the comparison. The
[stock build](../../../../firmware/avr.ini) enables shared call prologues
(`-mcall-prologues`) and relaxation (`-mrelax` and `-Wl,--relax`). Test
each option alone, both together and neither. Keep the toolchain, features and
other flags fixed.

Repeat the [disassembler size comparison](../complete/firmware/disassembler-size.md#measurement-method)
by running the same screen with `PLATFORMIO_BUILD_FLAGS=-DFEAT_DISASM=0`
in a new directory. Across all 85 configurations, enabling the decoder
cost 1,954 to 2,662 flash bytes. It cost 1,962 bytes on both stock and
the leading candidate. That cost rose to 2,270 bytes with `-O2` on
`util/disasm.c` and 2,320 with `-O2` on all five modules.

The AVR flags have no effect on the host executable. Reuse the host run
and the stock hardware baseline for the first comparison. Run the full
set of benchmarks and board checks for each promising configuration on the
same board, card and clock. Follow the [same schedule](firmware-optimization.md#schedule-the-comparisons)
for the final comparison.

Keep the original stock results for the final comparison. After reviewing
inlining, record which settings best meet the [priorities](firmware-optimization.md#original-plan)
and why. Use the selected settings for all code-level experiments.

On an earlier 101,316-byte baseline, linker relaxation saved 854 flash bytes,
shared call prologues saved 5,484 and the combined link saved 6,442. On
the 92,472-byte shared BDOS build, the combined link used 87,364 flash
bytes (−5,108) with static SRAM at 3,949 bytes in both builds.

### How to read the archived screens

The [first build comparison](avr-compiler-flags/compiler-results.csv)
uses `stock` for uniform `-Os` (`cbeb0bb5e55d`). In the
[extended recheck](avr-compiler-flags/recheck-extended.csv) the
label `stock` instead identifies the two-module `-O2` control
(`b6c96243db0c`). Its `Os` row is the original reference. Compare
absolute sizes or match hashes before using the delta columns.
The expanded screen had 91 rows and 80 distinct images. The explicit
two-module entry duplicated the new control.

| Supporting data | How to compare the samples |
| --- | --- |
| [Additional builds](avr-compiler-flags/builds.csv) | Compare flash, SRAM and HEX hashes within a series. Each series has its own control. |
| [Initial board screen](avr-compiler-flags/hardware-results.csv) | Match the image and operation before comparing the three batches. Units vary by operation. |
| [Timed smoke tests](avr-compiler-flags/timed-results.csv) | Compare the first finalist with stock. Divide cycle totals by count. Preserve whole-copy times in seconds. |
| [Follow-up screen](avr-compiler-flags/follow-up.csv) | Five samples in cycles per operation for each of seven diagnostic builds. |
| [Finalist verification](avr-compiler-flags/verification.csv) | Compare `strict-x+O2-bus-io+O2-bus-z80` with the stock means. Only the candidate's individual runs appear here. |
| [Local optimization](avr-compiler-flags/local.csv) | Compare `stock` and `local` with and without diagnostics. The [step trials](../complete/firmware/debugger-optimization/stepping.csv) cover the separate debugger changes. |
| [Directive trials](avr-compiler-flags/inlining.csv) | Compare each removal with the baseline row for the same flag set. The source lines refer to the tested snapshot. |

The following ten individual settings reproduced the original stock
HEX. Check for identical images again after code changes.

- `-fipa-cp-clone`, `-fno-ipa-ra`, `-fno-caller-saves`
- `-fno-inline-atomics`, `-fno-inline-functions`
- `-fno-schedule-insns`, `-fno-schedule-insns2`
- `-fno-tree-loop-distribute-patterns`, `-fno-tree-loop-distribution`,
  `-fno-tree-loop-if-convert`

Other size results from the original screen help narrow the final pass.
Disabling LTO cost 2,942 flash and 4 static SRAM bytes. Global `-O1`
cost 11,174 flash bytes and saved 24 static SRAM bytes. The global
`-flto-partition=one` and `none` alternatives saved 174 and 100 flash
bytes respectively with no static SRAM change. These figures alone
give no timing result.

### Diagnostic results

All 30 [board batches](../../hardware-validation.md#time-bus-operations)
passed with the AVR at 20 MHz, Z80 at 10 MHz, UART0 at 115200 baud,
the packed bank register at 78h and card E94E-A264 version `11f053528bf1`.
Each row gives the verified diagnostic HEX SHA-256 prefix and the mean
AVR cycles per operation over three batches. Each batch included 4,096
of each guest operation. The last two builds measured five cycles for
an empty interval and the others measured six. The totals include that
overhead.

| Build | HEX prefix | Selector write | Selector read | SYS_INFO |
| --- | --- | ---: | ---: | ---: |
| Stock | `ae63a9e83184` | 109.1 | 108.1 | 4,558.2 |
| `-mstrict-X` | `9d3800aa27ab` | 109.1 | 108.1 | 4,525.9 |
| `-flto-partition=1to1` | `3faea2e62ce9` | 111.1 | 111.1 | 4,532.7 |
| Both | `89c1ea4959b7` | 111.1 | 111.1 | 4,500.6 |
| `-fno-move-loop-invariants` | `3619f1c97892` | 109.1 | 108.1 | 4,540.8 |
| All three | `38d2dd3e49d5` | 115.1 | 108.0 | 4,491.9 |
| `-O2` on five hot modules | `a49c4b91847f` | 99.1 | 104.1 | 4,511.7 |
| `-O2` on `bus/io.c` | `a4138e0dcd65` | 99.0 | 104.2 | 4,550.9 |
| First two flags plus local `-O2` on `bus/io.c` | `fc08c62cf0d9` | 98.1 | 103.1 | 4,496.3 |
| All three plus local `-O2` on `bus/io.c` | `852210242d4e` | 99.1 | 104.1 | 4,486.6 |

The smallest build slowed selector writes. Compiling just `bus/io.c`
at `-O2` recovered that time. The first candidate for full testing
was `strict-x+partition-1to1+no-loop-invariants+O2-bus-io`.
Its uninstrumented image uses **81,348 flash bytes (−966)** and
**3,867 static SRAM bytes (+0)**. Applying `-O2` across all five modules made single
bytes and within-page records slower and added 1,022 flash bytes.

The direct tests used 256 operations per batch. Each pair gives the
read and write means. Rates include timer overhead for a single byte
or a 128-byte record.

| Operation | Stock cycles | Candidate cycles | Stock B/s | Candidate B/s |
| --- | ---: | ---: | ---: | ---: |
| Port | 762 / 791 | 753 / 782 | — | — |
| Byte | 866 / 872 | 847 / 852 | 23,100 / 22,947 | 23,624 / 23,463 |
| Within a page | 2,648 / 2,906 | 2,626 / 2,887 | 966,939 / 880,877 | 974,932 / 886,777 |
| Across a page | 2,908 / 3,167 | 2,886 / 3,145 | 880,420 / 808,388 | 887,105 / 814,054 |
| Across a bank | 2,907 / 3,167 | 2,886 / 3,145 | 880,653 / 808,303 | 887,167 / 814,029 |
| Across a window | 5,540 / 5,794 | 5,457 / 5,710 | 462,116 / 441,845 | 469,163 / 448,346 |

### Uninstrumented comparison

AVRDUDE verified stock `cbeb0bb5e55d` and the leading candidate
`bf7fa9311415` on the same board and card. Each guest command checked
4,096 results. The times below include loading and console output.
The selector guest checks one read per write.

| Command and build | Run 1 (s) | Run 2 (s) | Run 3 (s) | Mean (s) |
| --- | ---: | ---: | ---: | ---: |
| `benchio` stock | 0.111951 | 0.111966 | 0.111971 | 0.111963 |
| `benchio` candidate | 0.108457 | 0.108458 | 0.108509 | 0.108475 |
| `bench` stock | 1.267987 | 1.268056 | 1.268050 | 1.268031 |
| `bench` candidate | 1.253901 | 1.254019 | 1.254108 | 1.254009 |

The candidate cut whole-command time by 3.12% for selector round trips
and 1.11% for `SYS_INFO`. These times include the [guest wait](../complete/firmware/iorq-optimization.md#measuring-guest-wait-times).
The linked `mem_read_page` and `mem_write_page` instruction
sequences were unchanged. `iorq_dispatch` grew from 226 to 250 bytes,
`record_io` shrank from 1,128 to 1,096 and `breakwatch` shrank from
1,164 to 1,132. The debugger loop shrank from 504 to 498 bytes.

All ten smoke tests passed, including GREET stops, the 40 [PIP copies](../../hardware-validation.md#time-a-cpm-file-copy),
readback and cleanup. The first session ran stock first and the second
ran the candidate first. Both sessions used the same verified images.
Each row gives seconds per 130-record copy over five runs per image.

| Slice and direction | Stock mean | Stock range | Candidate mean | Candidate range | Time change |
| --- | ---: | ---: | ---: | ---: | ---: |
| 0, K to A | 3.4540 | 3.4479–3.4589 | 3.4638 | 3.4498–3.4766 | +0.28% |
| 0, A to K | 2.7186 | 2.6994–2.7490 | 2.7125 | 2.6972–2.7220 | −0.23% |
| 3, K to A | 4.6136 | 4.6072–4.6239 | 4.6309 | 4.6152–4.6465 | +0.37% |
| 3, A to K | 2.2113 | 2.1895–2.2401 | 2.2049 | 2.1878–2.2175 | −0.29% |

The candidate took slightly longer on average reading from K and
slightly less time writing to K. All four ranges overlap. These
whole-copy times alone do not establish a speed change.

### Debugger and sequential records

Three [timed smoke rehearsals](../../hardware-validation.md#time-debugger-operations-and-sequential-records)
passed after accounting for PIP's temporary extension on writes. On the
host, a step averaged 532 ns, a counted hit 334 ns and a watch 3,004 ns.
Reads and writes averaged 3,613 and 4,317 ns on slice 0 and 3,638 and
3,904 ns on slice 3. Failed rehearsals with incomplete counts are excluded.

The new diagnostic stock image `8e99a7eea966` used 87,040 flash bytes
(+4,726 over regular stock) and 3,917 static SRAM bytes (+50). The
candidate `a799a2ddb301` used 86,022 flash bytes (−1,018) and 3,917
static SRAM bytes (+0) against diagnostic stock. The debugger adds
327 bytes of local arrays during its test. Peak stack use is unmeasured.

All six board runs passed, including the GREET stops, 24 PIP copies,
readback and cleanup. The table gives the mean and range of AVR cycles
per operation over three runs per image. Each run checked 16 steps,
128 hits in groups of eight, 16 watched NOPs and 130 successful records
per slice and direction. Watch timing includes formatting and queueing
the listing and ends before the final UART drain.

| Operation | Stock mean | Stock range | Candidate mean | Candidate range | Time change |
| --- | ---: | ---: | ---: | ---: | ---: |
| Step | 1,834.0 | 1,834.0–1,834.0 | 1,817.0 | 1,817.0–1,817.0 | −0.93% |
| Counted hit | 796.6 | 796.5–796.7 | 798.5 | 797.6–799.2 | +0.24% |
| Watch | 9,499.0 | 9,489.9–9,508.4 | 9,546.7 | 9,545.0–9,548.2 | +0.50% |
| Slice 0 read | 27,749.7 | 27,747.9–27,752.4 | 27,796.3 | 27,791.8–27,802.6 | +0.17% |
| Slice 0 write | 31,239.9 | 29,744.7–33,907.2 | 32,630.5 | 29,047.1–39,700.7 | +4.45% |
| Slice 3 read | 28,052.5 | 28,039.4–28,061.0 | 28,108.3 | 28,099.4–28,116.2 | +0.20% |
| Slice 3 write | 34,865.4 | 31,610.6–36,519.9 | 34,906.3 | 31,958.2–40,763.6 | +0.12% |

At 20 MHz, the read and write rates in bytes per second were
92,253 / 81,947 on slice 0 and 91,257 / 73,425 on slice 3 for stock.
The candidate gave 92,098 / 78,454 and 91,076 / 73,339 respectively.
These rates cover dispatch through handoff, including file identification.
The write ranges overlap. More write samples would not change the
decision given the repeatable debugger and read slowdowns.

After testing, AVRDUDE verified all 131,072 flash bytes against the
original backup. No logic analyzer was connected, so the interval
from /IORQ assertion to /BUSACK release remains unmeasured.

### Follow-up flag comparison

The candidate used `call` in place of `rcall` when `debug_loop` called
`bus_status` and when `bus_status` called `spi_exchange` four times.
This happened in both the regular and diagnostic builds. Removing
`-fno-move-loop-invariants` alone left the five longer calls in place.
Restoring the default LTO partitioning recovered all five short calls.

Relinking the same objects three times reproduced both regular HEX
files and diagnostic stock every time. The candidate's diagnostic HEX
changed on each link, even with a fixed `-frandom-seed` on the linker
command. The board ran all three repetitions on one verified upload.
Keep that checksum with those results.

The [flag script](../../firmware-build.md#compare-avr-compiler-and-linker-options)
reproduced all seven regular images and all seven diagnostic images
from the temporary builds. Each regular image used 3,867 static SRAM
bytes (+0). Three host batches and a timed smoke rehearsal passed
before the board comparison.

All 35 short board batches passed. Each included the bus tests,
checked guest requests, debugger timings and GREET. Compare the five
run means below in AVR cycles per operation. These images include the
record instrumentation, so use the new stock row for every comparison.
All empty intervals took six cycles.

Every variant kept the default LTO partitioning. The modules listed
use `-O2` under `lib/bus/`. The rest of the build uses `-Os`.
The two size flags are `-mstrict-X` and `-fno-move-loop-invariants`,
applied globally. Flash deltas use the regular images.

| Size flags | `-O2` modules | Flash Δ | Diagnostic HEX | Selector write / read | SYS_INFO | Step | Counted hit | Watch |
| --- | --- | ---: | --- | ---: | ---: | ---: | ---: | ---: |
| None | None | +0 | `8e99a7eea966` | 112.2 / 112.1 | 4,558.3 | 1,835.3 | 796.1 | 9,538.9 |
| None | io | +214 | `5577d55704b9` | 101.1 / 106.1 | 4,550.7 | 1,834.0 | 795.9 | 9,532.6 |
| None | io, z80 | +322 | `d9ccc2e1cb43` | 101.1 / 106.1 | 4,550.7 | 1,823.8 | 774.4 | 9,537.9 |
| `-mstrict-X` | io | −124 | `0a3cb794c258` | 101.1 / 106.1 | 4,519.2 | 1,835.4 | 796.1 | 9,565.7 |
| `-mstrict-X` | io, z80 | −16 | `23f6171eb36b` | 101.1 / 106.1 | 4,519.2 | 1,821.3 | 774.6 | 9,557.6 |
| Both | io | −726 | `8523be716094` | 102.1 / 107.1 | 4,510.0 | 1,828.7 | 795.1 | 9,581.4 |
| Both | io, z80 | −624 | `11472b5d8464` | 102.1 / 107.1 | 4,510.2 | 1,816.7 | 772.8 | 9,574.5 |

To choose which image to test at length, first check for slower
operations with nonoverlapping ranges. Both builds disabling loop
invariant motion took longer on port reads, 763.5 and 763.7 cycles
against 762.5. Among the remaining builds, the mean percentage gain
across the 18 operations was highest for `strict-x+O2-bus-io+O2-bus-z80`.
Use individual timings for the acceptance decision.

The finalist cut selector write and read times by 9.84% and 5.36%,
`SYS_INFO` by 0.86%, steps by 0.76% and counted hits by 2.69%.
The watch mean rose 0.20% with overlapping ranges (9,506–9,588
and 9,522–9,607 cycles). Port and memory means changed by less
than 0.04% each and their ranges overlapped.

The [timed smoke test](#debugger-and-sequential-records) exposed a
repeatable watch slowdown on the finalist. All three runs passed.
Watches averaged 9,536.7 cycles (9,530.8–9,548.0), up 0.40% from
9,499.0 on stock. Record reads averaged 27,722.8 and 28,036.8 cycles
on slices 0 and 3. Writes averaged 30,518.5 and 31,500.0 cycles.
The UART transmit interrupt calls `uart_tx_next`, which now pushes
and pops two extra registers. Omitting `-mstrict-X` on the UART source
and link while keeping it on other sources reproduced the same HEX.
Drop this flag and check `O2-bus-io+O2-bus-z80` in the full workload.

The regular image `a70796c9f337` used 82,298 flash bytes (−16)
and 3,867 static SRAM bytes (+0). Five runs averaged 0.111755 seconds
for `benchio` and 1.262303 for `bench`. All 20 PIP copies passed.
Mean times in seconds for K to A and A to K were 3.7897 and 2.7407
on slice 0 and 5.2780 and 2.2755 on slice 3. The last two runs
included 6.2603 and 6.2665 seconds reading from K on slice 3 after
three runs near 4.62 seconds. Keep the slow samples and repeat the
stock measurements before comparing another image.

Three fresh regular stock runs passed. The first timed stock run then
reported an incomplete batch after a 4.427-second write on slice 0.
Cleanup passed and the entire original flash verified. Exclude that
run. A single SD wait longer than 210 ms can overflow the original
record timer.

### Local optimization of the bus modules

The [extended record timer](../../hardware-validation.md#time-debugger-operations-and-sequential-records)
originally counted Timer1 wraps during record tests only. It checked
a forced wrap before each slice. A host test checked all 16,711,680
valid tick values, a pending overflow and saturation. Three timed rehearsals
passed. Compare diagnostic results only between images with this timer.

The regular `O2-bus-io+O2-bus-z80` image `b6c96243db0c` uses
82,636 flash bytes (+322) and 3,867 static SRAM bytes (+0) against
the original `-Os` image `cbeb0bb5e55d`. The flag script reproduced
the original 85 regular images. The expanded screen produced 80
distinct images from 91 builds. The disassembler costs 2,012 flash
bytes with local `-O2`, up from 1,962 bytes.

Five runs per regular image gave these means. Each guest command
checks 4,096 results. Each [debugger run](../complete/firmware/debugger-optimization.md#debugger-trials) checks
the final breakpoint and includes the listing and prompt.

| Command | Original mean (ms) | Local mean (ms) | Change |
| --- | ---: | ---: | ---: |
| `benchio` | 112.861 | 111.800 | −0.94% |
| `bench` | 1,268.918 | 1,268.955 | <0.01% |
| `step 4096`, opcode fetch | 139.526 | 134.823 | −3.37% |
| `step 4096`, memory read | 143.392 | 138.501 | −3.41% |
| `step 4096`, unmatched read watch | 139.602 | 134.854 | −3.40% |

Three regular smoke tests per build passed all 24 copies, readback
and cleanup. Mean seconds per copy changed from 3.4622 to 3.4640
and 2.7256 to 2.7116 on slice 0, and from 4.6131 to 4.6025 and
2.1968 to 2.1975 on slice 3 (K to A, then A to K). All ranges overlap.

The extended diagnostic images were `1bcf55bdc2a9` (87,272 flash
bytes) and `cde7e8fd137f` (87,812, +540). Both used 3,918 static
SRAM bytes (+0). Five short runs per build showed 18.0% faster
selector writes and 14.1% faster reads inside the dispatcher. The
size of that gain depends on the instrumentation. Prefer the regular
guest timings above when estimating its effect.

Three timed smoke runs per build passed all 24 copies. Record read
means changed by at most 0.05%. Writes averaged 34,864 versus 29,195
cycles on slice 0 and 32,953 versus 35,252 on slice 3. The differences
went in opposite directions. Even the larger difference amounts to
37 ms across 130 writes. **Keep uniform `-Os`.** The extra 322 bytes
and per-file build settings brought no clear whole-copy improvement.

### Recheck inlining after flag changes

Whenever AVR optimization flags change, first measure the new build with
the existing directives to isolate the effect of the flags. Then hold the
new flags fixed and compare each explicit `inline`, `always_inline` and
`noinline` with GCC's default choice for that function. Include macros
such as `DISASM_INLINE`, `NOINLINE` and `MEMSTREAM_NOINLINE`. Preserve
linkage and unrelated attributes such as `noclone`.

Test one directive at a time against the same baseline for that flag set.
Group identical HEX files before scheduling board time. For different
images, inspect the [function and its callers](../complete/firmware/disassembler-size.md#disassembler-inlining)
even when the byte counts match.

Use the [code optimization checks](firmware-optimization.md#choose-and-verify-a-code-optimization)
for promising changes. Record which directives still help and verify the
combined result since inlining decisions can interact.

The first screen tested 58 directive sites individually in temporary
source copies for stock and both combinations with local `-O2`. For
each build, 27 trials reproduced the original HEX and 31 changed it.
Static SRAM stayed at 3,867 bytes in every trial. Removing `NOINLINE`
from `record_io` cost 124 bytes on stock and 156 on the leading candidate.
For `append_operand` it cost 70 and 46 bytes. Keep both directives.
Letting GCC decide for `bdos_execute`, `diskimg_init` and `spi_xfer`
saved 62, 32 and 10 bytes respectively on the candidate.

All three have the same caller, [`execute`](../../../../firmware/lib/emulation/dma.c).
The linked AVR instructions show how many bytes it reserves on entry
for locals and saved registers, excluding the return address and callees.
Each trial reproduced the HEX from the first screen.

| Let GCC decide for | Stock flash delta | Stock stack bytes | Candidate flash delta | Candidate stack bytes |
| --- | ---: | ---: | ---: | ---: |
| None | +0 | 21 | +0 | 21 |
| `bdos_execute` | −76 | 188 | −62 | 188 |
| `diskimg_init` | −16 | 39 | −32 | 37 |
| `spi_xfer` | −12 | 21 | −10 | 21 |

Keep `NOINLINE` on the first two. Inlining them reserves extra stack
on every DMA request, even `SYS_INFO`. These figures describe the
entry to `execute` only. The peak also depends on which calls follow.

Repeating all 58 trials for each [follow-up build](#follow-up-flag-comparison)
gave 28 identical and 30 changed HEX files when only `bus/io.c` used
`-O2`. Including `bus/z80.c` gave 35 identical and 23 changed images.
Letting GCC decide for `spi_xfer` saved 10–12 bytes with SPI headers disabled.

The host passed `Z8CTEST spi-mock` with slow three-byte and fast 256-byte
transfers. With the same `IOX_SPI_MASKS=0x10,0,0,0,0,0,0` on the AVR,
GCC kept `spi_xfer` separate either way. Removing `NOINLINE` reproduced
the same HEX in each pair for stock, the first candidate and the two
`-mstrict-X` follow-ups with only `bus/io.c` at `-O2`. Leave the
directives alone during the flag comparison.

## Recheck the AVR settings on the final code

Once the code changes are complete, repeat the [compiler and linker
comparison](#avr-compiler-and-linker-settings) on the final revision.
The new code layout can affect how many calls the linker can shorten
and how much shared prologues save. If the flags change, [recheck
inlining](#recheck-inlining-after-flag-changes) before recording the
final choice and why. Check all hot paths and the full smoke test on
the chosen build, filling any gaps in the recorded results.

Compare the starting and final code with the same flags to isolate the
effect of the code changes. Then report the overall change in flash,
static SRAM and average hardware timings from the original stock build
to the final build with the chosen settings.

## Flag reference

The [comparison script](../../../../firmware/scripts/avr_flags.py) tests
single options and combinations. Each flag below links to the GCC 7.3.0
manual, GCC option definitions or GNU ld documentation. The tables
describe what the option requests. A change in settings can still
produce an identical HEX. For the two links to `common.opt`, search
for `finline-atomics` or `ftree-scev-cprop`.

### Optimization levels and AVR instructions

| Flag | Effect |
| --- | --- |
| [`-Os`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-Os) | Favors small code. Starts with most of `-O2` and avoids several transformations that tend to increase size. |
| [`-O1`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-O1) | Enables a basic set of speed and size optimizations with less compiler work. |
| [`-O2`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-O2) | Adds more analysis and optimization for speed, including across functions. |
| [`-O3`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-O3) | Adds more aggressive inlining and loop transformations. These can duplicate code. |
| [`-mmcu=atmega1284p`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/AVR-Options.html#index-mmcu) | Selects the target chip, its instruction set and device-specific link settings. |
| [`-mcall-prologues`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/AVR-Options.html#index-mcall-prologues) | Shares register save and restore routines between functions to reduce repeated instructions. |
| [`-mrelax`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/AVR-Options.html#index-mrelax) | Tells the assembler and linker to allow shorter AVR calls and jumps when the destination is close enough. |
| [`-Wl,--relax`](https://sourceware.org/binutils/docs/ld/Options.html#index-_002d_002drelax) | Requests relaxation directly at link time. PlatformIO passes `-mrelax` only when compiling this project. |
| [`-mstrict-X`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/AVR-Options.html#index-mstrict-X) | Restricts the AVR X pointer to native addressing modes. This avoids extra instructions to emulate a constant offset. |
| [`-maccumulate-args`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/AVR-Options.html#index-maccumulate-args) | Reserves stack space for outgoing arguments once per function, reducing stack adjustments at calls. |
| [`-mbranch-cost=1`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/AVR-Options.html#index-mbranch-cost-1), [`-mbranch-cost=2`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/AVR-Options.html#index-mbranch-cost-1) | Sets the compiler’s estimate of branch cost to 1 or 2. A higher value favors alternatives to branching. |

### Link-time optimization and layout

Link-time optimization (LTO) lets GCC optimize across source files.
Partitioning controls how GCC divides the program for code generation.
Changing the layout can move a call outside the range of `rcall`.

| Flag | Effect |
| --- | --- |
| [`-flto`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-flto) | Saves GCC’s intermediate code in the objects and optimizes it together at link time. |
| [`-fno-lto`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-flto) | Disables LTO. The script also removes the plugin and LTO object options for this comparison. |
| [`-fuse-linker-plugin`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fuse-linker-plugin) | Lets the linker tell GCC which symbols it needs, including those in static libraries. |
| [`-fno-fat-lto-objects`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ffat-lto-objects) | Omits the extra copy of native code from LTO objects. Linking these objects requires LTO support. |
| [`-ffat-lto-objects`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ffat-lto-objects) | Keeps native code alongside the LTO representation. The [module report](../complete/firmware/code-size-optimization.md#linked-image) uses it to identify symbol owners. |
| [`-flto-partition=1to1`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-flto-partition) | Follows the original source file boundaries when dividing the program. |
| [`-flto-partition=one`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-flto-partition) | Sends the program through the partitioning machinery as one partition. |
| [`-flto-partition=none`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-flto-partition) | Skips partitioning and runs optimization and code generation in the link-time compiler process. |
| [`-ffunction-sections`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ffunction-sections) | Gives each function its own section so the linker can discard it independently. |
| [`-fdata-sections`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fdata-sections) | Places each data object in a separate section so unused data can be discarded. |
| [`-Wl,--gc-sections`](https://sourceware.org/binutils/docs/ld/Options.html#index-_002d_002dgc_002dsections) | Removes unreachable input sections from the linked image. |
| [`-Wl,--sort-section=name`](https://sourceware.org/binutils/docs/ld/Options.html#index-_002d_002dsort_002dsection_003dname) | Sorts matching input sections by name, which can change the distance between functions. |
| [`-frandom-seed`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Developer-Options.html#index-frandom-seed) | Supplies a seed for GCC-generated identifiers to help reproduce builds. A fixed seed alone did not stabilize the [diagnostic link](#follow-up-flag-comparison). |

### Inlining and analysis across functions

GCC uses `-fno-` to disable a particular optimization. Some links point
to the manual entry for the corresponding positive option. Other passes
can still produce similar code.

| Flag | Effect |
| --- | --- |
| [`-finline-limit=20`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-finline-limit), [`-finline-limit=60`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-finline-limit), [`-finline-limit=120`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-finline-limit) | Adjusts inlining thresholds in GCC’s estimated instruction units. Use these as estimates when comparing linked code. |
| [`-fno-inline`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fno-inline) | Suppresses inlining except for functions marked `always_inline`. |
| [`-fno-early-inlining`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fearly-inlining) | Skips early expansion of small wrappers before the main inlining decisions. |
| [`-fno-inline-functions`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-finline-functions) | Disables the general search for profitable functions to inline. |
| [`-fno-inline-functions-called-once`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-finline-functions-called-once) | Disables the special preference for inlining a static function with one call site. |
| [`-fno-inline-small-functions`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-finline-small-functions) | Disables the rule favoring expansion when a function body looks smaller than the call. |
| [`-fno-partial-inlining`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fpartial-inlining) | Disables copying just part of a function into its caller. |
| [`-fno-inline-atomics`](https://raw.githubusercontent.com/gcc-mirror/gcc/releases/gcc-7.3.0/gcc/common.opt) | Disables inline expansion of `__atomic` operations that could use lock-free instructions. |
| [`-fipa-cp-clone`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fipa-cp-clone) | Allows specialized copies of functions for known constant arguments. |
| [`-fipa-pta`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fipa-pta) | Analyzes what pointers can refer to across function calls. |
| [`-fno-ipa-cp`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fipa-cp) | Disables propagation of constant arguments between functions. |
| [`-fno-ipa-icf`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fipa-icf) | Disables merging equivalent functions and read-only objects. |
| [`-fno-ipa-ra`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fipa-ra) | Disables reusing caller-saved registers that GCC knows a callee leaves untouched. |
| [`-fno-ipa-sra`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fipa-sra) | Disables rewriting function parameters to drop unused arguments or pass individual values instead of aggregates. |

The [directive trials](#recheck-inlining-after-flag-changes) also vary
source annotations. [`inline`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Inline.html) suggests expanding a function at its calls.
[`always_inline`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Common-Function-Attributes.html#index-always_005finline-function-attribute) requires expansion of eligible direct calls.
[`noinline`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Common-Function-Attributes.html#index-noinline-function-attribute) blocks expansion and [`noclone`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Common-Function-Attributes.html#index-noclone-function-attribute) blocks specialized copies.

### Branches, registers and instruction ordering

| Flag | Effect |
| --- | --- |
| [`-fno-guess-branch-probability`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fno-guess-branch-probability) | Turns off heuristic estimates of which branch is more likely. |
| [`-fno-reorder-blocks`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-freorder-blocks) | Disables rearranging basic blocks to reduce branches along likely paths. |
| [`-fno-jump-tables`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Code-Gen-Options.html) | Avoids dispatching a `switch` through a table of jump targets. |
| [`-fno-tree-switch-conversion`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-switch-conversion) | Disables replacing simple `switch` assignments with data lookups. |
| [`-fno-code-hoisting`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fcode-hoisting) | Disables moving a computation shared by several paths ahead of the branch. |
| [`-fno-crossjumping`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fcrossjumping) | Disables sharing identical instruction sequences at the ends of control-flow paths. |
| [`-fno-tree-tail-merge`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-tail-merge) | Disables merging common endings earlier, while GCC still works with higher-level expressions. |
| [`-fno-caller-saves`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fcaller-saves) | Disables keeping values across calls by saving and restoring call-clobbered registers around each call. |
| [`-fno-split-wide-types`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fsplit-wide-types) | Keeps the register pieces of a wide value together during allocation. |
| [`-fno-schedule-insns`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fschedule-insns) | Disables instruction reordering before register allocation. |
| [`-fno-schedule-insns2`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fschedule-insns2) | Disables the second scheduling pass after register allocation. |

### Loops and expressions

The `tree` passes work on GCC’s higher-level program representation.
Later passes work on operations closer to the target instructions.

| Flag | Effect |
| --- | --- |
| [`-fno-move-loop-invariants`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fmove-loop-invariants) | Disables the later pass that moves calculations unchanged across iterations out of loops. |
| [`-fno-tree-loop-im`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-loop-im) | Disables the earlier pass that moves invariant expressions such as eligible calls out of loops. |
| [`-fno-tree-loop-optimize`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-loop-optimize) | Disables the main group of higher-level loop optimizations. |
| [`-fno-tree-loop-ivcanon`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-loop-ivcanon) | Disables creation of a standard loop counter to simplify iteration-count analysis. |
| [`-fno-tree-loop-if-convert`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-loop-if-convert) | Disables attempts to remove conditional branches from inner loops. |
| [`-fno-tree-loop-distribution`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-loop-distribution) | Disables splitting a loop into separate loops for independent operations. |
| [`-fno-tree-loop-distribute-patterns`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-loop-distribute-patterns) | Disables separating patterns such as array initialization for replacement with a library call. |
| [`-fno-tree-scev-cprop`](https://raw.githubusercontent.com/gcc-mirror/gcc/releases/gcc-7.3.0/gcc/common.opt) | Stops propagating values inferred from how variables change on successive iterations. |
| [`-fno-gcse`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-fgcse) | Disables a low-level pass that reuses expressions computed in other basic blocks. |
| [`-fno-tree-fre`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-fre) | Disables eliminating expressions already computed on every incoming path. |
| [`-fno-tree-pre`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-pre) | Disables eliminating expressions already computed on some incoming paths. |
| [`-fno-tree-bit-ccp`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-bit-ccp) | Disables propagation of known individual bits and pointer alignment. |
| [`-fno-tree-copy-prop`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-copy-prop) | Disables replacing copies of values with their original sources. |
| [`-fno-tree-dominator-opts`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-dominator-opts) | Disables simplifications based on earlier blocks that every path to the current block must visit. |
| [`-fno-tree-forwprop`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-forwprop) | Disables substituting earlier expressions into later uses to simplify them. |
| [`-fno-tree-sra`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-sra) | Disables breaking local aggregates into separate scalar values. |
| [`-fno-tree-ter`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-ter) | Disables substituting a temporary’s defining expression at its single use before generating instructions. |
| [`-fno-tree-vrp`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Optimize-Options.html#index-ftree-vrp) | Disables propagating known value ranges to simplify comparisons and bounds checks. |

### Build controls

The [AVR configuration](../../../../firmware/avr.ini) and comparison script
also use these options to select inputs, diagnostics and link behavior.
Keep them fixed within a comparison unless testing that specific change.
[`-Werror=`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Warning-Options.html#index-Werror_003d) promotes the named warning to an error.

| Flag | Effect |
| --- | --- |
| [`-std=gnu11`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/C-Dialect-Options.html#index-std-1) | Compiles C11 with GNU extensions. |
| [`-D`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Preprocessor-Options.html#index-D) | Defines a preprocessor macro. `-DBENCHMARK` adds diagnostics and `-DFEAT_DISASM=0` omits the disassembler. |
| [`-I`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Directory-Options.html#index-I), [`-L`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Directory-Options.html#index-L) | Adds a header search directory or a library search directory, respectively. |
| [`-Wall`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Warning-Options.html#index-Wall) | Enables a set of common warnings. |
| [`-Werror=return-type`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Warning-Options.html#index-Wreturn-type) | Treats missing or inappropriate function return values as errors. |
| [`-Werror=uninitialized`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Warning-Options.html#index-Wuninitialized) | Fails the build on uses GCC diagnoses as uninitialized. |
| [`-Werror=maybe-uninitialized`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Warning-Options.html#index-Wmaybe-uninitialized) | Also fails when GCC finds a path on which a value may be uninitialized. |
| [`-Werror=incompatible-pointer-types`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Warning-Options.html#index-Wincompatible-pointer-types) | Rejects pointer conversions GCC diagnoses as incompatible. |
| [`-Wl,`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Link-Options.html#index-Wl) | Passes the following comma-separated arguments to GNU ld through the GCC driver. |
| [`-Wl,--start-group`](https://sourceware.org/binutils/docs/ld/Options.html#index-groups-of-archives) and [`-Wl,--end-group`](https://sourceware.org/binutils/docs/ld/Options.html#index-groups-of-archives) | Mark a group of archives for repeated searches to resolve circular references. |
| [`-lm`](https://gcc.gnu.org/onlinedocs/gcc-7.3.0/gcc/Link-Options.html#index-l) | Links the math library. |
