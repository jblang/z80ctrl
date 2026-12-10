        org     0ffeh
        dw      1000h                   ; monitor load and entry address

        ld      sp, 0ffffh
        ld      hl, greeting
        call    z8c_con_puts
        halt

        include "z80ctrl.asm"

greeting: db    "Hello from my program!", 0dh, 0ah, 0
