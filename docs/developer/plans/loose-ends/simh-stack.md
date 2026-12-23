# SIMH peak stack use

**Open · 2026-12-21.** Measure the least free SRAM on Rev 6 during SIMH
transfers. The [static SRAM figures] leave out the stack and heap.

Two paths need separate measurements. Attaching a file uses a 128-byte path
buffer. An AltairZ80 hard disk write saves a 128-byte record while it reads the
block around it.

1. Build with stack instrumentation, using the [file service stack
   measurements] as a guide. Record the baseline and the overhead.
2. Run the [SIMH board checks] on disposable media. Include a wildcard
   transfer, a long valid path and writes to the 8 MiB hard disk, with
   interrupts active. Check the returned bytes.
3. Report peak stack use and the remaining space for each path, then restore
   stock firmware.

[file service stack measurements]: ../complete/firmware/disassembler-and-file-service-measurements.md
[SIMH board checks]: ../../hardware-validation.md#simh-pseudo-device
[static SRAM figures]: ../complete/firmware/simh-pseudo-device.md#final-linked-sizes-and-board-timings
