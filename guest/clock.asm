; Read the real-time clock and print the date and time.
        org     0feh
        dw      0100h

        ld      sp, z8c_mb
        call    z8c_dma_require
        call    z8c_sys_info
        jr      nz, clock_error
        ld      a, (z8c_mb + 1)
        and     Z8C_FEAT_WBWRTC + Z8C_FEAT_CTRL
        cp      Z8C_FEAT_WBWRTC + Z8C_FEAT_CTRL
        jr      nz, clock_error

        ld      c, Z8C_CTRL_SEL
        ld      b, Z8C_RTC_SECOND       ; seconds latch the remaining fields
        ld      hl, calendar + 5        ; store in display order, year first
read_field:
        ld      a, b
        call    z8c_ctrl_rd
        cp      0ffh
        jr      z, clock_error
        ld      (hl), a
        dec     hl
        inc     b
        ld      a, b
        cp      Z8C_RTC_YEAR + 1
        jr      c, read_field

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

; Print B binary fields from HL with separator C and two digits per field.
print_fields:
        ld      d, '0'
        ld      a, (hl)
count_tens:
        cp      10
        jr      c, print_pair
        sub     10
        inc     d
        jr      count_tens
print_pair:
        ld      e, a
        ld      a, d
        call    z8c_con_putc
        ld      a, e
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
