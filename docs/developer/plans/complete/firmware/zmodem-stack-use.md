# ZMODEM receiver peak stack use

**Complete · 2026-12-17.** ZMODEM uploads leave more than 9,370 bytes of SRAM
free on stock Rev 6. Peak stack use reached 2,903 bytes in a 65,539-byte upload
and 2,907 bytes when one was canceled. The stack never met the heap.

The measurements used checkout `6f6b567` with a 20 MHz AVR, 10 MHz Z80 and
UART0 at 115200 baud, 8N1 without flow control. The card marker was
`REV6 E94E-A264 11f053528bf1`.

## Outcome

| Case | Raw peak (B) | Raw gap (B) | Stock-adjusted peak (B) | Stock-adjusted gap (B) | `low_water` |
| --- | ---: | ---: | ---: | ---: | --- |
| Idle monitor prompt | 690 | 11,569 | 685 | 11,596 | `0x3e4e` |
| 65,539-byte upload (`ZM65K.BIN`, 6.127 s) | 2,910 | 9,349 | 2,903 | 9,378 | `0x35a2` |
| Canceled 65,539-byte upload (`ZMCAN.BIN`, 1.914 s) | 2,914 | 9,345 | 2,907 | 9,374 | `0x359e` |

- **Dual-window and ISR overlap:** during the normal 65,539-byte upload
  (`(37 * i + i // 256) % 256`, containing all 256 byte values, SHA-256
  `8d2645344f57d6b16ea2a53e9e7204801d308ed85f8ad17275f19d1010ac209b`),
  both buffers filled to 1,024 bytes. They held 33 and 32 windows, or
  64 × 1,024 + 3 bytes. The UART0 receive interrupt wrote 1,194 decoded bytes
  during 64 SD writes, with at most 489 bytes in one write.
- **Readback and cleanup:** downloading `ZM65K.BIN` via `rz -b -u --restricted`
  matched the source SHA-256 byte for byte.
- **Cancellation:** interrupting `sz` after 1.8 s, 19 windows into the
  transfer, returned to the monitor prompt and left no partial file. The
  interrupt had written 269 bytes during 19 SD writes, with at most 81 in one.
  `sz` exited with status 128 and the monitor printed
  `ZMODEM needs sz -w 1024`.
- Stock Rev 6 firmware was restored and verified (`run_board.py run --upload`
  passed in 83.213 s).

## Original plan

The [ZMODEM receiver] keeps two 1 KiB windows on the AVR stack. Neither
shows up in the build's static SRAM total. How much room is left when
FatFs writes one window to the card while the UART interrupt fills the
other?

1. On a diagnostic build, mark unused SRAM at the idle monitor prompt
   and check the stack high-water mark after each run. Keep the active
   stack and heap intact. Account for heap growth and the measurement
   code itself. Report results after the transfer so UART0 stays quiet.
2. Use a disposable card and [set up Minicom] at 115200 baud with
   `sz -vv -b -w 1024` and flow control off. Measure the idle prompt, a
   normal upload and a canceled upload separately. Use a 65,539-byte
   binary containing all 256 byte values and a fresh name for each
   upload. Confirm that both windows fill and that the UART interrupt
   runs during an SD write.
3. Record peak stack use and the smallest observed gap between the stack
   and heap in bytes for each case. Compare the completed upload byte
   for byte with the original. Verify that cancellation leaves no partial
   file and that the prompt returns after both transfers.

## Measurement method and overhead

An isolated diagnostic Rev 6 build painted `[heap_top .. SP]` with an
address-dependent byte pattern before each measured command in `cli_loop`
and scanned upward from `heap_top` immediately after return (or before
`cli_dispatch` for the idle-prompt check), with interrupts masked during
paint and scan.

| Build | Flash (B) | Static SRAM (B) | `.bss` delta (B) | `cli_loop` stack delta (B) | `receive_batch` stack delta (B) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Stock Rev 6 (`6f6b567`) | 83,260 | 4,103 | — | — | — |
| Diagnostic build | 84,500 | 4,125 | +22 | +5 | +2 |

Neither `malloc` nor `__brkval` is linked in the stock Rev 6 image;
`heap_start` stayed at `0x111d` (`heap_before == heap_after == 0x111d`)
with `RAMEND = 0x40ff` and `idle_sp = 0x3eda`. From `avr-objdump`,
`zm_receive` kept its exact 2,048-byte local frame and 2 saved registers,
and the `capture` UART RX hook kept 4 saved registers. Accounting for the
instrumentation:

- **Idle prompt:** subtract 5 bytes from raw peak and add 27 bytes (+22
  `.bss` + 5 stack) to raw gap.
- **ZMODEM (`cli_rz` → `zm_receive` → `receive_batch`):** subtract 7 bytes
  (5 in `cli_loop` + 2 in `receive_batch`) from raw peak and add 29 bytes
  (+22 `.bss` + 7 stack) to raw gap.

**Deviation from the plan:** a script ran `sz -vv -b -w 1024` directly on the
serial port instead of from Minicom.

[ZMODEM receiver]: ../../../../../firmware/lib/util/zmodem.c
[set up Minicom]: ../../../../guides/monitor.md#send-from-minicom-with-zmodem
