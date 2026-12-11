; Print the timer before and after waiting approximately one second.
        org     0feh
        dw      0100h

        ld      sp, z8c_mb
        call    z8c_dma_require
        call    z8c_tmr_get
        jr      nz, timer_error
        ld      hl, (z8c_mb + 4)
        ld      (start_tick_low), hl    ; save the low word across DMA calls
        call    print_ticks
        ld      hl, wait_msg
        call    z8c_con_puts

; Poll the low word until 50 ticks have elapsed since the first sample.
wait_second:
        call    z8c_tmr_get
        jr      nz, timer_error
        ld      hl, (z8c_mb + 4)
        ld      de, (start_tick_low)
        or      a
        sbc     hl, de                  ; count across a low-word wrap
        ld      de, Z8C_TMR_FREQ
        or      a
        sbc     hl, de
        jr      c, wait_second

        call    print_ticks
        halt

; The timer reply holds four little-endian bytes. Display eight hex digits.
print_ticks:
        ld      hl, tick_msg
        call    z8c_con_puts
        ld      hl, z8c_mb + 7          ; print the most significant byte first
        ld      b, 4
print_byte:
        ld      a, (hl)
        rrca
        rrca
        rrca
        rrca
        call    print_digit
        ld      a, (hl)
        call    print_digit
        dec     hl
        djnz    print_byte
        jp      z8c_con_crlf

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
start_tick_low: dw 0
