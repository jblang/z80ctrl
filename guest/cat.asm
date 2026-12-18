; Print an SD card text file using native FatFs DMA.
        org     0feh
        dw      0100h

        ld      sp, z8c_mb
        call    z8c_dma_require
        ld      hl, arg_buffer
        ld      de, 256
        call    z8c_sys_args
        jr      nz, usage
        ld      a, b
        cp      2                       ; program name and one filename
        jr      nz, usage
        call    z8c_arg_next            ; skip the program name
        ex      de, hl
        ld      a, FA_READ
        call    z8c_fat_open
        jr      nz, fat_error
        ld      a, b
        ld      (handle), a

; Read another chunk after every nonempty transfer, including a short one.
next_chunk:
        ld      a, (handle)
        ld      hl, buffer
        ld      de, 128
        call    z8c_fat_read            ; BC = bytes read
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
arg_buffer:     equ $
buffer:         equ arg_buffer + 256
