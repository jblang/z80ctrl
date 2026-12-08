; Print a greeting and the first monitor argument, if supplied.
        org     0feh
        dw      0100h

        ld      sp, 0ffffh
        ld      hl, greeting
        call    z8c_con_puts

        ld      hl, args
        ld      de, 256
        call    z8c_sys_args            ; B = argc, DE points to argv[0]
        jr      nz, arg_error
        ld      a, b
        cp      2
        jr      c, done
        call    z8c_arg_next            ; skip the program name
        ex      de, hl
        call    z8c_con_puts
        call    z8c_con_crlf
done:
        halt

arg_error:
        ld      hl, arg_error_msg
        call    z8c_con_puts
        jr      done

        include "z80ctrl.asm"

greeting:       db "Hello from z80ctrl!", 0dh, 0ah, 0
arg_error_msg:  db "Could not read monitor arguments.", 0dh, 0ah, 0

; Scratch RAM immediately after the loaded program.
args:           equ $
