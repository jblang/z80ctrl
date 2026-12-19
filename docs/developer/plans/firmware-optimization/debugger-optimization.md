# Debugger optimization

**Open · 2026-12-17.** Keep the software-clock debugger as the default.
Run performance trials after [disk I/O](../complete/firmware/disk-io-optimization.md) and
[normal execution](../complete/firmware/iorq-optimization.md). [Memory-wait debugging](../firmware-features/mwait-debugging.md)
is tracked as a separate feature plan.

**Next.** Check whether marking [debug_hit](../../../../firmware/lib/bus/z80.c)
inline changes the linked code under the selected flags. If the HEX
is identical, skip board timing for that pair. The earlier gain came
with local `-O2`. Check both the directive and the flags before attributing
the gain to either one.

## Original plan

Improve stepping and breakpoint checks while preserving watch output,
stop locations, hit counts and normal execution. A debugger speedup can
justify more flash than a comparable change elsewhere. Accept a debugger
slowdown for size only if flash is running short. Apply the
[flash budget](firmware-optimization.md#when-to-spend-flash-for-speed)
to any major increase. Keep these software-clock trials independent of
[memory-wait and external-clock debugging](../firmware-features/mwait-debugging.md).

## Ranked experiments

Run these on the software clock. All four can use the existing board
and the [same stop and listing checks](#verification).

| Rank | Experiment | Potential payoff | Effort |
| ---: | --- | --- | --- |
| 1 | Inline `debug_hit` | Earlier long steps improved about 19% with local `-O2`. The gain under uniform `-Os` is unknown. | Low. Compare linked images first. |
| 2 | Move watch reporting out of the match checks | Fewer saved registers or calls on unwatched cycles could help every long step | Low. Compare one helper and its callers. |
| 3 | Format instruction bytes with the existing hex writer | Replaces one formatted print per byte on watched instructions | Low. Compare listings byte for byte. |
| 4 | Shorten single-instruction reads | A watched NOP currently fetches 16 bytes. Only the byte loop gets shorter within a page. | Moderate. Check long instructions and ordinary listings. |

1. **Inlining.** Compare the current definition with plain `inline` at
   fixed flags. If GCC leaves the call in place, try `always_inline`
   separately. Skip identical HEX files. Compare all three
   [long steps](#debugger-trials), counted hits and the stack frame.
   Reuse any matching [compiler trial](avr-compiler-flags.md#recheck-inlining-after-flag-changes).
   Drop the hint if it produces no repeatable gain.
2. **Watch reporting.** In [debug_hit](../../../../firmware/lib/bus/z80.c),
   move `bus_log` and the following `uart_flush` into a helper called
   only on a watch match. Keep logging before the breakpoint count
   changes. Check the linked code for fewer saves on a miss. Time an
   unmatched memory watch and a matching watch with a counted break.
   Reject any change to the listing, hit count or stop address.
3. **Hex output.** In [disasm_next_byte](../../../../firmware/lib/util/disasm.c),
   compare the per-byte `printf_P` with [append_hex_byte](../../../../firmware/lib/util/strutil.c)
   and a trailing space. Preserve lowercase digits, padding and output
   order. Compare watched NOP cycles before the final UART drain and
   elapsed time for a full listing at fixed baud. Stop if the saving
   disappears when producing the same output.
4. **Watch reads.** Try an eight-byte refill only when `disasm_mem`
   starts and ends at the same address. Keep the 16-byte window for
   longer listings. Check the [seven-byte limit and address wrap](../complete/firmware/disassembler-size.md#memory-reads-and-stack-use),
   prefixes and page crossings. Count refills and time watched NOPs
   and prefixed instructions. Drop the extra branch if it slows normal
   listings or fails to improve watches.

## Software-clock debugger

### Current baseline

Three [diagnostic runs](debugger-optimization/diagnostics.csv) on
`f115218` averaged 1,836.0 AVR cycles per
single step, 796.1 per counted hit and 9,504.1 per watched NOP. Each
run checked 16 steps, 128 hits in groups of eight and 16 watches.
The watch case includes formatting and queueing the listing and ends
before the final UART drain. The diagnostic uses 327 bytes of local
arrays during the test. Peak stack use remains unmeasured.

### What the earlier inline trial measured

The original uniform `-Os` build and the same build with only
`debug_hit` marked `inline` produced identical HEX files
(`cbeb0bb5e55d`). Compiling `bus/io.c` and `bus/z80.c` at `-O2`
changed that result. The regular image went from `b6c96243db0c`
to `46eb91c3e528`. This is why a fresh comparison under the selected
flags matters.

The [stepping samples](debugger-optimization/stepping.csv) give five
board runs per case. Compare `test-local` with `test-onlyinline` for
the two columns below. Both use the same two local `-O2` overrides.
`test-enabled` also checks for enabled read ranges. The first three
rows below give mean milliseconds per monitor command. The rest give
mean AVR cycles per operation. Keep these earlier trials separate
from the [current runs](firmware-optimization.md#supporting-evidence).

| Test | Original | Inline `debug_hit` |
| --- | ---: | ---: |
| `step 4096`, opcode fetch | 136.292 | 110.652 |
| `step 4096`, memory read | 139.556 | 113.002 |
| `step 4096`, unmatched read watch | 136.314 | 110.501 |
| Single step | 1,822.0 | 1,812.0 |
| Counted hit | 774.59 | 662.25 |
| Watched NOP | 9,542.2 | 9,526.4 |

### Debugger trials

At base zero, run `fill 1000 2000 00` and `poke 2001 76` in scratch
RAM. Clear all breakpoints and watches between cases. Use
`break opfetch 1000 2000` and `watch opfetch 2000` for the first
case. Replace `opfetch` with `memrd` for the second. For the third,
use the first case with an additional `watch memrd 3000`.
Run `debug 1000` before timing each `step 4096`. Require exactly
one break at 2000h of the expected type.

**Deferred.** With local `-O2`, five diagnostic runs per build showed
that marking `debug_hit` inline cut the three long step times by
18.8–19.0% and counted hits by 14.5%. The regular build grew from
82,636 to 82,738 flash bytes (+102) with 3,867 static SRAM bytes (+0).
The debugger loop's frame grew from 20 to 38 bytes. This still needs
regular firmware verification if revisited. Drop the separate test
for enabled read ranges. It slowed the two memory watch cases by
2.9% and 4.6%.

### Verification

Compare one change at a time. For distinct images, [rehearse on the
host](firmware-optimization.md#run-the-benchmarks-on-the-host-first),
then repeat the same cases on the board. Check the exact watch listing,
[GREET stops and disassembly](../../hardware-validation.md#breakpoints-and-watches),
resuming after a breakpoint, the halt key and a normal run after debug.
Time the long cases on regular firmware and check flash, static SRAM
and the deepest call chain. Compare with the [regular flag trials](avr-compiler-flags.md#local-optimization-of-the-bus-modules)
only when the build and workloads match.
