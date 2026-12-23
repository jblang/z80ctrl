# Firmware optimization

**Complete · 2026-12-20.** All five orders of the Rev 6 firmware optimization
series are complete, verified, and archived. Final stock Rev 6 firmware
(`b8e808f05828`) uses **84,030 B flash** and **3,835 B static SRAM**
(`+1,716 B` flash and `−32 B` static SRAM vs original `016ca8e`), keeping
uniform `-Os`, LTO, `-mcall-prologues`, `-mrelax`, `-Wl,--relax`, FatFs
R0.16 patch 2, and mount-time fast-seek maps across all image formats.

## Outcome

**What changed.**

- **Order 1 — [IORQ and bus transfers](iorq-optimization.md#outcome)**
  (`59975d0`, `8631492`, `d6fdab0`): tightened the Z80 `/WAIT` poll loop from
  ~41 to `5–6` AVR cycles (`GPIOR0` flags, loop split, `FEAT_TIMER_IRQ=0`),
  replaced `ports[256]` and `assign` with fixed dispatch (`−256 B` SRAM),
  added `survey`, `about features`, and runtime autodetection for banking,
  TMS9918A, and Rev 5/6 J4 wait range, and normalized `FEAT_*` / `BASE` /
  `PORT` flags.
- **Order 2 — [Disk I/O optimization](disk-io-optimization.md#outcome)**
  (`a22d0cd`, `7c3f622`, `4f7bf1d`, `0e51361`, `e469503`, `2cb86d8`): added
  mount-time FatFs fast-seek maps (including floppy images), restored
  `10 MHz` SPI (`SPI2X=1`) with streamlined/coalesced MCP23S17 writes,
  tightened page transfer loops (`−4 cyc/B`), cached warm-hit CP/M record
  lookups (`NOINLINE open_record_slow`), enforced fixed-size `mount`, and
  replaced per-block `f_sync()` with `disk_sync()`/`CTRL_SYNC` and
  `diskimg_sync_all()`.
- **Order 3 — [Debugger optimization](debugger-optimization.md#outcome)**
  (`7da7427`, `ed6ad48`, `369e4b8`): added fast-miss filtering, `F_CPU`-scaled
  delays with `FEAT_DEBUG_SLOW_CPU=0` (CMOS default; `1` for NMOS), and
  `fputs`-based `disasm_mem()`, cutting `narrow-opfetch` `−70.8%` (`676 kHz`
  pure), `narrow-memwr` `−76.0%` (`967 kHz` pure), and `debug-watch` `−36.3%`.
- **Order 4 — [Code size optimization](code-size-optimization.md#outcome)**
  (`2edb69e`): three passes (`NOINLINE` cold helpers and large-frame
  wrappers, `regular_file()`, shared `cli_shared_usages[]`, `open_cached`
  `goto done;`, mergeable `.progmem.str1.1` `PSTR()`, `puts_P`/`putchar`,
  and cold `.data` table removal) saved **1,856 B flash** and **38 B static
  SRAM**, shrinking `bdos_execute`'s entry frame from `188` to `76 B`.
- **Order 5 — [AVR compiler and linker flags](avr-compiler-flags.md#outcome)**
  (`75b559f`): full retest on `2edb69e` (91 extended builds × regular and
  `-DFEAT_DISASM=0`, 10 extra hot modules/`ff.c`, 6 cold-only variants, 19
  Rev 6 `--benchmark` and 6 `--timed-smoke` batches) confirmed uniform `-Os`,
  LTO, `-mcall-prologues`, `-mrelax`, and `-Wl,--relax` with no `avr.ini` or
  directive changes.

**Key Rev 6 results.** Both endpoints use the same uniform `-Os`, LTO,
`-mcall-prologues`, `-mrelax`, and `-Wl,--relax` settings (see
[Measurements](#measurements) for intermediate builds and shared CSVs):

| Metric | Original (`016ca8e` / `f115218`) | Final (`2edb69e`, `b8e808f05828`) | Change |
| --- | ---: | ---: | ---: |
| Regular Rev 6 flash | 82,314 B (`016ca8e`) | 84,030 B | **+1,716 B (+2.08%)** |
| Static SRAM (excl. stack/heap) | 3,867 B (`016ca8e`) | 3,835 B | **−32 B (−0.83%)** |
| Link savings (prologues + relax) | −6,770 B (`7e0fc5d`) | **−7,584 B** | −814 B more saved |
| `bdos_execute` entry frame | 188 B (`2cb86d8`) | **76 B** | **−112 B** |
| Z80 `/WAIT` poll loop | ~41 cyc (`f115218`) | **5–6 cyc** | **~−85%** |
| `selector-in` / `selector-out` | 132.2 / 137.1 cyc (`f115218`) | **69.1 / 73.1 cyc** | **−47.7% / −46.7%** |
| Altair `PIP` (`EX.SUB`) | 3.311 s (`f115218`) | **1.7731 s** | **−1.538 s (−46.4%)** |
| Slice 0 K→A copy (regular, `n=3`) | 3.4622 s (`016ca8e`) | **2.7539 s** | **−0.7083 s (−20.5%)** |
| Slice 0 A→K copy (regular, `n=3`) | 2.7256 s (`016ca8e`) | **2.3133 s** | **−0.4123 s (−15.1%)** |
| Slice 3 K→A copy (regular, `n=3`) | 4.6131 s (`016ca8e`) | **1.9666 s** | **−2.6465 s (−57.4%)** |
| Slice 3 A→K copy (regular, `n=3`) | 2.1968 s (`016ca8e`) | **1.4765 s†** | **−0.7203 s (−32.8%)** |

†Retains one 2.0477 s SD write stall in Pass 3 run 2; clean runs were
`1.1999 s` and `1.1818 s` (mean `1.1909 s`, **−45.8%** vs `016ca8e`).

**Follow-ups and limitations.**

- **Open independent follow-ups** are tracked outside this retired series:
  [NMOS Z80 debugger timing](../../loose-ends/nmos-debugger-timing.md)
  (`FEAT_DEBUG_SLOW_CPU=1` on a physical NMOS CPU) and
  [Memory-wait debugging](../../firmware-features/mwait-debugging.md)
  (wide-range `mwait` support).
- **Optional unmeasured notes:** logic-analyzer capture of `/IORQ` → `/BUSACK`
  ([Measuring guest wait times](iorq-optimization.md#measuring-guest-wait-times))
  and a direct C-level `iox0_set`/`iox0_clear` tail-jump tweak in
  `mcp23s17.c` if ever desired without un-inlining `iox0_read16`
  ([AVR compiler flags](avr-compiler-flags.md#outcome)).
- **Hardware variance:** occasional ~0.8–2.1 s SD card write stalls appear on
  slice 3 writes and `--apps`; all samples are retained in the run logs.

## Original plan

Keep optimizations applicable across board revisions. Use the board
configuration for pin assignments and bank mappings. Leave FatFs
implementation code and the disk adapter unchanged; the
[disk plan](disk-io-optimization.md#original-plan) covers configuration and
targeted build settings.

Follow these priorities in order:

1. **Preserve correctness.** Keep the same results, side effects and error
   handling for the monitor and guest programs.
2. **Preserve or improve hot-path performance.** Judge changes primarily by
   file operations. Measure DMA, byte I/O, memory transfers, IORQ dispatch
   and normal execution to explain the results. Debugger operations have
   lower priority.
3. **Reduce compiled code size.** Count the entire linked flash image,
   including tables, initialized data and library code.
4. **Preserve or improve clarity.** Prefer the simpler implementation when
   measured results are equivalent.

### When to spend flash for speed

A measured hot-path speedup can justify a modest increase in flash. Allow more
room for changes that speed up debugging. Consider a debugger slowdown to save
space only if the firmware is running out of flash.

Before accepting a major increase, weigh the measured gain against the extra
bytes, remaining space and smaller alternatives. Set a flash budget in bytes
before the first such change and deduct each major increase from it. No
budget was needed in this series (~47 KiB remains free on Rev 6).

## Work order

| Order | Plan | Status | Summary & primary result |
| ---: | --- | --- | --- |
| 1 | [IORQ and bus transfers](iorq-optimization.md) | **Complete** (`59975d0`, `8631492`, `d6fdab0`) | Ph 1–3: `85,822 B` flash / `3,871 B` SRAM (`8715b0bdab1a`); `selector-in/out` `−30.3%/−27.7%`, `sys-info` `−3.1%`, `read/write-window` `−6.5%/−6.0%`, Altair `PIP` `−1.99%`, `MD0:` `−3.0/−2.5 ms` vs `0230ec0`. |
| 2 | [Disk I/O optimization](disk-io-optimization.md#outcome) | **Complete** (`a22d0cd`, `7c3f622`, `4f7bf1d`, `0e51361`, `e469503`, `2cb86d8`) | Ranks 1–6 + M1–M3 (`zero` dropped): `85,886 B` flash (`+64`) / `3,873 B` SRAM (`+2`) vs `d6fdab0`; `−52.8%` to `−62.4%` block sync, `−5.7%` to `−7.9%` `K→A`, `−36.7%` `bdos-open`, `−0.250 s` `hitechc_build`. |
| 3 | [Debugger optimization](debugger-optimization.md#outcome) | **Complete** (`7da7427`, `ed6ad48`, `369e4b8`) | `+544 B` flash / `+0 B` SRAM vs `e469503`; `narrow-opfetch` `−70.8%` (`676 kHz`), `narrow-memwr` `−76.0%` (`967 kHz`), `debug-watch` `−36.3%`, `step 4096` `−21.2%` to `−26.6%`, `debug-break` `−17.6%`. |
| 4 | [Code size optimization](code-size-optimization.md#outcome) | **Complete** (`2edb69e`) | Passes 1–3: `84,030 B` flash (`−1,856`) / `3,835 B` SRAM (`−38`) vs `2cb86d8`; `bdos_execute` frame `188 → 76 B`. |
| 5 | [AVR compiler and linker flags](avr-compiler-flags.md#outcome) | **Complete** (`75b559f`) | Full `2edb69e` retest (91 extended × reg/`FEAT_DISASM=0`, 10 extra modules/`ff.c`, 6 cold-only, 19 `--benchmark` & 6 `--timed-smoke`): kept uniform `-Os`, LTO, `-mcall-prologues`, `-mrelax`, `-Wl,--relax` (`84,030 B` / `3,835 B`). |

### Why this execution order

1. **Byte I/O first:** Altair `PIP` exercises `iorq_dispatch`/`z80_run`
   148,784 times per boot and copy with <5 ms spread; settling it gave a
   stable bus baseline.
2. **SPI, expander, and storage second:** `SPI2X=1` and coalesced MCP23S17
   writes sped up SD, DMA, and debugger paths together; added the 514-byte
   guarded span in `benchmark.c`, standalone BDOS/repeat-mount checks, and
   floppy CLMT fast-seek maps.
3. **Software-clock debugger third:** localized `lib/bus/z80.c` trials ran
   after bus and file edits settled to avoid conflicts.
4. **Code size fourth:** symbol re-ranking after hot-path edits prevented
   wasted work or accidental slowdowns on tuned loops.
5. **Compiler and linker flags last:** final function sizes and call
   distances determine `rcall` relaxation, shared prologues, and LTO
   partitioning savings.

## Measurements

### Baseline progression

| Commit | Change | Regular flash | Static SRAM |
| --- | --- | ---: | ---: |
| `016ca8e` | [Original baseline](disk-io-optimization.md#integrated-benchmarks) and [stock flags](avr-compiler-flags.md#local-optimization-of-the-bus-modules). | 82,314 | 3,867 |
| `a22d0cd` | [Fast seek](disk-io-optimization.md#evaluate-fatfs-fast-seek): `−5.7%` s0 / `−45.5%` s3 copies; boot menu `+0.417 s`. | 83,126 (+812) | 4,103 (+236) |
| `f115218` | [FatFs R0.16 patch 2](../guest-software-and-storage/fatfs-upgrade.md#outcome): copy pairs within `0.4%`. | 83,260 (+134) | 4,103 (+0) |
| `59975d0` | [Order 1 Ph 1](iorq-optimization.md#outcome): Trials 1–4 (`FEAT_TIMER_IRQ=0`), Altair `PIP` `−7.1%`, `simh` `−5.7%`. | 83,112 (−148) | 4,099 (−4) |
| `8631492` | [External ports](iorq-optimization.md#phase-1-linked-sizes-and-rev-6-results-f115218-baseline): `NOINLINE tms_save_reg`, external dispatch `5–6 cyc`, `MD0:` `−0.4–0.5%`. | 83,094 (−18) | 4,099 (+0) |
| `7c3f622` | [SPI2X & MCP23S17](disk-io-optimization.md#rank-1-and-rank-2-results): `10 MHz` SPI, pipelined/shadow-coalesced writes; RomWBW `−7.1–10.0%`, Altair `PIP` `−12.8%`, `bdostest` `−19.0%`. | 83,278 (+184) | 4,099 (+0) |
| `4f7bf1d` | [Page transfer loops](disk-io-optimization.md#rank-3-results): `stop = end + 1` (`−4 cyc/B`); `−23.0%` 512 B write, `−21.5–23.3%` 128 B read, `−4.3%` `loadbin`. | 83,266 (−12) | 4,099 (+0) |
| `0e51361` | [Warm-hit record lookup](disk-io-optimization.md#rank-5-results): `fn[11]`/`dir_len` cache, `NOINLINE open_record_slow`; `−11–12%` cyc/rec, `seqread` `−6.4%`, `--apps` `−0.483 s`. | 83,546 (+280) | 4,123 (+24) |
| `e469503` | [Floppy fast-seek](disk-io-optimization.md#rank-6-results): CLMT on SIMH/Altair/floppy; `floppy-read` `−35.5%`, `floppy-write` `−58.9%`, Altair `PIP` `−24.7%`, `check_simh` `−15.5%`. | 83,682 (+136) | 4,123 (+0) |
| `ed6ad48` | [Order 3](debugger-optimization.md#outcome) (`7da7427` + refactor): fast-miss filters, 200/250 ns delays, `fputs` `disasm_mem()`; `narrow-opfetch` `−67.7%`, `narrow-memwr` `−72.2%`, `debug-watch` `−36.2%`. | 84,232 (+550) | 4,123 (+0) |
| `369e4b8` | [Order 3 CMOS default](debugger-optimization.md#outcome): `FEAT_DEBUG_SLOW_CPU=0` (`60/150 ns`); `narrow-opfetch` `−70.8%` (`676 kHz`), `narrow-memwr` `−76.0%` (`967 kHz`). | 84,226 (−6) | 4,123 (+0) |
| `d6fdab0` (Ph 2) | [Order 1 Ph 2](iorq-optimization.md#phase-2-fixed-port-dispatch-survey-autodetection-and-gpior0-flags): fixed dispatch, `survey`, `mem_detect()`, `GPIOR0` flags, loop split. | 84,974 (+748) | 3,870 (−253) |
| `d6fdab0` (Ph 3) | [Order 1 Ph 3](iorq-optimization.md#phase-3-flag-normalization-j4-autodetection-and-dispatch-codegen): `FEAT_*`/`BASE`/`PORT`, `about features`, J4 autodetect, `sbic`/`ctrl_sel_read()`. | 85,822 (+848) | 3,871 (+1) |
| `2cb86d8` | [Order 2 M1–M3](disk-io-optimization.md#follow-up-milestones-13-results-vs-d6fdab0): fixed-size `mount`, `disk_sync()`/`CTRL_SYNC`, `diskimg_sync_all()`, single-walk `op_open()`, polish. | 85,886 (+64) | 3,873 (+2) |
| `2edb69e` | [Order 4](code-size-optimization.md#outcome): Passes 1–3 (`NOINLINE` helpers/wrappers, mergeable `PSTR()`, `puts_P`/`putchar`, cold `.data` tables); `bdos_execute` `188 → 76 B`. | 84,030 (−1,856) | 3,835 (−38) |
| `75b559f` | [Order 5](avr-compiler-flags.md#outcome): full `2edb69e` flag retest; kept uniform `-Os`, LTO, `-mcall-prologues`, `-mrelax`, `-Wl,--relax`. | 84,030 (+0) | 3,835 (+0) |

### Supporting evidence

CSV tables retain measurements and build identities without generated
binaries, snapshots, or transcripts. Retrieve source at any revision via Git.

| Shared record | How to use it |
| --- | --- |
| [Firmware images](firmware-optimization/images.csv) | Full HEX SHA-256, flash, and static SRAM for regular and diagnostic builds. |
| [Run log](firmware-optimization/runs.csv) | Match diagnostic rows by `run_id`; select `revision`, `platform`, and `series`, ordered by `sample`. Keep standalone checks out of 3-run means. |
| [Input checksums](firmware-optimization/fixtures.csv) | Look up `fixture_set` to check guest binaries, images, and test data. |
| [Original integrated results](firmware-optimization/integrated-means.csv) | Counts, means, and ranges of the first host and board batches at `016ca8e`. |

`revision` identifies the accepted change; `checkout_before_commit` is the
Git revision recorded by the runner. `ka`/`ak` mean K→A / A→K.
[fast-seek.csv](disk-io-optimization/fast-seek.csv) and
[comparison.csv](../guest-software-and-storage/fatfs-upgrade/comparison.csv)
share the same six board runs at `a22d0cd`. The
[file](disk-io-optimization/diagnostics.csv),
[bus](iorq-optimization/diagnostics.csv), and
[debugger](debugger-optimization/diagnostics.csv) tables cover 71 operations
per diagnostic run (board totals: AVR cycles at 20 MHz; host totals: ns).

### Choose and verify a code optimization

Compare one code change at a time against the last accepted build with fixed
toolchain, flags, and features:

1. Run [matching host tests](../../../firmware-architecture.md#handlers-and-matching-tests)
   and benchmarks. Rank candidates by workload time saved, guest command
   times, and linked flash savings.
2. [Schedule the comparisons](#schedule-the-comparisons) for affected paths
   and the uninstrumented image (all hot paths when touching shared bus or
   dispatch code).
3. Use [repeated measurements](#repeat-and-resume) to decide. Reject any
   correctness break or repeatable hot-path slowdown unless the
   [debugger exception](#when-to-spend-flash-for-speed) applies. Report total
   flash, static SRAM, signed deltas, and peak stack impact when buffers or
   call depth change.

### Schedule the comparisons

Save each candidate's ELF, HEX, and flags before rebuilding, and record why
dropped candidates failed. Record target, board revision, mapper, clocks, HEX
checksum, guest versions, card marker, and benchmark version with each result.
[run_board.py](../../../../../firmware/test/run_board.py) rebuilds its default
target with `--upload`; flash separately built images with `avrdude` and run
without `--upload`.

| Stage | What to run | When to move on |
| --- | --- | --- |
| Host and AVR builds | Relevant host tests/benchmarks, linked sizes, and changed AVR instructions. | Drop incorrect candidates; keep promising AVR changes even if host timings are flat. |
| Diagnostic image | All affected batches with one upload; repeat short operations per batch. | Resolve timer wrap, missing samples, or wrong results before longer runs. |
| Uninstrumented image | Linked size and [hardware smoke test](../../../hardware-validation.md#run-the-checks). | Pass, verified file contents, and clean card state. |

Regular `run` includes the 130-record
[PIP copies](../../../hardware-validation.md#time-a-cpm-file-copy), SD-free
RomWBW `MD0:` (`B:→B:`) 464-record copy (`0.1–3 ms` spread in
[checks.py](../../../../../firmware/test/rev6/checks.py)), and
`command_seconds`/`command_summary`. Real-world `--apps` benchmarks
(`M80`/`L80`, `Z80ASM`/`SLRNK`, HI-TECH C v3.09) live in
[apps.py](../../../../../firmware/test/rev6/apps.py). Run
`python3 -B docs/audit_doxygen.py` (Doxygen 1.18.0) after C/header edits.

#### Repeat and resume

- Monitor diagnostic peak stack headroom whenever adding buffers under
  `-DFEAT_BENCHMARK=1`. Two non-reproducing glitches occurred during Order 2
  (~35 runs): a CP/M 2.2 `A>` timeout (`20261218-161314`) and an unexpected
  diagnostic AVR reset during `md0` (`20261218-201612`).
- Start with `n=3` runs per build; extend both sets to `n=5` if variance
  could change the decision. Keep all samples, counts, and ranges.
- Share baselines under identical conditions; reuse passed results only for
  identical image, workload, and setup. Keep diagnostic and uninstrumented
  results separate.
- Save each batch before starting the next. On failure, keep logs, diagnose,
  [confirm cleanup](../../../hardware-validation.md#backups-and-recovery),
  exclude failed runs from averages, and restart interrupted smoke tests.

#### Run the benchmarks on the host first

Use the same guests, inputs, and checks in the
[board rehearsal](../../../hardware-validation.md#rehearse-without-hardware)
before scheduling hardware runs. Measure time per op and call counts across
representative workloads without double-counting DMA handler time inside
dispatch time. Report host timings separately (emulator overhead does not
predict AVR cycles).

#### Finish the board session

Restore the original firmware and verify full flash against its backup after
temporary board trials. Follow
[backups and recovery](../../../hardware-validation.md#backups-and-recovery)
if cleanup or restoration fails.

## Verification

- **Installed board state:** regular stock `b8e808f05828` (84,030 B flash,
  3,835 B static SRAM) restored and verified on `/dev/ttyUSB0` (`avrdude`:
  `84030 bytes of flash verified`).
- **Final stock Rev 6 runs:**
  - Regular smoke (`n=3`): `20261220-040545`, `040753`, `041001`.
  - Regular `--apps` (`n=3`): `20261220-041224`, `041436`, `041610`.
  - Diagnostic `593e393df2ba` `--benchmark` (`n=3`): `20261220-095159`,
    `095203`, `095208`.
  - Diagnostic `593e393df2ba` `--timed-smoke` (`n=3`): `20261220-095228`,
    `095444`, `095700`.
- **Documentation checks:** `python3 docs/check_links.py` and
  `python3 -B .github/ci/edits.py --task` passed after retiring this plan.
