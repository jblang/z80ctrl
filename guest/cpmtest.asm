; Exercise the ZSDOS CALL 5 ABI from an ordinary CP/M program.
        org     0100h

        ; Only "cpmtest serial" uses redirected ports on the test card.
        ld      hl,005dh                ; Uppercase first argument in the default FCB
        ld      de,serial_arg
        ld      b,8
check_arg:
        ld      a,(de)
        cp      (hl)
        jr      nz,check_runtime
        inc     de
        inc     hl
        djnz    check_arg
        jp      serial_test

check_runtime:
        ld      c,48                    ; Get the ZSDOS version word in HL
        call    5
        ld      de,5311h                ; ZSDOS signature 53h, version 1.1
        or      a
        sbc     hl,de
        jr      nz,wrong_runtime
        ; On an unbanked ZSDOS system WBOOT minus 0DFDh points to CALL 5.
        ld      hl,(1)
        ld      de,0dfdh
        or      a
        sbc     hl,de
        ld      de,(6)
        or      a
        sbc     hl,de
        jr      nz,wrong_runtime
        ld      de,0080h                ; Use CP/M's page-zero record buffer
        ld      c,26
        call    5
        ld      c,47                    ; Read back the address installed by function 26
        call    5
        or      a
        sbc     hl,de
        jr      nz,wrong_runtime
        ld      de,test_fcb
        ld      c,36                    ; Compute the three-byte random record from the sequential FCB
        call    5
        ld      hl,(random_field)
        ld      de,1000h                ; extent 31, CR 128 = record 4096
        or      a
        sbc     hl,de
        jr      nz,wrong_runtime
        ld      a,(random_field+2)      ; The third byte must also have been overwritten
        or      a
        jr      nz,wrong_runtime
        call    check_clock
        jr      nz,wrong_runtime
        call    check_date_hooks
        jr      nz,wrong_runtime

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

wrong_runtime:
        ld      de,runtime_msg
        jr      print_msg

; A clock read succeeds with packed BCD or leaves the buffer unchanged.
check_clock:
        ld      de,clock_buffer
        ld      c,98
        call    5
        cp      0ffh
        jr      z,clock_missing
        cp      1
        ret     nz
        ld      a,(clock_buffer+5)
        cp      60h                     ; Seconds must fit in two BCD digits from 00h through 59h
        jr      nc,clock_bad
        and     0fh
        cp      0ah
        jr      nc,clock_bad
        jr      clock_reject
clock_missing:
        ld      hl,clock_buffer
        ld      b,6
clock_untouched:
        ld      a,(hl)
        cp      6dh                     ; A failed clock read must preserve all six sentinel bytes
        ret     nz
        inc     hl
        djnz    clock_untouched
clock_reject:
        ld      hl,clock_buffer+1
        ld      (hl),0                  ; month zero is invalid with any RTC
        ld      de,clock_buffer
        ld      c,99
        call    5
        cp      0ffh
        ret
clock_bad:
        or      1
        ret

; Verify the public GETSTV and PUTSTV offsets and preserve both vectors.
check_date_hooks:
        ld      hl,(6)
        ld      de,18h
        add     hl,de
        ld      c,102
        call    check_date_hook
        ret     nz
        ld      hl,(6)
        ld      de,1ah
        add     hl,de
        ld      c,103
; HL addresses a vector word and C selects the corresponding stamp function.
check_date_hook:
        push    hl
        ld      e,(hl)
        inc     hl
        ld      d,(hl)
        push    de                      ; Save the old handler so the next program sees the original vector
        ld      de,test_date_hook
        ld      (hl),d
        dec     hl
        ld      (hl),e
        ld      de,test_fcb
        call    5                       ; The public function must enter the replacement handler
        pop     de
        pop     hl
        ld      (hl),e
        inc     hl
        ld      (hl),d
        cp      1                       ; Check the hook result after restoring the vector
        ret
test_date_hook:
        ld      a,1
        ret

test_fcb:       ds 12
                db 31,0,80h             ; EX, S1, unmodified module zero
                ds 17
                db 128                  ; CR at the extent boundary
random_field:   db 0ffh,0ffh,0ffh
clock_buffer:   ds 6,6dh
runtime_msg:    db "ZSDOS runtime check failed.",0dh,0ah,'$'
ready_msg:      db "CP/M BDOS is ready.", 0dh, 0ah, '$'
no_drive_msg:   db "CP/M BDOS did not report drive A:.", 0dh, 0ah, '$'

; Exercise ZSDOS routing using only public CP/M calls and page zero.
; The host checks the resulting punch and list files.
serial_arg:     db "SERIAL  "
serial_test:
        call    reader_to_punch         ; Default reader and punch on ACIA1
        ld      e,0e4h                  ; CON0, RDR1, PUN2, LST3
        ld      c,8
        call    5
        call    reader_to_punch
        ld      e,'L'
        ld      c,5
        call    5
        ld      c,11                    ; Buffer the first byte on console 0
        call    5
        ld      e,0e5h                  ; Switch to console 1
        ld      c,8
        call    5
        call    console_to_punch        ; Next byte on ACIA1, not the buffered byte
        ld      a,0e4h
        ld      (3),a                   ; Switch back without BDOS
        call    console_to_punch        ; Recover the original byte
        ld      e,0e6h                  ; Direct console output on ACIA2
        ld      c,8
        call    5
        ld      e,'C'
        ld      c,6
        call    5
        jp      0

reader_to_punch:
        ld      c,3
        jr      read_and_punch
console_to_punch:
        ld      e,0ffh
        ld      c,6
read_and_punch:
        call    5
        ld      e,a
        ld      c,4
        jp      5
