; Drive GPIO A0 low and high, reading GPIO A1 after each write.
; Connect A0 to A1 on an otherwise unused port A at expander address 1.
        org     0feh
        dw      0100h

        ld      sp, 0ffffh
        ld      c, Z8C_CH2_CTL
        ld      e, Z8C_IOX_OLATA
        xor     a                       ; set the latch before enabling output
        call    z8c_iox_chan_wr
        ld      e, Z8C_IOX_IODIRA
        ld      a, 0feh                 ; drive only A0
        call    z8c_iox_chan_wr

        ld      b, 0                    ; B is the latch value for this pass (0 then 1)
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
        call    z8c_iox_chan_rd         ; Read the pins, including the signal looped back from A0
        and     02h                     ; keep only the loopback input on A1
        rrca
        add     a, '0'
        call    z8c_con_putc
        call    z8c_con_crlf

        inc     b
        ld      a, b
        cp      2
        jr      c, set_output

        ld      e, Z8C_IOX_IODIRA
        ld      a, 0ffh                 ; return A0 to input mode
        call    z8c_iox_chan_wr
        halt

        include "z80ctrl.asm"

output_msg:     db "A0: ", 0
input_msg:      db ", A1: ", 0
