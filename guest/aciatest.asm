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

; @file aciatest.asm: Self-checking suite for the two UART-connected ACIA pairs and UART1

        org     0feh
        dw      0100h                   ; .prg load/entry address

start:
        ld      sp, z8c_mb
        call    z8c_dma_require
        jp      main

        include "z80ctrl.asm"

; ============================================================================
; Physical UART baud codes
Z8C_BAUD_9600:  equ     07h
Z8C_BAUD_38400: equ     09h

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

        ld      hl, t_pairs
        ld      de, nm_pairs
        call    run_test

        ld      a, (n_fail)
        or      a
        jr      nz, summary             ; Never send loopback data to a redirected output
        ld      hl, t_loopback
        ld      de, nm_loopback
        call    run_test

        ld      hl, t_uart1_baud
        ld      de, nm_uart1_baud
        call    run_test

summary:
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
; Required test routes are UART0, UART1, detached, detached.
t_pairs:
        call    z8c_sys_info
        jp      nz, ret_fail
        ld      a, (z8c_mb + 9)
        cp      09h
        jp      nz, ret_fail
        ld      c, Z8C_ACIA0_CTL
next_pair:
        ld      a, Z8C_ACIA_RESET
        out     (c), a
        in      a, (c)
        or      a
        jp      nz, ret_fail
        ; SIMH CP/M polls again without a control write.
        call    check_status
        jp      nz, ret_fail
        ld      a, Z8C_ACIA_RESET
        out     (c), a
        ld      a, 15h                  ; explicit 8N1 initialization
        out     (c), a
        call    check_status
        jp      nz, ret_fail
        inc     c
        inc     c
        ld      a, c
        cp      Z8C_ACIA2_CTL           ; The remaining pairs can belong to hardware
        jr      c, next_pair
        ld      hl, s_acia_tx
        call    z8c_con_puts
        jp      ret_pass

check_status:
        in      a, (c)
        and     0feh                    ; allow pending input on either UART
        cp      Z8C_ACIA_TDRE
        ret

; Verify IRQ and RTS on an actual byte, with a bounded wait for loopback.
t_loopback:
        ld      a, (loopback)
        or      a
        ld      b, 2
        ret     z
        ld      a, 95h
        out     (Z8C_ACIA1_CTL), a
        ld      a, 5ah
        out     (Z8C_ACIA1_DAT), a
        ld      de, 0
wait_rx:
        in      a, (Z8C_ACIA1_CTL)
        and     81h
        cp      81h
        jr      z, pause_rx
        dec     de
        ld      a, d
        or      e
        jr      nz, wait_rx
        jp      ret_fail
pause_rx:
        ld      a, 55h
        out     (Z8C_ACIA1_CTL), a
        in      a, (Z8C_ACIA1_CTL)
        and     81h
        jp      nz, ret_fail
        ld      a, 15h
        out     (Z8C_ACIA1_CTL), a
        in      a, (Z8C_ACIA1_CTL)
        and     81h
        cp      1
        jp      nz, ret_fail
        in      a, (Z8C_ACIA1_DAT)
        cp      5ah
        jp      nz, ret_fail
        jp      ret_pass

; UART1 baud rate switching, bounds check, and restore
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

nm_pairs:       db "acia_pairs", 0
nm_loopback:    db "acia_loopback", 0
nm_uart1_baud:  db "uart1_baud_rt", 0

n_pass:         db 0
n_fail:         db 0
n_skip:         db 0
loopback:       db 0
saved_uart1_baud: db 0

; Scratch RAM immediately after the loaded program.
argbuf:         equ $
