# Firmware feature flag follow-up

The stock image, numeric feature switches and optional BDOS tracing are
implemented. See the [build settings and dependencies](../guides/developer.md#select-firmware-features).
The original size comparisons at `f37047b` predate the current ACIA, IOX
and DMA interfaces. Measure a fresh baseline for any new switch.

## Compare stock and reduced builds on Rev 6

1. Use the [board fixtures](guest-service-board-tests.md#prepare-the-board-and-disposable-card)
   on the same board, card and Z80 clock. Start with stock. Repeat with
   `FEAT_CPNET_FAT_CPM3=0` using the same guest programs and disk image.
   Check that the label probe changes from 1 to 0, exact-length updates
   fail without changing the file and record I/O and RDATE still work.
2. Exercise BDOSTEST, CPNTEST, ZXD and stock PIP where supported. Compare
   the 130-record copies byte for byte and time both directions through
   final close. Check the [warm copy test](../guides/developer.md#follow-a-cpm-file-copy)
   for extra filesystem operations. Measure peak stack use during record
   transfers separately from static SRAM.
3. On a board with video, check the [font and bootstrap](guest-service-board-tests.md#boot-media-monitor-and-video)
   with the stock assets and a changed glyph. Repeat the relevant checks
   if either feature is disabled. Record equipment-dependent skips.

## Decide which additional flags justify their cost

| Proposed flag | Default | Work needed before enabling configuration |
| --- | --- | --- |
| `FEAT_BDOS_FAT_FULL_DIRECTORY` | On | The earlier prototype returned a single matching file in slot zero and saved 158 flash and 130 static SRAM bytes by moving a sector to the stack. The current standalone directory sector includes modification stamps used by ZXD. Specify what a reduced sector returns and test ZXD, Search Next, extent limits and peak stack use. CP/M 3 labeled searches already have a separate switch. |
| `DEBUG_BENCHMARK` | Off | Proposed name for the legacy `BENCHMARK` developer command. The existing handler uses the retired timer API and fails to compile when enabled. Port the timing code and verify its readings on a board before exposing it as a supported flag. |

## AVR compiler and linker settings

On an earlier 101,316-byte baseline, linker relaxation saved 854 flash bytes,
shared call prologues saved 5,484 and the combined link saved 6,442. On
the 92,472-byte shared BDOS build, the combined link used 87,364 flash
bytes (−5,108) with static SRAM at 3,949 bytes in both builds. Stock
retains its existing flags. Measure record-loop throughput on a Rev 6
before adopting a setting that changes call overhead.

## Review large local buffers on Rev 6

Look for functions where a large local array makes AVR-GCC repeatedly
adjust the frame pointer to reach small variables. Try allocating the
array on the caller's stack and passing it to a `NOINLINE` helper, as in
[`zm_receive`](../../firmware/lib/util/zmodem.c). In isolation, this change
across the four X/YMODEM and ZMODEM transfer paths reduced flash from
84,462 to 83,664 bytes (−798) against `036ba28`. Static SRAM stayed at
3,869 bytes (+0).

Check the generated instructions and measure each candidate with the
same toolchain, flags and features. Compare flash, static SRAM and peak
stack use including the extra call. Time frequent operations such as
sequential record I/O before keeping a change.
