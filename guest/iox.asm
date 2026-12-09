; Drive GPIO A0 low and high, reading GPIO A1 after each write.
; Connect A0 to A1 on an otherwise unused port A at expander address 1.
        org     0feh
        dw      0100h

        ld      sp, 0ffffh
        ld      c, Z8C_CH2_CTL
        ld      e, Z8C_IOX_OLATA
        xor     a                      ; start with a low output latch
        call    z8c_iox_chan_wr
        ld      e, Z8C_IOX_IODIRA
        ld      a, 0feh                ; A0 is output, A1–A7 are inputs
        call    z8c_iox_chan_wr

        ld      b, 0
set_output:
        ld      e, Z8C_IOX_OLATA
        ld      a, b
        call    z8c_iox_chan_wr

        ld      hl, output_msg
        call    z8c_con_puts
        ld      a, b
        add     a, '0'
        call    z8c_con_putc
        ld      hl, input_msg
        call    z8c_con_puts

        ld      a, Z8C_IOX_GPIOA
        call    z8c_iox_chan_rd
        and     02h                    ; isolate A1 and shift it to bit 0
        rrca
        add     a, '0'
        call    z8c_con_putc
        call    z8c_con_crlf

        inc     b
        ld      a, b
        cp      2
        jr      c, set_output

        ld      e, Z8C_IOX_IODIRA
        ld      a, 0ffh                ; leave all of port A as inputs
        call    z8c_iox_chan_wr
        halt

        include "z80ctrl.asm"

output_msg:     db "A0: ", 0
input_msg:      db ", A1: ", 0
