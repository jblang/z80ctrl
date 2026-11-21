# AVR hardware interface

`avr_gpio.h` provides the same port and pin operations on ATmega1284P and
AVR128DB64. `GPIO_READ` reads pins; `GPIO_LATCH_READ` reads the output
latch. On ATmega1284P, the latch also controls input pull-ups. On AVR128DB,
pull-up control is separate, so use `GPIO_PULLUP_ON/OFF` explicitly. The port
argument is a token such as `B`, and the pin argument is a bit mask. Whole-port
access is direct, and AVR128DB uses VPORT where available. The backend is
selected at compile time.

The GPIO, UART, SPI, and timer backends support **ATmega1284P** and
**AVR128DB64**. Other MCUs fail at compile time. Their public interfaces
are in the corresponding headers.

- UART logical channel 0 is USART0 on ATmega1284P and USART2 on AVR128DB;
  channel 1 is USART1 on both. AVR128DB defaults to PF0/PF1 for channel 0
  and PC0/PC1 for channel 1. Override `AVR_UARTn_ROUTE`,
  `AVR_UARTn_TX_PORT`, and `AVR_UARTn_TX_PIN` together for another route.
  `uart_init` rejects a baud rate outside two percent error without changing
  the running channel. A valid reinitialization drops queued bytes. UART
  output is interrupt driven; enable global interrupts before writing more
  than the FIFO holds or calling `uart_flush` with queued data.
- `spi_init` configures the AVR SPI peripheral and hardware data pins, while
  the z80ctrl-specific chip select wiring lives in `lib/peripherals/chipsel.*`.
  Board users call `cs_init` and `spi_init` before transfers, then
  `cs_activate` to choose a device. `spi_mode` accepts modes 0–3;
  `spi_phase` is a compatibility helper that changes only CPHA. On the DB
  board, SPI0 uses PA4/PA5/PA6. The speed choices are fixed prescalers, so
  their actual clock scales with `F_CPU`.
- `timer_callback_start` returns success or failure and preserves the global
  interrupt state. It does not enable global interrupts. `timer_pwm_start_ticks`
  accepts a period of 2–256 peripheral-clock ticks and a high time strictly
  within the period. The DB board defaults TCB0 waveform output to PA2;
  alternate routes require `AVR_TIMER_CLOCK_PORT`,
  `AVR_TIMER_CLOCK_PIN_bm`, and `AVR_TIMER_CLOCK_ROUTE` overrides. The legacy
  `timer_pwm_start` accepts register values and forwards to the tick API.

The host tests in `test/avr` check the interface against installed AVR headers.
The SPI, UART, and timer mock tests exercise register behavior. For releases,
build and inspect the firmware with the intended board's AVR toolchain, then
verify the UART pin route and timer waveform on hardware.
