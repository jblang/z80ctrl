; Count and number up to ten arguments after the program name.
        org     0feh
        dw      0100h

        ld      sp, z8c_mb              ; Keep the stack below the shared DMA mailbox
        call    z8c_dma_require
        ld      hl, arg_buffer
        ld      de, 256
        call    z8c_sys_args            ; B = argc, DE points to argv[0]
        jr      nz, arg_error
        ld      a, b
        dec     a                       ; exclude the program name
        cp      11
        jr      c, count_ready
        ld      a, 10
count_ready:
        ld      b, a
        ld      hl, args_label
        call    z8c_con_puts
        ld      a, b
        cp      10
        jr      nz, print_count_digit   ; only ten needs a tens digit
        ld      a, '1'
        call    z8c_con_putc
        xor     a
print_count_digit:
        add     a, '0'
        call    z8c_con_putc
        call    z8c_con_crlf
        ld      a, b
        or      a
        jr      z, done
        ld      c, '0'                  ; start numbering at zero
        call    z8c_arg_next            ; skip the program name

; B counts the remaining strings, C holds the printable index and DE walks argv.
print_arg:
        ld      a, c
        call    z8c_con_putc
        ld      hl, arg_separator
        call    z8c_con_puts
        ld      h, d
        ld      l, e
        call    z8c_con_puts
        call    z8c_con_crlf
        inc     c
        djnz    next_arg

done:
        halt

next_arg:
        call    z8c_arg_next
        jr      print_arg

arg_error:
        ld      hl, arg_error_msg
        call    z8c_con_puts
        jr      done

        include "z80ctrl.asm"

args_label:     db "Args: ", 0
arg_separator:  db ": ", 0
arg_error_msg:  db "Could not read monitor arguments.", 0dh, 0ah, 0

; Scratch RAM immediately after the loaded program.
arg_buffer:     equ $
