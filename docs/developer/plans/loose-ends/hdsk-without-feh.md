# HDSK without the FEh pseudo-device

**Open · 2026-12-21.** Verify the independent FDh controller on Rev 6
with `FEAT_SIMH=0` and both HDSK switches enabled. This configuration
[linked successfully](../complete/firmware/simh-pseudo-device.md#final-linked-sizes-and-board-timings).
The physical copy used stock firmware with both ports enabled.

1. Use a [disposable card](../../hardware-validation.md) and all-I/O wait
   coverage. Confirm `survey` lists FDh and omits FEh.
2. [Boot CP/M 2.2](../../../guides/altairz80-disk-images.md) with a disposable
   `HD.DSK` mounted in slot B using `simh`. Copy a binary from A: to I:
   and back with PIP verification. Reopen the disk and compare the data.
   The FEh file clients and benchmark timers are unavailable in this build.
3. Check floppy reads and the native block DMA path independently. Record
   the board settings, firmware hash, results and cleanup. Restore stock
   firmware.
