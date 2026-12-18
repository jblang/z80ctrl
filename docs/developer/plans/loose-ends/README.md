# Loose-ends triage

**Updated · 2026-12-17.** Tracks only actionable follow-up TODOs from
[Open plans](../README.md#loose-ends). Completed items are in
[Completed plans](../complete/README.md).

## Open TODOs (needs physical hardware or another OS)

| TODO | What is required |
| --- | --- |
| [Four-window mapper](four-window-mapper.md) | Physical four-window memory mapper module fitted (`BANK_BASE` build and `MM_Z2` RomWBW ROM). |
| [USBasp bootloader](usbasp-bootloader.md) | Factory-new ATmega1284P and USBasp programmer to verify `[env:classic-bootloader]` and subsequent UART0 upload. |
| [IOX hardware validation](iox-hardware-validation.md) | SPI I/O expander board connected, J11 jumper changes, power-up/reset logic-analyzer captures, MCP3008 ADC, and both RTC drivers. |
| [macOS host checks](macos-host-checks.md) | Automated `integration` passed on macOS (`0e1f745`); local `check`, packaged `integration-all`, and live interactive console check remain. |
| [Windows host checks](windows-host-checks.md) | Native Windows machine for local `host-win` suites and live interactive console check. |
