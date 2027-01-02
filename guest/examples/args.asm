; Count and number up to ten arguments after the program name.
        org     0fah
        db      Z8C_PRG_MAGIC, Z8C_PRG_BANKS
        dw      0100h, arg_count

        ld      sp, Z8C_STACK
        call    z8c_dma_require
        ld      a, (arg_count)
        ld      de, arg_buffer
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

        include "z80ctrl.asm"

args_label:     db "Args: ", 0
arg_separator:  db ": ", 0

; Scratch RAM immediately after the loaded program.
arg_count:      equ $
arg_buffer:     equ arg_count + 1
