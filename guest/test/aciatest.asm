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

        org     0fah
        db      Z8C_PRG_MAGIC, Z8C_PRG_BANKS
        dw      0100h, arg_count

        ld      sp, Z8C_STACK
        call    z8c_dma_require
        jp      main

        include "z80ctrl.asm"

; With a UART1 TX-to-RX jumper, the loopback argument enables receive tests.
main:
        ld      a, (arg_count)
        ld      de, argbuf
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
; Require both physical pairs. File outputs can also report TX-ready.
t_pairs:
        call    z8c_probe
        jp      nz, ret_fail
        in      a, (Z8C_CTRL_DAT)       ; features low
        in      a, (Z8C_CTRL_DAT)       ; features high
        in      a, (Z8C_CTRL_DAT)       ; ACIA0 route
        cp      11h
        jp      nz, ret_fail
        in      a, (Z8C_CTRL_DAT)       ; ACIA1 route
        cp      22h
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

n_pass:         db 0
n_fail:         db 0
n_skip:         db 0
loopback:       db 0

; Scratch RAM immediately after the loaded program.
arg_count:      equ $
argbuf:         equ arg_count + 1
