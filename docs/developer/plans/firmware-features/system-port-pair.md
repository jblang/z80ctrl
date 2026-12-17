# One z80ctrl system port pair

**Open · 2026-12-17.** Choose the selector encoding and discovery rule for
port 05h before changing the DMA ABI.

The selector, data and DMA ports already move together as one three-port
`z80ctrl` block in [io_devices.h](../../../../firmware/lib/bus/io_devices.h),
at 05h, 06h and 07h by default. Submitting DMA commands through the selector
port would shrink `z80ctrl` to a two-port pair (05h–06h) and free 07h for
another device, at the price of updating every client that probes or writes
07h. The ACIA pairs and the optional 88-DSK controller keep their own
interfaces.

## Selector budget

There are 36 DMA commands including mailbox relocation. The top 32 selectors
cannot hold them. One candidate gives DMA the top 64, with expansion space
within each family.

| Control byte | Family | In use | Spare |
| --- | --- | ---: | ---: |
| C0h–C7h | Disk and floppy | 5 | 3 |
| C8h–CFh | System and mailbox | 5 | 3 |
| D0h–D7h | RTC and SPI | 5 | 3 |
| D8h–DBh | Timer | 2 | 2 |
| DCh–DFh | BDOS and CP/NET | 1 | 3 |
| E0h–F7h | FAT | 18 | 6 |
| F8h–FFh | Future services | 0 | 8 |

Leave FFh undefined if possible. The [byte selector map](../../../reference/dma-and-byte-io.md#z80ctrl-selectors)
uses 00h–0Ah for RTC, 10h–14h for the timer and 20h–26h for GPIO.
SPI uses DMA opcode 26h. This leaves selectors 27h–BFh free alongside the
proposed DMA range.

Another option sets bit 7 on existing DMA codes. That simplifies decoding
and leaves only 00h–7Fh for byte I/O.

## Protocol questions and validation

* Decide how IN on 05h supports discovery and how `DMA_SYS_FEAT_CTRL` in
  `SYS_INFO` changes once DMA no longer has a separate port above the pair.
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
