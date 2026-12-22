; The monitor reads the six-byte header before starting the program.
        org     0ffah
        db      Z8C_PRG_MAGIC, Z8C_PRG_BANKS
        dw      1000h, 0

        ld      sp, 0ffffh
        ld      hl, greeting
        call    z8c_con_puts
        halt                            ; Return control to the monitor

        include "z80ctrl.asm"

greeting: db    "Hello from my program!", 0dh, 0ah, 0
