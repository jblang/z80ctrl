# HDSK without the FEh pseudo-device

**Open · 2026-12-21.** Check the FDh disk controller by itself on Rev 6, with
`FEAT_SIMH_PSEUDO=0` and `FEAT_SIMH_HDSK=1`. This configuration [linked], but
the board test used stock firmware with both ports enabled.

1. Use a [disposable card] and set J4 to all I/O addresses. `survey` should
   list FDh and not FEh.
2. [Boot CP/M 2.2] with a disposable `HD.DSK` mounted in slot B using the
   `simh` option. Copy a binary from A: to I: and back with PIP verification.
   Reopen the disk and compare the data. The FEh file programs and benchmark
   timers aren't available in this build.
3. Check floppy reads and raw FDh transfers in 512-byte mode.
4. Record the board settings, firmware hash and results. Restore stock
   firmware.

[Boot CP/M 2.2]: ../../../guides/altairz80-disk-images.md
[disposable card]: ../../hardware-validation.md
[linked]: ../complete/firmware/simh-pseudo-device.md#final-linked-sizes-and-board-timings
