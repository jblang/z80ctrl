# Disassembler and file service stack measurements

**Complete · 2026-12-17.** Disassembly listings use at most 755 bytes of stack
on stock Rev 6. Copies through a mapped drive use at most 1,348 bytes, or 1,372
in a full `romwbw` session. More than 10,900 bytes of SRAM stay free.

The measurements used checkout `6f6b567` with a 20 MHz AVR, 10 MHz Z80 and
UART0 at 115200 baud. The card marker was `REV6 E94E-A264 11f053528bf1`.

## Outcome

### Disassembler listings (UART0 at 115200 baud)

Listings read `DATA.BIN` loaded at `2000h` (16,640 bytes) and a synthetic
32-byte worst-case sequence poked at `2000h`–`201Fh` (`fd 7e 01 dd 36 80 ff
dd cb 80 06 fd 21 34 12 dd cb 80 06 dd 36 7f 00 dd cb 7f fe fd 36 80 aa 76`)
whose fifth instruction (`DD CB 80 06`) crosses the 16-byte refill boundary
at `2010h`. Each command ran three times.

| Range & input | Lines | UART bytes | Elapsed (s) | Raw peak / gap (B) | Stock-adjusted peak / gap (B) |
| --- | ---: | ---: | ---: | ---: | ---: |
| `disasm 2000 20ff` (`DATA.BIN`, 256 B) | 192 | 6,044 | 0.5642 (all 3) | 760 / 11,499 | 755 / 11,526 |
| `disasm 2000 23ff` (`DATA.BIN`, 1,024 B) | 764 | 24,066 | 2.2007–2.2008 | 760 / 11,499 | 755 / 11,526 |
| `disasm 2000 201f` (worst-case 32 B) | 9 | 333 | 0.0453–0.0456 | 758–760 / 11,499–11,501 | 753–755 / 11,526–11,528 |

All disassembly listings stayed at or below 755 bytes of stock stack
(70 bytes above the 685-byte stock idle monitor prompt) with 11,526 bytes
(11.26 KiB) of free SRAM gap and zero overflow.

### Mapped `PIP` copies through final close

With `/TESTS/WORK` shared read/write as `C:` and mapped with
`NETWORK K:=C:[0]`, each 16,640-byte (130-record) `DATA.BIN` copy ran on
both `/ROMWBW/HD0.IMG` slices after pausing to arm the stack watermark and
resuming with `run`. A full `cli_romwbw` session on slice 0 (from `romwbw`
ROM load through both copies and `ERA A:LOCAL.BIN`) was also measured.

| Workload | Elapsed (s) | Raw peak / gap (B) | Stock-adjusted peak / gap (B) |
| --- | ---: | ---: | ---: |
| Slice 0 (CP/M 2.2, `CPNETLDR`) `PIP A:LOCAL.BIN=K:DATA.BIN[O]` | 3.2467 | 1,223 / 11,036 | 1,218 / 11,063 |
| Slice 0 (CP/M 2.2, `CPNETLDR`) `PIP K:NET0.BIN=A:LOCAL.BIN[O]` | 2.5975 | 1,353 / 10,906 | 1,348 / 10,933 |
| Slice 3 (Banked CP/M 3, `NDOS3`) `PIP A:LOCAL.BIN=K:DATA.BIN[O]` | 2.3737 | 1,223 / 11,036 | 1,218 / 11,063 |
| Slice 3 (Banked CP/M 3, `NDOS3`) `PIP K:NET3.BIN=A:LOCAL.BIN[O]` | 1.3792 | 1,351 / 10,908 | 1,346 / 10,935 |
| Slice 0 full `cli_romwbw` session (boot + both copies + `ERA`) | — | 1,377 / 10,882 | 1,372 / 10,909 |

`NET0.BIN` and `NET3.BIN` read back over ZMODEM matched `DATA.BIN` byte for
byte. Peak mapped file-service stack use (including FatFs write and final
close) stayed at 1,348 bytes via `run` (1,372 bytes from `romwbw`), leaving
10,909–10,933 bytes (10.65–10.68 KiB) of free SRAM gap. Stock Rev 6 firmware
was restored and verified afterward (`run_board.py run --upload` passed in
83.213 s).

## Original plan

The [decoder comparison] counted stack bytes only through entry to
`printf_P`. Measure peak stack use and elapsed time on the board for a fixed
listing, recording the address range, input bytes, baud rate and output
destination.

The [mapped file service] also stages a record on the AVR stack. Measure
peak use during a [mapped PIP copy], including the final close. Use the
[stack measurement method] and keep the card and clock fixed.

## Measurement method and overhead

Measurements used the same isolated diagnostic Rev 6 watermark build
described in the [stack measurement method] (`RAMEND = 0x40ff`,
`heap_start = heap_before = heap_after = 0x111d`, `idle_sp = 0x3eda`,
+22 bytes static `.bss`). Comparing `avr-objdump` prologues against stock
Rev 6 (`6f6b567`) confirmed zero frame-size change in `disasm_mem` (56-byte
local frame, 18 saved registers), `cli_romwbw`, `cli_run` and
`ffw_write_exact`, and +5 saved-register bytes in `cli_loop`. Therefore,
every case above subtracts 5 bytes from raw peak stack and adds 27 bytes
(+22 `.bss` + 5 stack) to raw gap.

[decoder comparison]: disassembler-size.md#memory-reads-and-stack-use
[mapped file service]: ../guest-software-and-storage/romwbw-fat-drives.md#rev-6-and-z80-size
[mapped PIP copy]: ../../../hardware-validation.md#time-a-cpm-file-copy
[stack measurement method]: zmodem-stack-use.md
