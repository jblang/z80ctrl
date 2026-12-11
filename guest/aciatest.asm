; z80ctrl (https://github.com/jblang/z80ctrl)
; Copyright 2018-2026 J.B. Langston
;
; Permission is hereby granted, free of charge, to any person obtaining a
; copy of this software and associated documentation files (the "Software"),
; to deal in the Software without restriction, including without limitation
; the rights to use, copy, modify, merge, publish, distribute, sublicense,
; and/or sell copies of the Software, and to permit persons to whom the
; Software is furnished to do so, subject to the following conditions:
;
; The above copyright notice and this permission notice shall be included in
; all copies or substantial portions of the Software.
;
; THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
; IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
; FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
; AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
; LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
; FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
; DEALINGS IN THE SOFTWARE.

; @file aciatest.asm: Self-checking suite for the 6850 ACIA and UART channels

        org     0feh
        dw      0100h                   ; .prg load/entry address

start:
        ld      sp, z8c_mb
        call    z8c_dma_require
        jp      main

        include "z80ctrl.asm"

; ============================================================================
; 6850 ACIA control/status bitmasks & RomWBW SER_BAUD* 5-bit codes
; ============================================================================
ACIA_CR_RESET:  equ     03h             ; Master Reset
ACIA_CR_DIV16:  equ     01h             ; Clock divide /16
ACIA_CR_DIV64:  equ     02h             ; Clock divide /64
ACIA_CR_8N1:    equ     14h             ; 8 data bits, 1 stop, no parity
ACIA_CR_INIT:   equ     15h             ; /16, 8N1, RTS active, IRQ disabled
ACIA_CR_RTSOFF: equ     40h             ; Deassert RTS (pauses RX in acia.c)
ACIA_CR_RIE:    equ     80h             ; Receive interrupt enable

ACIA_ST_RDRF:   equ     01h             ; Receive data register full
ACIA_ST_TDRE:   equ     02h             ; Transmit data register empty
ACIA_ST_IRQ:    equ     80h             ; Interrupt request active

Z8C_BAUD_9600:  equ     07h
Z8C_BAUD_19200: equ     08h
Z8C_BAUD_38400: equ     09h
Z8C_BAUD_57600: equ     18h
Z8C_BAUD_115200: equ     19h

; ============================================================================
; Channel binding & 6850 ACIA primitives
; ============================================================================

; Bind channel A (0..3) to ACIA mode (flags = 0)
;   IN: A = chan 0..3, B = uart 0..1, C = init ctrl reg, D = ctrl_port, E = data_port
;   OUT: A = status (Z iff 0)
acia_bind:
        ld      l, 0
; L holds the binding flags for callers entering here.
acia_bind_fl:
        push    af
        push    bc
        push    de
        push    hl
        call    z8c_mb_clear
        pop     hl
        ld      a, l
        ld      (z8c_mb + 5), a         ; flags
        pop     de
        ld      a, d
        ld      (z8c_mb + 6), a         ; ctrl_port
        ld      a, e
        ld      (z8c_mb + 7), a         ; data_port
        pop     bc
        ld      a, b
        ld      (z8c_mb + 3), a         ; unit
        ld      a, c
        ld      (z8c_mb + 4), a         ; reg
        pop     af
        ld      (z8c_mb + 1), a         ; chan
        ld      a, Z8C_CHAN_ACIA
        ld      (z8c_mb + 2), a         ; type
        jp      z8c_chan_cfg

; Issue 6850 Master Reset (0x03) to ctrl port C
acia_reset:
        ld      a, ACIA_CR_RESET
        out     (c), a
        ret

; Write control register byte A to ctrl port C
acia_ctrl:
        out     (c), a
        ret

; Read 6850 status register from ctrl port C into A
acia_status:
        in      a, (c)
        ret

; Test RX ready (C = ctrl port -> NZ if RDRF)
acia_rxrdy:
        in      a, (c)
        and     ACIA_ST_RDRF
        ret

; Test TX ready (C = ctrl port -> NZ if TDRE)
acia_txrdy:
        in      a, (c)
        and     ACIA_ST_TDRE
        ret

; Read 1 byte (blocking) via consecutive ports (C = ctrl, C+1 = data)
acia_getc:
        in      a, (c)
        and     ACIA_ST_RDRF
        jr      z, acia_getc
        inc     c
        in      a, (c)
        dec     c
        ret

; Write byte A (blocking) via consecutive ports (C = ctrl, C+1 = data)
;   Preserves AF, BC, DE, HL
acia_putc:
        push    af
wait_acia_tx:
        in      a, (c)
        and     ACIA_ST_TDRE
        jr      z, wait_acia_tx
        pop     af
        inc     c
        out     (c), a
        dec     c
        ret

; Write NUL-terminated string HL via consecutive ACIA ports (C = ctrl, C+1 = data)
acia_puts:
        ld      a, (hl)
        or      a
        ret     z
        call    acia_putc
        inc     hl
        jr      acia_puts

; Flush buffered RX FIFO on raw Z8C_CHAN_UART ctrl port C
acia_uart_flsh:
        ld      a, 01h
        out     (c), a
        ret

; ============================================================================
; Test runner
; ============================================================================
; With a UART1 TX-to-RX jumper, the loopback argument enables receive tests.
main:
        ld      hl, argbuf
        ld      de, 128
        call    z8c_sys_args
        jr      nz, bad_args
        ld      a, b
        cp      2
        jr      c, start_suite
        jr      nz, bad_args
        call    z8c_arg_next
        ld      hl, s_loopback
check_arg:
        ld      a, (de)
        cp      (hl)
        jr      nz, bad_args
        inc     hl
        inc     de
        or      a
        jr      nz, check_arg
        inc     a
        ld      (loopback), a
        jr      start_suite
bad_args:
        ld      hl, s_usage
        call    z8c_con_puts
        halt

start_suite:
        ld      hl, s_banner
        call    z8c_con_puts

        ld      a, 3
        call    z8c_chan_info
        jr      nz, ch3_busy
        ld      a, (z8c_mb + 2)
        cp      Z8C_CHAN_NONE
        jr      nz, ch3_busy
        ld      a, (z8c_mb + 6)
        ld      hl, z8c_mb + 7
        and     (hl)                    ; Both ports must be FFh (unassigned) before the suite takes channel 3
        cp      0ffh
        jr      z, run_suite
ch3_busy:
        ld      hl, s_ch3
        call    z8c_con_puts
        halt

run_suite:
        ld      hl, t_master_rst
        ld      de, nm_master_rst
        call    run_test

        ld      hl, t_init_tdre
        ld      de, nm_init_tdre
        call    run_test

        ld      hl, t_ctrl_sync
        ld      de, nm_ctrl_sync
        call    run_test

        ld      hl, t_ro_ctrl
        ld      de, nm_ro_ctrl
        call    run_test

        ld      hl, t_relocate
        ld      de, nm_relocate
        call    run_test

        ld      hl, t_tx_console
        ld      de, nm_tx_console
        call    run_test

        ld      hl, t_uart_bits
        ld      de, nm_uart_bits
        call    run_test

        ld      hl, t_rx_flush
        ld      de, nm_rx_flush
        call    run_test

        ld      hl, t_altair_map
        ld      de, nm_altair_map
        call    run_test

        ld      hl, t_uart1_baud
        ld      de, nm_uart1_baud
        call    run_test

        ; Restore Ch 3 to CHANNEL_NONE unconditionally
        call    z8c_mb_clear
        ld      a, 3
        ld      (z8c_mb + 1), a
        ld      a, Z8C_CHAN_NONE
        ld      (z8c_mb + 2), a
        ld      a, 0ffh
        ld      (z8c_mb + 6), a
        ld      (z8c_mb + 7), a
        call    z8c_chan_cfg

        ld      hl, s_summary
        call    z8c_con_puts
        ld      a, (n_pass)
        call    print_decimal_byte
        ld      hl, s_passed
        call    z8c_con_puts
        ld      a, (n_fail)
        call    print_decimal_byte
        ld      hl, s_failed
        call    z8c_con_puts
        ld      a, (n_skip)
        call    print_decimal_byte
        ld      hl, s_skipped
        call    z8c_con_puts
        call    z8c_con_crlf
        halt

; Call the test at HL and report its name from DE. B gives pass, fail or skip (0, 1, 2).
run_test:
        push    de
        call    call_test
        pop     de
        ld      c, a
        ld      a, b
        or      a
        jr      z, report_pass
        cp      2
        jr      z, report_skip

        ld      hl, n_fail
        inc     (hl)
        ld      hl, s_fail
        call    z8c_con_puts
        ex      de, hl
        call    z8c_con_puts
        ld      hl, s_det_l
        call    z8c_con_puts
        ld      a, c
        call    print_hex_byte
        ld      a, ')'
        call    z8c_con_putc
        jp      z8c_con_crlf

report_pass:
        ld      hl, n_pass
        inc     (hl)
        ld      hl, s_pass
        jr      print_result_name

report_skip:
        ld      hl, n_skip
        inc     (hl)
        ld      hl, s_skip

print_result_name:
        call    z8c_con_puts
        ex      de, hl
        call    z8c_con_puts
        jp      z8c_con_crlf

call_test:
        jp      (hl)

ret_pass:
        ld      b, 0
        xor     a
        ret

ret_fail:
        ld      b, 1
        ret

; ============================================================================
; Test 1: Bind Ch 3 as ACIA unit 1 @ 0x20/0x21 with Master Reset 0x03
; ============================================================================
t_master_rst:
        ld      a, 3
        ld      b, 1
        ld      c, ACIA_CR_RESET
        ld      de, 2021h               ; D and E carry the relocated control and data ports
        call    acia_bind
        jp      nz, ret_fail

        ld      c, 20h
        call    acia_status
        or      a
        ld      a, 0e1h
        jp      nz, ret_fail

        ld      a, 3
        call    z8c_chan_info
        jp      nz, ret_fail
        ld      a, (z8c_mb + 2)
        cp      Z8C_CHAN_ACIA
        ld      a, 0e2h
        jp      nz, ret_fail
        ld      a, (z8c_mb + 3)
        cp      1
        ld      a, 0e3h
        jp      nz, ret_fail
        ld      a, (z8c_mb + 4)
        cp      ACIA_CR_RESET
        ld      a, 0e4h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 2: ACIA init (0x15) enables TDRE and clears IRQ
; ============================================================================
t_init_tdre:
        ld      c, 20h
        ld      a, ACIA_CR_INIT
        call    acia_ctrl
        call    acia_status
        ld      b, a
        and     ACIA_ST_TDRE
        ld      a, 0e1h
        jp      z, ret_fail
        ld      a, b
        and     ACIA_ST_IRQ
        ld      a, 0e2h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 3: ACIA RTSOFF, RIE, and CHAN_INFO reg sync
; ============================================================================
t_ctrl_sync:
        ; 0x55 = INIT | RTSOFF -> RDRF=0, IRQ=0, TDRE=1
        ld      c, 20h
        ld      a, ACIA_CR_INIT + ACIA_CR_RTSOFF
        call    acia_ctrl
        call    acia_status
        and     ACIA_ST_RDRF + ACIA_ST_TDRE + ACIA_ST_IRQ
        cp      ACIA_ST_TDRE
        ld      a, 0e1h
        jp      nz, ret_fail
        ld      a, 3
        call    z8c_chan_info
        jp      nz, ret_fail
        ld      a, (z8c_mb + 4)
        cp      ACIA_CR_INIT + ACIA_CR_RTSOFF
        ld      a, 0e2h
        jp      nz, ret_fail

        ; 0x95 = INIT | RIE -> CHAN_INFO reflects 0x95
        ld      c, 20h
        ld      a, ACIA_CR_INIT + ACIA_CR_RIE
        call    acia_ctrl
        ld      a, 3
        call    z8c_chan_info
        jp      nz, ret_fail
        ld      a, (z8c_mb + 4)
        cp      ACIA_CR_INIT + ACIA_CR_RIE
        ld      a, 0e3h
        jp      nz, ret_fail

        ; 0xD5 = INIT | RTSOFF | RIE -> RTSOFF still suppresses RDRF/IRQ, TDRE=1
        ld      c, 20h
        ld      a, ACIA_CR_INIT + ACIA_CR_RTSOFF + ACIA_CR_RIE
        call    acia_ctrl
        call    acia_status
        and     ACIA_ST_RDRF + ACIA_ST_TDRE + ACIA_ST_IRQ
        cp      ACIA_ST_TDRE            ; Pausing RX leaves only the transmitter ready
        ld      a, 0e4h
        jp      nz, ret_fail
        ld      a, 3
        call    z8c_chan_info
        jp      nz, ret_fail
        ld      a, (z8c_mb + 4)
        cp      ACIA_CR_INIT + ACIA_CR_RTSOFF + ACIA_CR_RIE
        ld      a, 0e5h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 4: Z8C_CHAN_RO_CTL ignores Master Reset writes to control port
; ============================================================================
t_ro_ctrl:
        ld      a, 3
        ld      b, 1
        ld      c, ACIA_CR_INIT
        ld      de, 2021h
        ld      l, Z8C_CHAN_RO_CTL
        call    acia_bind_fl
        jp      nz, ret_fail

        ld      c, 20h
        call    acia_reset
        call    acia_txrdy
        ld      a, 0e1h
        jp      z, ret_fail

        ld      a, 3
        call    z8c_chan_info
        jp      nz, ret_fail
        ld      a, (z8c_mb + 4)
        cp      ACIA_CR_INIT
        ld      a, 0e2h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 5: Dynamic relocation 0x20/0x21 -> 0x24/0x25 frees old ports
; ============================================================================
t_relocate:
        ld      a, 3
        ld      b, 1
        ld      c, ACIA_CR_RESET
        ld      de, 2425h
        call    acia_bind
        jp      nz, ret_fail

        in      a, (20h)                ; The old control port should read as an unassigned port
        cp      0ffh
        ld      a, 0e1h
        jp      nz, ret_fail
        in      a, (21h)
        cp      0ffh
        ld      a, 0e2h
        jp      nz, ret_fail

        ld      c, 24h
        call    acia_status
        or      a
        ld      a, 0e3h
        jp      nz, ret_fail
        ld      a, ACIA_CR_INIT
        call    acia_ctrl
        call    acia_txrdy
        ld      a, 0e4h
        jp      z, ret_fail
        jp      ret_pass

; ============================================================================
; Test 6: ACIA TX stream on UART0 console through 0x24/0x25
; ============================================================================
t_tx_console:
        ld      a, 3
        ld      b, 0                    ; UART0 console
        ld      c, ACIA_CR_INIT
        ld      de, 2425h
        call    acia_bind
        jp      nz, ret_fail

        ld      c, 24h
        call    acia_txrdy
        ld      a, 0e1h
        jp      z, ret_fail
        ld      hl, s_acia_tx
        call    acia_puts
        jp      ret_pass

; ============================================================================
; Test 7: Raw UART channel status bits on Ch 0 (0x00) and Ch 1 (0x02)
; ============================================================================
t_uart_bits:
        in      a, (Z8C_CH0_CTL)
        and     Z8C_UART_TXRDY
        ld      a, 0e1h
        jp      z, ret_fail

        in      a, (Z8C_CH1_CTL)
        and     Z8C_UART_TXRDY + Z8C_UART_TXIDLE
        cp      Z8C_UART_TXRDY + Z8C_UART_TXIDLE
        ld      a, 0e2h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 8: Z8C_CHAN_UART RX flush on Ch 3 (0x24/0x25)
; ============================================================================
t_rx_flush:
        ld      a, (loopback)
        or      a
        ld      b, 2
        ret     z

        call    z8c_mb_clear
        ld      a, 3
        ld      (z8c_mb + 1), a
        ld      a, Z8C_CHAN_UART
        ld      (z8c_mb + 2), a
        ld      a, 1
        ld      (z8c_mb + 3), a
        ld      a, 24h
        ld      (z8c_mb + 6), a
        ld      a, 25h
        ld      (z8c_mb + 7), a
        call    z8c_chan_cfg
        jp      nz, ret_fail

        ld      c, 24h
        call    acia_uart_flsh          ; discard any old bytes before sending
        in      a, (24h)
        and     Z8C_UART_TXRDY
        ld      a, 0e1h
        jp      z, ret_fail
        ld      a, 055h
        out     (25h), a                ; Send the test byte through the UART1 loopback jumper
        ld      de, 0ffffh
wait_rx_before_flush:
        in      a, (24h)
        and     Z8C_UART_RXRDY
        jr      nz, flush_received_byte
        dec     de
        ld      a, d
        or      e
        jr      nz, wait_rx_before_flush
        ld      a, 0e2h
        jp      ret_fail
flush_received_byte:
        call    acia_uart_flsh
        in      a, (24h)
        and     Z8C_UART_RXRDY + Z8C_UART_TXRDY ; After flushing RX, the transmit-ready bit should still be set
        cp      Z8C_UART_TXRDY
        ld      a, 0e3h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 9: SIMH/Altair 0x10 and 0x12 aliases match Ch 0 (0x00) and Ch 1 (0x02)
; ============================================================================
t_altair_map:
        call    z8c_sys_info
        jp      nz, ret_fail
        ld      a, (z8c_mb + 1)
        and     Z8C_FEAT_SIMH_FLOPPY
        ld      b, 2                    ; SKIP when the aliases are absent
        ret     z
        in      a, (Z8C_ALT0_CTL)
        cp      0ffh
        jp      z, ret_fail
        and     Z8C_UART_TXRDY
        ld      b, a
        in      a, (Z8C_CH0_CTL)
        and     Z8C_UART_TXRDY
        cp      b
        ld      a, 0e1h
        jp      nz, ret_fail

        in      a, (Z8C_ALT1_CTL)
        cp      0ffh
        jp      z, ret_fail
        and     Z8C_UART_TXRDY + Z8C_UART_TXIDLE
        ld      b, a
        in      a, (Z8C_CH1_CTL)
        and     Z8C_UART_TXRDY + Z8C_UART_TXIDLE
        cp      b
        ld      a, 0e2h
        jp      nz, ret_fail
        ld      a, (loopback)
        or      a
        jp      z, ret_pass

        ; Exercise both directions of the UART1 data alias on the TX/RX jumper.
        ld      c, Z8C_CH1_CTL
        call    acia_uart_flsh
        ld      a, 05ah
        out     (Z8C_ALT1_DAT), a
        call    wait_uart1_rx
        jp      z, ret_fail
        in      a, (Z8C_CH1_DAT)
        cp      05ah
        jp      nz, ret_fail
        ld      a, 0a5h
        out     (Z8C_CH1_DAT), a
        call    wait_uart1_rx
        jp      z, ret_fail
        in      a, (Z8C_ALT1_DAT)
        cp      0a5h
        jp      nz, ret_fail
        jp      ret_pass

; Poll the primary UART1 RX queue with a finite timeout (Z on timeout).
wait_uart1_rx:
        ld      de, 0ffffh
wait_rx_loop:
        in      a, (Z8C_CH1_CTL)
        and     Z8C_UART_RXRDY
        ret     nz
        dec     de
        ld      a, d
        or      e
        jr      nz, wait_rx_loop
        ret

; ============================================================================
; Test 10: UART1 baud rate switching, bounds check, and restore
; ============================================================================
t_uart1_baud:
        call    z8c_sys_info
        jp      nz, ret_fail
        ld      a, (z8c_mb + 7)         ; uart_baud[1]
        cp      20h                     ; only codes 0..31 can be restored
        ld      b, 2                    ; SKIP for a custom monitor baud rate
        ret     nc
        ld      (saved_uart1_baud), a

        ld      b, 1
        ld      a, Z8C_BAUD_9600
        call    z8c_sys_baud
        jr      nz, restore_baud_on_failure
        ld      a, (z8c_mb + 2)
        cp      Z8C_BAUD_9600
        ld      a, 0e1h
        jr      nz, restore_baud_on_failure
        call    z8c_sys_info
        jr      nz, restore_baud_on_failure
        ld      a, (z8c_mb + 7)
        cp      Z8C_BAUD_9600
        ld      a, 0e2h
        jr      nz, restore_baud_on_failure

        ld      b, 1
        ld      a, Z8C_BAUD_38400
        call    z8c_sys_baud
        jr      nz, restore_baud_on_failure
        call    z8c_sys_info
        jr      nz, restore_baud_on_failure
        ld      a, (z8c_mb + 7)
        cp      Z8C_BAUD_38400
        ld      a, 0e3h
        jr      nz, restore_baud_on_failure

        ; Invalid UART 2 must return Z8C_ST_RANGE
        ld      b, 2
        ld      a, Z8C_BAUD_9600
        call    z8c_sys_baud
        cp      Z8C_ST_RANGE
        jr      nz, restore_baud_on_failure

        ; Restore original UART1 baud
        ld      b, 1
        ld      a, (saved_uart1_baud)
        call    z8c_sys_baud
        jp      nz, ret_fail
        ld      a, (saved_uart1_baud)
        ld      hl, z8c_mb + 2
        cp      (hl)
        ld      a, 0e4h
        jp      nz, ret_fail
        jp      ret_pass

; Attempt to restore UART1 even when a baud-rate check fails. Keep its detail code.
restore_baud_on_failure:
        push    af
        ld      b, 1
        ld      a, (saved_uart1_baud)
        call    z8c_sys_baud
        pop     af
        jp      ret_fail

; ============================================================================
; Formatting helpers & strings
; ============================================================================
print_hex_byte:
        push    af
        rrca
        rrca
        rrca
        rrca
        call    print_hex_digit
        pop     af
print_hex_digit:
        and     0fh
        add     a, '0'
        cp      '9' + 1
        jr      c, emit_hex_digit
        add     a, 'A' - '9' - 1
emit_hex_digit:
        jp      z8c_con_putc

print_decimal_byte:
        ld      b, 0
        ld      c, 100
        call    print_decimal_digit
        ld      c, 10
        call    print_decimal_digit
        add     a, '0'
        jp      z8c_con_putc

print_decimal_digit:
        ld      d, '0' - 1
count_decimal_digit:
        inc     d
        sub     c
        jr      nc, count_decimal_digit
        add     a, c                    ; Recover the remainder for the next digit
        push    af
        ld      a, d
        cp      '0'
        jr      nz, emit_decimal_digit
        bit     0, b                    ; Suppress a leading zero until a digit has been printed
        jr      z, finish_decimal_digit
emit_decimal_digit:
        ld      b, 1
        call    z8c_con_putc
finish_decimal_digit:
        pop     af
        ret

s_banner:       db "z80ctrl ACIA/UART test suite", 0dh, 0ah, 0
s_ch3:          db "ERROR: aciatest needs an unassigned channel 3", 0dh, 0ah, 0
s_usage:        db "usage: aciatest [loopback]", 0dh, 0ah, 0
s_loopback:     db "loopback", 0
s_acia_tx:      db "  [ACIA0 TX OK]", 0dh, 0ah, 0
s_pass:         db "PASS: ", 0
s_fail:         db "FAIL: ", 0
s_skip:         db "SKIP: ", 0
s_det_l:        db " (", 0
s_summary:      db "Summary: ", 0
s_passed:       db " passed, ", 0
s_failed:       db " failed, ", 0
s_skipped:      db " skipped", 0

nm_master_rst:  db "acia_master_rst", 0
nm_init_tdre:   db "acia_init_tdre", 0
nm_ctrl_sync:   db "acia_ctrl_sync", 0
nm_ro_ctrl:     db "acia_ro_ctrl", 0
nm_relocate:    db "acia_relocate", 0
nm_tx_console:  db "acia_tx_console", 0
nm_uart_bits:   db "uart_status_bits", 0
nm_rx_flush:    db "uart_rx_flush", 0
nm_altair_map:  db "uart_altair_map", 0
nm_uart1_baud:  db "uart1_baud_rt", 0

n_pass:         db 0
n_fail:         db 0
n_skip:         db 0
loopback:       db 0
saved_uart1_baud: db 0

; Scratch RAM immediately after the loaded program.
argbuf:         equ $
