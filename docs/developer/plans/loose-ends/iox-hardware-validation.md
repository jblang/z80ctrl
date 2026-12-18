# IOX hardware validation

**Open · 2026-12-17.** With an SPI I/O expander board connected, check
header selects across power-up and reset with peripherals disconnected, then
verify GPIO loopback, SPI DMA and both RTC drivers. Record the firmware
revision, expander addresses, jumper settings and results.

The [z80ctrl port reference](../../../reference/dma-and-byte-io.md#z80ctrl-selectors)
covers the RTC at `00h–0Ah`, timer at `10h–14h` and GPIO at `20h–26h`.
[SPI DMA](../../../reference/dma-and-byte-io.md#iox-spi-transfer-0x26) selects
the chip and header for each transaction. The onboard MCP23S17 at address 0
stays private. The [upgrade notes](../../../reference/dma-and-byte-io.md#upgrading-iox-programs)
cover retired DMA commands and the new GPIO layout. Use disposable media
and follow [Hardware Validation].

- Check discovery and [A0–A1 loopback](../../../guides/native-programming.md#accessing-the-io-expander)
  from the installed card. Check direction, output preload and pull-ups
  at addresses 1, 2, 4 and 7. Confirm an invalid selection after a valid
  one leaves the pins alone. At addresses 2 and 4, verify that SPI DMA
  returns `RANGE` and leaves the header selects inactive.
- With the peripherals disconnected, follow the
  [select checks](../../../hardware/io-expander.md#reserve-populated-spi-headers)
  for both J11 positions where the backplane supports D15 reset.
  Capture power-up and an AVR reset mid-transfer. With J11 tied to VCC,
  check how long a retained low GPB output can select a header.
  Verify selects stay inactive through SD and RTC traffic.
- Check [one MCP3008 exchange](../../hardware-validation.md#check-one-spi-transaction)
  with timer interrupts enabled. Verify slow and fast clocks with a logic
  analyzer using a device rated for the selected clock. Include a fast
  request after a failed SD initialization.
- Check [RTC port access](../../../reference/dma-and-byte-io.md#rtc-port-access)
  with each RTC driver and verify the timer works without an RTC.

The [driver](../../../../firmware/lib/iox/mcp23s17.c) writes zero to physical
`05h` before any read. This clears BANK in bank 1 and disables GPINTENB
in bank 0. After enabling hardware addressing through addresses 0 and 4,
it raises the reserved latches before configuring the remaining pins.

- [MCP23S17 register maps and IOCON, Table 3-1 and section 3.5.6](https://ww1.microchip.com/downloads/aemDocuments/documents/APID/ProductDocuments/DataSheets/MCP23017-Data-Sheet-DS20001952.pdf)
- [Rev A addressing erratum for A2 high](https://ww1.microchip.com/downloads/en/DeviceDoc/80311a.pdf)

[Hardware Validation]: ../../hardware-validation.md
