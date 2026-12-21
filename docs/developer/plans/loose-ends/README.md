# Loose-ends triage

**Updated · 2026-12-21.** Tracks only actionable follow-up TODOs from
[Open plans](../README.md#loose-ends). Completed items are in
[Completed plans](../complete/README.md).

## Open TODOs (needs physical hardware or another OS)

| TODO | What is required |
| --- | --- |
| [Four-window mapper](four-window-mapper.md) | Physical four-window memory mapper module fitted (stock autodetected `FEAT_BANKING=1` / `MEM_BANK_BASE=0x78` build and `MM_Z2` RomWBW ROM). |
| [USBasp bootloader](usbasp-bootloader.md) | Factory-new ATmega1284P and USBasp programmer to verify `[env:classic-bootloader]` and subsequent UART0 upload. |
| [IOX hardware validation](iox-hardware-validation.md) | SPI I/O expander board connected, J11 jumper changes, power-up/reset logic-analyzer captures, MCP3008 ADC, and both RTC drivers. |
| [Windows host checks](windows-host-checks.md) | Native Windows machine for local `host-win` suites and live interactive console check. |
| [NMOS Z80 debugger timing](nmos-debugger-timing.md) | Physical NMOS Z80 (2.5–4 MHz) fitted on Rev 6 to verify `FEAT_DEBUG_SLOW_CPU=1` (`200 ns` high / `250 ns` settle). |
| [HDSK without FEh](hdsk-without-feh.md) | Rev 6, disposable CP/M media and an FDh-only build. |
| [SIMH clock and interrupt signals](simh-signals.md) | Logic analyzer for the Z80 clock, interrupt and data bus signals on Rev 6. |
| [SIMH peak stack use](simh-stack.md) | Instrumented Rev 6 firmware and disposable media for file and HDSK transfers. |
