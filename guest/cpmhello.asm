; CP/M .COM smoke test. Check the login vector, then print through BDOS.
        org     0100h

        ld      c, 24                   ; drive login vector in HL
        call    0005h
        ld      de, no_drive_msg
        bit     0, l                    ; A: should be available
        jr      z, print_msg
        ld      de, ready_msg
print_msg:
        ld      c, 9                    ; print a '$'-terminated string
        call    0005h
        jp      0000h                   ; warm boot returns to the monitor

ready_msg:      db "CP/M BDOS is ready.", 0dh, 0ah, '$'
no_drive_msg:   db "CP/M BDOS did not report drive A:.", 0dh, 0ah, '$'
