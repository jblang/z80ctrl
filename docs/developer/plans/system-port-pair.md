# One z80ctrl system port pair

The selector, data and DMA ports already move together as one
`z80ctrl` block. By default they're at 05h, 06h and 07h. If you
could write a DMA command to the selector port, you'd get 07h back
for another device. The price would be changing the programs that
already use 07h for DMA. That change is deferred. The ACIA pairs and
the optional 88-DSK controller would keep their own interfaces.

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
| DCh–DFh | BDOS and future CP/NET | 1 | 3 |
| E0h–F7h | FAT | 18 | 6 |
| F8h–FFh | Future services | 0 | 8 |

Leave FFh undefined if possible. The [byte selector map](../../reference/dma-and-byte-io.md#z80ctrl-selectors)
uses 00h–0Ah for RTC, 10h–14h for the timer and 20h–26h for GPIO.
SPI uses DMA opcode 26h. This leaves selectors 27h–BFh free alongside the
proposed DMA range.

Another option sets bit 7 on existing DMA codes. That simplifies decoding
and leaves only 00h–7Fh for byte I/O.

## Protocol questions and validation

* Decide how IN on 05h supports discovery. Reading 07h returns A5h and
  reading 05h returns the selected register. Check current callers of both operations.
* A DMA command should execute on one OUT to 05h, preserving the byte
  selector, GPIOSEL, timer latch and RTC edits. Define how SET_MB
  consumes low then high on 06h, how another command cancels a partial
  address and how reset restores the default. Reads by SURVEY must have
  no mailbox side effects.
* Update the firmware dispatch and wire reference, guest library and tests,
  RomWBW and CP/NET together. Revisit invalid-selector tests including 80h.
  Exercise discovery, ordinary DMA and interleaved byte I/O with packaged
  clients. Verify incremental image rebuilds and measure Rev 6 flash, SRAM
  and frequent command paths before accepting the change.
