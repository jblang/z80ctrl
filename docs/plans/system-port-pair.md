# One z80ctrl system port pair

Deferred. The `z80ctrl` block already moves as a unit with selector at 05h,
data at 06h and DMA at 07h. Sharing the selector with DMA commands would
free 07h, at the cost of changing clients that use the current DMA port.
ACIA pairs and the optional 88-DSK controller keep their own interfaces.

## Selector budget

There are 35 DMA commands including mailbox relocation. The top 32 selectors
cannot hold them. One candidate gives DMA the top 64, with expansion space
within each family.

| Control byte | Family | In use | Spare |
| --- | --- | ---: | ---: |
| C0h–C7h | Disk and floppy | 5 | 3 |
| C8h–CFh | System and mailbox | 5 | 3 |
| D0h–D7h | RTC | 4 | 4 |
| D8h–DBh | Timer | 2 | 2 |
| DCh–DFh | BDOS and future CP/NET | 1 | 3 |
| E0h–F7h | FAT | 18 | 6 |
| F8h–FFh | Future services | 0 | 8 |

Leave FFh undefined if possible. A second option sets bit 7 on existing
DMA codes. That simplifies decoding and leaves only 00h–7Fh for byte I/O.

Keep 00h–0Ah for RTC and 0Bh–0Fh for the timer. Compare these byte layouts
before choosing an encoding.

* Keep the high nibble as the MCP23S17 address. Chips 1–7 occupy 10h–7Fh
  with offsets 0–5 for GPIO and 6–Bh for SPI. This leaves 80h–BFh contiguous
  plus 28 scattered slots at Ch–Fh. On each IOX card U2 handles A/B and
  all four SPI headers, while U3 handles C/D. Fixing U2 to odd addresses
  would free another 18 slots on the three even addresses, at the cost of
  constraining jumper settings. One SPI controller serves four headers.
* Pack four SPI controllers into 10h–2Fh in blocks of eight, with a mapping
  from controller to configured chip. Use 40h OR (chip << 3) OR register for
  GPIO at 48h–7Fh. That leaves 30h–47h and 80h–BFh contiguous. Compare the
  extra mapping, guest arithmetic and AVR size against the need for more
  contiguous selectors. Avoid assigning unrelated services in the gaps.

## Protocol questions and validation

* Decide how IN on 05h supports discovery. Reading 07h returns A5h and
  reading 05h returns the selected register. Check current callers of both operations.
* A DMA command should execute on one OUT to 05h, preserving the byte
  selector, pending SPI reply, timer latch and RTC edits. Define how SET_MB
  consumes low then high on 06h, how another command cancels a partial
  address and how reset restores the default. Reads by SURVEY must have
  no mailbox side effects.
* Update the firmware dispatch and wire reference, guest library and tests,
  RomWBW and CP/NET together. Revisit invalid-selector tests including 80h.
  Exercise discovery, ordinary DMA and interleaved byte I/O with packaged
  clients. Verify incremental image rebuilds and measure Rev 6 flash, SRAM
  and frequent command paths before accepting the change.
