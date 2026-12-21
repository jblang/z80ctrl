# One z80ctrl system port pair

**Open · 2026-12-17.** Choose the selector encoding and discovery rule for
port 05h before changing the DMA ABI.

The selector, data and DMA ports already move together as one three-port
`z80ctrl` block in [io.h](../../../../firmware/lib/bus/io.h),
at 05h, 06h and 07h by default. Submitting DMA commands through the selector
port would shrink `z80ctrl` to a two-port pair (05h–06h) and free 07h for
another device, at the price of updating every client that probes or writes
07h. The ACIA pairs and the optional 88-DSK controller keep their own
interfaces.

## Selector budget

The current DMA services are native arguments (13h), mailbox relocation
(1Ah), direct FatFs (30h–41h) and shared BDOS (50h), for 21 opcodes total.
The top 32 selectors can accommodate these commands. Choose their encoding
and reserve space for future filesystem calls before changing the ABI.

## Protocol questions and validation

* Decide how IN on 05h supports discovery and how guests discover the selector and DMA transport once DMA no longer
  has a separate port above the pair.
  Currently reading 07h returns A5h and reading 05h returns the selected
  register. Check current callers of both operations.
* A DMA command should execute on one OUT to 05h, preserving the byte
  selector, GPIOSEL, timer latch and RTC edits. Define how SET_MB
  consumes low then high on 06h, how another command cancels a partial
  address and how reset restores the default. Reads by SURVEY must have
  no mailbox side effects.
* Update the firmware dispatch and wire reference, guest library and tests,
  standalone `ZSDOS.BIN`, RomWBW and CP/NET together. Revisit invalid-selector
  tests including 80h. Exercise discovery, ordinary DMA and interleaved byte
  I/O with packaged clients. Verify incremental image rebuilds and measure
  Rev 6 flash, SRAM and frequent command paths before accepting the change.
