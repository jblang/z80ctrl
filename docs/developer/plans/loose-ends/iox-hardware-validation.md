# IOX hardware validation

**Open · 2026-12-17.** With an SPI I/O expander board connected, check the
header selects through power-up and reset with peripherals disconnected. Then
check GPIO loopback, reserved pins, an MCP3008 ADC and both RTC drivers. Record
the firmware revision, expander addresses, jumper settings and results.

Follow [Hardware Validation] and use disposable media. See the [GPIO commands],
[timer commands] and [notes for older programs][upgrade notes]. The onboard
MCP23S17 at address 0 is private to the firmware.

1. **Selects.** With peripherals disconnected, follow the [select checks] for
   both J11 positions if the backplane supports D15 reset. Capture power-up and
   an AVR reset during a transfer. With J11 tied to VCC, measure how long a low
   GPB output left over from before the reset can select a header. Selects must
   stay inactive during SD and RTC traffic.
2. **GPIO.** Check discovery and the [A0–A1 loopback] from the installed card,
   then direction, output preload and pull-ups at addresses 1, 2, 4 and 7. An
   invalid selection made after a valid one must leave the pins alone. Reserved
   selects must stay inactive.
3. **ADC.** Read an MCP3008 as described in the [control interface plan].
4. **Clock.** Check [SIMH clock reads] with each RTC driver, and the timer
   without an RTC.

The order of the [driver]'s startup writes matters. It writes zero to physical
register 05h before any read. That clears BANK if the chip was left in bank 1,
or disables GPINTENB in bank 0. It then enables hardware addressing through
addresses 0 and 4 and raises the reserved latches before configuring other
pins. See the [MCP23S17 datasheet], Table 3-1 and section 3.5.6, and the [Rev A
erratum] about addresses with A2 high.

[A0–A1 loopback]: ../../../guides/native-programming.md#accessing-the-io-expander
[control interface plan]: ../firmware-features/control-interface.md#hardware-still-needed
[driver]: ../../../../firmware/lib/iox/mcp23s17.c
[GPIO commands]: ../../../reference/control-interface.md#external-expanders
[Hardware Validation]: ../../hardware-validation.md
[MCP23S17 datasheet]: https://ww1.microchip.com/downloads/aemDocuments/documents/APID/ProductDocuments/DataSheets/MCP23017-Data-Sheet-DS20001952.pdf
[Rev A erratum]: https://ww1.microchip.com/downloads/en/DeviceDoc/80311a.pdf
[select checks]: ../../../hardware/io-expander.md#reserve-populated-spi-headers
[SIMH clock reads]: ../../../guides/native-programming.md#reading-the-real-time-clock
[timer commands]: ../../../reference/control-interface.md#timer-commands-11h13h
[upgrade notes]: ../../../reference/control-interface.md#io-expander-programs
