; Print a packed BCD date and time from the board RTC via SIMH.
        org     0fah
        db      Z8C_PRG_MAGIC, Z8C_PRG_BANKS
        dw      0100h, 0

        ld      sp, Z8C_STACK
        call    z8c_simh_probe
        jr      nz, clock_error
        ld      hl, calendar
        call    z8c_simh_get_zsdos_clock
        ld      a, (calendar + 1)       ; month zero means the clock is unavailable
        or      a
        jr      z, clock_error

        ld      hl, calendar            ; year, month, day
        ld      b, 3
        ld      c, '-'
        call    print_fields

        ld      a, ' '
        call    z8c_con_putc
        ld      hl, calendar + 3        ; hours, minutes, seconds
        ld      b, 3
        ld      c, ':'
        call    print_fields
        call    z8c_con_crlf
        halt

; Print B packed BCD bytes from HL, separated by C. Advances HL and clears B.
; Clobbers AF and preserves C and DE.
print_fields:
        ld      a, (hl)
        rrca
        rrca
        rrca
        rrca
        and     0fh                     ; tens digit
        add     a, '0'
        call    z8c_con_putc
        ld      a, (hl)
        and     0fh                     ; units digit
        add     a, '0'
        call    z8c_con_putc
        inc     hl
        dec     b
        ret     z
        ld      a, c
        call    z8c_con_putc
        jr      print_fields

clock_error:
        ld      hl, clock_error_msg
        call    z8c_con_puts
        halt

        include "z80ctrl.asm"

calendar:       ds 6
clock_error_msg: db "Cannot read the clock.", 0dh, 0ah, 0
