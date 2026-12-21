# SIMH peak stack use

**Open · 2026-12-21.** Measure the minimum free SRAM gap on Rev 6 during
SIMH transfers. [Static SRAM](../complete/firmware/simh-pseudo-device.md#final-linked-sizes-and-board-timings)
excludes the stack and heap. File attachment uses a 128-byte path buffer.
An AltairZ80 HDSK write saves a 128-byte record while reading its enclosing
block. These buffers occur in different call paths.

Use the [file service stack measurements](../complete/firmware/disassembler-and-file-service-measurements.md)
as a guide. Record the baseline and instrumentation overhead. Run the
[SIMH board checks](../../hardware-validation.md#simh-pseudo-device) on
disposable media, including a wildcard transfer, a long valid path and
writes to the 8 MiB hard disk. Measure each path separately, include
interrupt activity and verify the returned bytes. Report peak stack use
and remaining headroom, then restore stock firmware.
