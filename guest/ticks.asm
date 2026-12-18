; Print the timer before and after waiting approximately one second.
        org     0feh
        dw      0100h

        ld      sp, 0ffffh
        ld      a, Z8C_TMR_HZ
        out     (Z8C_CTRL_SEL), a
        in      a, (Z8C_CTRL_DAT)
        cp      Z8C_TMR_FREQ
        jr      nz, timer_error

        ld      a, Z8C_TMR_TICK0
        out     (Z8C_CTRL_SEL), a
        in      a, (Z8C_CTRL_DAT)        ; latch the full count
        ld      e, a                    ; keep the starting low byte
        call    print_ticks
        ld      hl, wait_msg
        call    z8c_con_puts

; Select once, then poll with a single IN. Subtraction wraps modulo 256.
        ld      a, Z8C_TMR_TICK0
        out     (Z8C_CTRL_SEL), a
wait_second:
        in      a, (Z8C_CTRL_DAT)
        sub     e
        cp      Z8C_TMR_FREQ
        jr      c, wait_second
        add     a, e                    ; recover the low byte of the last sample
        call    print_ticks
        halt

; Print the three latched upper bytes, then the low byte supplied in A.
print_ticks:
        ld      d, a
        ld      hl, tick_msg
        call    z8c_con_puts
        ld      b, Z8C_TMR_TICK3
        ld      c, Z8C_CTRL_SEL
print_high:
        out     (c), b
        in      a, (Z8C_CTRL_DAT)
        call    print_byte
        dec     b
        ld      a, b
        cp      Z8C_TMR_TICK0
        jr      nz, print_high
        ld      a, d
        call    print_byte
        jp      z8c_con_crlf

print_byte:
        push    af
        rrca
        rrca
        rrca
        rrca
        call    print_digit
        pop     af
print_digit:
        and     0fh
        add     a, '0'
        cp      '9' + 1
        jr      c, write_hex_digit
        add     a, 'A' - '9' - 1
write_hex_digit:
        jp      z8c_con_putc

timer_error:
        ld      hl, error_msg
        call    z8c_con_puts
        halt

        include "z80ctrl.asm"

tick_msg:       db "Ticks: ", 0
wait_msg:       db "waiting approx 1 second", 0dh, 0ah, 0
error_msg:      db "Cannot read the timer.", 0dh, 0ah, 0
