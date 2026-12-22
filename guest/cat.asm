; Print an SD card text file using native FatFs DMA.
        org     0fah
        db      Z8C_PRG_MAGIC, Z8C_PRG_BANKS
        dw      0100h, arg_count

        ld      sp, Z8C_STACK
        call    z8c_dma_require
        ld      a, (arg_count)
        ld      de, arg_buffer
        cp      2                       ; program name and one filename
        jr      nz, usage
        call    z8c_arg_next            ; skip the program name
        ex      de, hl
        ld      a, FA_READ
        call    z8c_fat_open
        jr      nz, fat_error
        ld      a, b
        ld      (handle), a
        ld      hl, buffer
        ld      de, 512
        call    z8c_fat_setup

; Read another chunk after every nonempty transfer, including a short one.
next_chunk:
        ld      a, (handle)
        call    z8c_fat_read_prepared            ; BC = bytes read
        jr      nz, read_error
        ld      a, b
        or      c
        jr      z, close_at_eof         ; zero bytes read marks EOF
        ld      hl, buffer
print_chunk:
        ld      a, (hl)
        cp      0ah
        jr      nz, print_byte
        ld      a, (last_byte)
        cp      0dh
        jr      z, print_lf
        ld      a, 0dh                  ; insert CR before a bare LF
        call    z8c_con_putc
print_lf:
        ld      a, 0ah
print_byte:
        ld      (last_byte), a          ; keep CRLF intact across reads
        call    z8c_con_putc            ; preserves BC and HL
        inc     hl
        dec     bc
        ld      a, b
        or      c
        jr      nz, print_chunk
        jr      next_chunk

close_at_eof:
        ld      a, (handle)
        call    z8c_fat_close
        jr      nz, fat_error
        halt

read_error:
        push    af                      ; keep the read error across close
        ld      a, (handle)
        call    z8c_fat_close
        pop     af
fat_error:
        call    z8c_fat_errstr
        ex      de, hl
        call    z8c_con_puts
        call    z8c_con_crlf
        halt

usage:
        ld      hl, usage_msg
        call    z8c_con_puts
        halt

        include "z80ctrl.asm"

usage_msg:      db "Usage: cat <text file>", 0dh, 0ah, 0
handle:         db 0
last_byte:      db 0

; Scratch RAM immediately after the loaded program.
arg_count:      equ $
arg_buffer:     equ arg_count + 1
buffer:         equ arg_count + Z8C_ARG_SIZE
