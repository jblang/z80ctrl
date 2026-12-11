; Read the real-time clock and print the date and time.
        org     0feh
        dw      0100h

        ld      sp, z8c_mb
        call    z8c_dma_require
        call    z8c_rtc_get
        jr      nz, clock_error

        ld      hl, z8c_mb + 1          ; year, month, day
        ld      b, 3
        ld      c, '-'
        call    print_fields

        ld      a, ' '
        call    z8c_con_putc
        ld      hl, z8c_mb + 4          ; hours, minutes, seconds
        ld      b, 3
        ld      c, ':'
        call    print_fields
        call    z8c_con_crlf
        halt

; Print B packed BCD fields from HL with separator C.
print_fields:
        ld      a, (hl)
        rrca
        rrca
        rrca
        rrca
        call    print_digit             ; tens digit from the high nibble
        ld      a, (hl)
        call    print_digit
        inc     hl
        dec     b
        ret     z
        ld      a, c
        call    z8c_con_putc
        jr      print_fields

; Print the packed BCD digit in the low nibble of A.
print_digit:
        and     0fh
        add     a, '0'
        jp      z8c_con_putc

clock_error:
        ld      hl, clock_error_msg
        call    z8c_con_puts
        halt

        include "z80ctrl.asm"

clock_error_msg: db "Cannot read the clock.", 0dh, 0ah, 0
