# SIMH writes to a full card

**Open · 2026-12-23.** Check on Rev 6 that a SIMH file transfer fails safely
when the SD card runs out of space. The [SIMH work] tested short writes and
failed closes only by injecting them on the host.

1. Back up a [disposable card](../../hardware-validation.md#prepare-the-card)
   and fill it until less free space remains than the file to be exported. Add
   a small existing file whose contents you know.
2. [Boot CP/M 2.2](../../../guides/altairz80-disk-images.md) and export a
   larger file to the card with `W`. Record what `W` prints, the size of the
   partial file and whether CP/M returns to its prompt.
3. Overwrite the known file with a larger one and record what remains.
4. Return to the monitor, unmount the disks and check that `ls`, a new boot and
   a file import still work. Compare the disk images and the other files on the
   card with their originals.
5. Delete the filler and repeat the export. It should succeed and match.

The guest must not hang, and no other file may change. If `W` reports success
for a truncated file, note that as a defect and compare it with AltairZ80
before changing the firmware. Record the firmware hash and restore the card.

[SIMH work]: ../complete/firmware/simh-pseudo-device.md#limits-and-remaining-checks
