; Print the timer before and after waiting approximately one second.
        org     0fah
        db      Z8C_PRG_MAGIC, Z8C_PRG_BANKS
        dw      0100h, 0

        ld      sp, 0ffffh
        call    z8c_probe
        jr      nz, timer_error
        call    sample_ms
        ld      de, (sample)
        push    de
        call    print_ticks
        ld      hl, wait_msg
        call    z8c_con_puts
        pop     de

; Poll the low word and compare modulo 65536.
wait_second:
        call    sample_ms
        ld      hl, (sample)
        or      a
        sbc     hl, de
        ld      bc, 1000
        or      a
        sbc     hl, bc
        jr      c, wait_second
        call    print_ticks
        halt

sample_ms:
        push    bc
        push    hl
        ld      a, Z8C_CMD_UPTIME_MS
        out     (Z8C_CTRL_SEL), a
        ld      hl, sample
        ld      bc, 0406h
        inir
        pop     hl
        pop     bc
        ret

print_ticks:
        ld      hl, tick_msg
        call    z8c_con_puts
        ld      hl, sample + 3
        ld      b, 4
print_high:
        ld      a, (hl)
        call    print_byte
        dec     hl
        djnz    print_high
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

tick_msg:       db "Milliseconds: ", 0
wait_msg:       db "waiting approx 1 second", 0dh, 0ah, 0
error_msg:      db "Cannot read the timer.", 0dh, 0ah, 0

sample: dw 0,0
