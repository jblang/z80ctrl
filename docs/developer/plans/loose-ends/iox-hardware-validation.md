# IOX hardware validation

**Open · 2026-12-17.** With an SPI I/O expander board connected, check
header selects across power-up and reset with peripherals disconnected, then
verify GPIO loopback, reserved pin states and both RTC drivers. Record the firmware
revision, expander addresses, jumper settings and results.

The control interface reference covers the [timer commands](../../../reference/control-interface.md#timer-commands-11h13h)
(`11h–13h`) and [GPIO commands](../../../reference/control-interface.md#external-expanders) (`88h–BFh`).
The onboard MCP23S17 at address 0 stays private. The [upgrade notes](../../../reference/control-interface.md#io-expander-programs)
cover retired DMA commands and the new GPIO layout. Use disposable media
and follow [Hardware Validation].

- Check discovery and [A0–A1 loopback](../../../guides/native-programming.md#accessing-the-io-expander)
  from the installed card. Check direction, output preload and pull-ups
  at addresses 1, 2, 4 and 7. Confirm an invalid selection after a valid
  one leaves the pins alone. Verify reserved header selects remain inactive.
- With the peripherals disconnected, follow the
  [select checks](../../../hardware/io-expander.md#reserve-populated-spi-headers)
  for both J11 positions where the backplane supports D15 reset.
  Capture power-up and an AVR reset mid-transfer. With J11 tied to VCC,
  check how long a retained low GPB output can select a header.
  Verify selects stay inactive through SD and RTC traffic.
- Check [SIMH clock reads](../../../guides/native-programming.md#reading-the-real-time-clock)
  with each RTC driver and verify the timer works without an RTC.

The [driver](../../../../firmware/lib/iox/mcp23s17.c) writes zero to physical
`05h` before any read. This clears BANK in bank 1 and disables GPINTENB
in bank 0. After enabling hardware addressing through addresses 0 and 4,
it raises the reserved latches before configuring the remaining pins.

- [MCP23S17 register maps and IOCON, Table 3-1 and section 3.5.6](https://ww1.microchip.com/downloads/aemDocuments/documents/APID/ProductDocuments/DataSheets/MCP23017-Data-Sheet-DS20001952.pdf)
- [Rev A addressing erratum for A2 high](https://ww1.microchip.com/downloads/en/DeviceDoc/80311a.pdf)

[Hardware Validation]: ../../hardware-validation.md
