; z80ctrl (https://github.com/jblang/z80ctrl)
; Copyright 2018-2026 J.B. Langston
;
; Permission is hereby granted, free of charge, to any person obtaining a
; copy of this software and associated documentation files (the "Software"),
; to deal in the Software without restriction, including without limitation
; the rights to use, copy, modify, merge, publish, distribute, sublicense,
; and/or sell copies of the Software, and to permit persons to whom the
; Software is furnished to do so, subject to the following conditions:
;
; The above copyright notice and this permission notice shall be included in
; all copies or substantial portions of the Software.
;
; THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
; IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
; FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
; AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
; LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
; FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
; DEALINGS IN THE SOFTWARE.

; @file z80ctrl.asm: Z80 assembly client library for FatFs, SIMH and byte I/O

; ============================================================================
; Control pair and serial ports
; ============================================================================
Z8C_CTRL_SEL:   equ     05h
Z8C_CTRL_DAT:   equ     Z8C_CTRL_SEL + 1
Z8C_STACK:      equ     0ff00h          ; guest stack top
Z8C_PRG_MAGIC:  equ     0a5h            ; six-byte PRG header magic
Z8C_PRG_BANKS:  equ     10h             ; first two 32 KiB RAM pages
Z8C_ARG_SIZE:   equ     257             ; count byte and 256 token bytes

Z8C_ACIA0_CTL:  equ     10h
Z8C_ACIA0_DAT:  equ     11h
Z8C_ACIA1_CTL:  equ     12h
Z8C_ACIA1_DAT:  equ     13h
Z8C_ACIA2_CTL:  equ     14h
Z8C_ACIA2_DAT:  equ     15h
Z8C_ACIA3_CTL:  equ     16h
Z8C_ACIA3_DAT:  equ     17h

; ============================================================================
; Native control commands
; ============================================================================
Z8C_CMD_SYSINFO: equ    01h
Z8C_CMD_GET_MS: equ     11h
Z8C_CMD_SET_MS: equ     12h
Z8C_CMD_UPTIME_MS: equ  13h
Z8C_CMD_SPI_XFER: equ   60h

; SIMH pseudo-device and hard disk controller
Z8C_SIMH_PORT:  equ     0feh
Z8C_HDSK_PORT:  equ     0fdh

Z8C_SIMH_CMD_PRINT_TIME:        equ     00h
Z8C_SIMH_CMD_START_TIMER:       equ     01h
Z8C_SIMH_CMD_STOP_TIMER:        equ     02h
Z8C_SIMH_CMD_REWIND:            equ     03h
Z8C_SIMH_CMD_ATTACH_READ:       equ     04h
Z8C_SIMH_CMD_DETACH_READ:       equ     05h
Z8C_SIMH_CMD_VERSION:           equ     06h
Z8C_SIMH_CMD_GET_ZSDOS:         equ     07h
Z8C_SIMH_CMD_SET_ZSDOS:         equ     08h
Z8C_SIMH_CMD_GET_CPM3:          equ     09h
Z8C_SIMH_CMD_SET_CPM3:          equ     0ah
Z8C_SIMH_CMD_RESET:             equ     0eh
Z8C_SIMH_CMD_SHOW_TIMER:        equ     0fh
Z8C_SIMH_CMD_ATTACH_WRITE:      equ     10h
Z8C_SIMH_CMD_DETACH_WRITE:      equ     11h
Z8C_SIMH_CMD_START_INT:         equ     15h
Z8C_SIMH_CMD_STOP_INT:          equ     16h
Z8C_SIMH_CMD_INT_INTERVAL:      equ     17h
Z8C_SIMH_CMD_RESET_STOPWATCH:   equ     19h
Z8C_SIMH_CMD_READ_STOPWATCH:    equ     1ah
Z8C_SIMH_CMD_IDLE:              equ     1bh
Z8C_SIMH_CMD_SEPARATOR:         equ     1ch
Z8C_SIMH_CMD_FIND:              equ     1dh
Z8C_SIMH_CMD_GET_SPEED:         equ     1fh
Z8C_SIMH_CMD_SET_SPEED:         equ     20h
Z8C_SIMH_CMD_REQUEST_INT:       equ     21h
Z8C_SIMH_CMD_SET_TAIL:          equ     22h
Z8C_HDSK_CMD_RESET:             equ     01h
Z8C_HDSK_CMD_READ:              equ     02h
Z8C_HDSK_CMD_WRITE:             equ     03h
Z8C_HDSK_CMD_PARAM:             equ     04h

Z8C_CMD_FOPEN:  equ     30h
Z8C_CMD_FCLOSE: equ     48h
Z8C_CMD_FCLOSE_ALL: equ 31h
Z8C_CMD_FBUFFER: equ    32h
Z8C_CMD_FLENGTH: equ    33h
Z8C_CMD_FREAD:  equ     40h
Z8C_CMD_FWRITE: equ     44h
Z8C_CMD_FSEEK:  equ     34h
Z8C_CMD_FTRUNC: equ     35h
Z8C_CMD_FSYNC:  equ     36h
Z8C_CMD_FSTAT:  equ     37h
Z8C_CMD_FOPENDIR: equ    38h
Z8C_CMD_FREADDIR: equ    4ch
Z8C_CMD_FCLOSDIR: equ    4eh
Z8C_CMD_FMKDIR: equ     3bh
Z8C_CMD_FUNLINK: equ     3ch
Z8C_CMD_FRENAME: equ     3dh
Z8C_CMD_FCHDIR: equ     3eh
Z8C_CMD_FGETCWD: equ     3fh
Z8C_CMD_FCHMOD: equ     39h
Z8C_CMD_FGETFREE: equ    3ah

Z8C_CMD_BDOS:   equ     50h             ; shared standalone and exported-drive service

; ============================================================================
; Status, feature, timer, ACIA, CP/NET, IOX, and FatFs constants
; ============================================================================
Z8C_ACIA_RDRF:  equ     01h
Z8C_ACIA_TDRE:  equ     02h
Z8C_ACIA_RESET: equ     03h

; FatFs file open flags (ff.h)
FA_READ:        equ     01h
FA_WRITE:       equ     02h
FA_OPEN_EXIST:  equ     00h
FA_CREATE_NEW:  equ     04h
FA_CREATE_ALW:  equ     08h
FA_OPEN_ALWAYS: equ     10h
FA_OPEN_APPEND: equ     30h

; FatFs directory attribute bits (ff.h)
AM_RDO:         equ     01h
AM_HID:         equ     02h
AM_SYS:         equ     04h
AM_DIR:         equ     10h
AM_ARC:         equ     20h

; FatFs result codes (ff.h)
FR_OK:          equ     00h
FR_DISK_ERR:    equ     01h
FR_INT_ERR:     equ     02h
FR_NOT_READY:   equ     03h
FR_NO_FILE:     equ     04h
FR_NO_PATH:     equ     05h
FR_INVALID_NAME: equ     06h
FR_DENIED:      equ     07h
FR_EXIST:       equ     08h
FR_INVALID_OBJ: equ     09h
FR_WRITE_PROT:  equ     0ah
FR_INVALID_DRV: equ     0bh
FR_NOT_ENABLED: equ     0ch
FR_NO_FS:       equ     0dh
FR_MKFS_ABORTED: equ     0eh
FR_TIMEOUT:     equ     0fh
FR_LOCKED:      equ     10h
FR_NO_CORE:     equ     11h
FR_TOO_MANY_OP: equ     12h
FR_INVALID_PARM: equ     13h
FR_MAX:         equ     13h

; ============================================================================
; Control pair identification and DATA helpers
; ============================================================================

; Check the revision-1 identification. Preserves BC, DE and HL.
z8c_probe:
z8c_dma_probe:
        ld      a, Z8C_CMD_SYSINFO
        out     (Z8C_CTRL_SEL), a
        in      a, (Z8C_CTRL_SEL)
        cp      53
        ret     nz
        in      a, (Z8C_CTRL_DAT)
        cp      5ah
        ret     nz
        in      a, (Z8C_CTRL_DAT)
        cp      38h
        ret     nz
        in      a, (Z8C_CTRL_DAT)
        cp      1
        ret

z8c_dma_require:
        call    z8c_probe
        ret     z
        ld      hl, z8c_dma_missing_msg
        call    z8c_con_puts
        call    z8c_con_crlf
        halt
z8c_dma_missing_msg:
        db      "z80ctrl control revision 1 required", 0

; Send a little-endian word in HL.
z8c_word_out:
        ld      a, l
        out     (Z8C_CTRL_DAT), a
        ld      a, h
        out     (Z8C_CTRL_DAT), a
        ret

; Read a little-endian word into HL.
z8c_word_in:
        in      a, (Z8C_CTRL_DAT)
        ld      l, a
        in      a, (Z8C_CTRL_DAT)
        ld      h, a
        ret

z8c_status:
        in      a, (Z8C_CTRL_DAT)
        or      a
        ret

; ============================================================================
; ACIA and z80ctrl primitives
; ============================================================================

; Return non-zero (A = bit 0) if ACIA0 RX byte is ready
z8c_con_stat:
        in      a, (Z8C_ACIA0_CTL)
        and     Z8C_ACIA_RDRF
        ret

; Read 1 byte from ACIA0 (blocking); returns byte in A
z8c_con_getc:
        call    z8c_con_stat
        jr      z, z8c_con_getc
        in      a, (Z8C_ACIA0_DAT)
        ret

; Write byte in A to ACIA0 (blocking); preserves AF, BC, DE, HL
z8c_con_putc:
        push    af
z8c_wait_tx:
        in      a, (Z8C_ACIA0_CTL)
        bit     1, a
        jr      z, z8c_wait_tx
        pop     af
        out     (Z8C_ACIA0_DAT), a
        ret

; Write NUL-terminated string at HL to ACIA0
z8c_con_puts:
        ld      a, (hl)
        or      a
        ret     z
        call    z8c_con_putc
        inc     hl
        jr      z8c_con_puts

; Write CR/LF to ACIA0; preserves AF, BC, DE, HL
z8c_con_crlf:
        push    af
        ld      a, 0dh
        call    z8c_con_putc
        ld      a, 0ah
        call    z8c_con_putc
        pop     af
        ret

; Read a z80ctrl register via the selector and data ports
;   IN: C = selector port (data port = C+1), A = register selector; OUT: A = value
z8c_ctrl_rd:
        out     (c), a                  ; Select a timer, UART or GPIO register
        inc     c
        in      a, (c)
        dec     c                       ; Restore C so the next register access uses the same port pair
        ret

; Write a z80ctrl register via the selector and data ports
;   IN: C = selector port (data port = C+1), E = register selector, A = value
z8c_ctrl_wr:
        out     (c), e
        inc     c
        out     (c), a
        dec     c
        ret

; Advance DE past the current NUL-terminated string. Preserves BC and HL.
z8c_arg_next:
        ex      de, hl
        xor     a
z8c_arg_scan:
        cp      (hl)
        inc     hl                      ; Step past the NUL on the last iteration
        jr      nz, z8c_arg_scan
        ex      de, hl
        ret

; ============================================================================
; SIMH pseudo-device
; ============================================================================
; Each wrapper completes its command, including all parameter and reply bytes.
; Commands without a status reply do not set success flags. Calls that use
; a guest address require the record or buffer in currently mapped RAM.

; Read the eight-byte SIMH003 version into HL (including NUL). Clobbers AF,
; BC and advances HL.
z8c_simh_version:
        ld      a, Z8C_SIMH_CMD_VERSION
        out     (Z8C_SIMH_PORT), a
        ld      bc, 0800h + Z8C_SIMH_PORT
        inir
        ret

; Return Z if the device identifies itself as SIMH003. Clobbers AF, BC, HL.
z8c_simh_probe:
        ld      a, Z8C_SIMH_CMD_VERSION
        out     (Z8C_SIMH_PORT), a
        ld      hl, z8c_simh_id
        ld      b, 8
z8c_simh_probe_byte:
        in      a, (Z8C_SIMH_PORT)
        cp      (hl)
        ret     nz
        inc     hl
        djnz    z8c_simh_probe_byte
        ret
z8c_simh_id:    db      "SIMH003", 0

; Print the current elapsed milliseconds on the monitor console.
z8c_simh_print_time:
        ld      a, Z8C_SIMH_CMD_PRINT_TIME
        jp      z8c_simh_command

; Push, pop and show elapsed timer stack entries.
z8c_simh_start_timer:
        ld      a, Z8C_SIMH_CMD_START_TIMER
        jp      z8c_simh_command
z8c_simh_stop_timer:
        ld      a, Z8C_SIMH_CMD_STOP_TIMER
        jp      z8c_simh_command
z8c_simh_show_timer:
        ld      a, Z8C_SIMH_CMD_SHOW_TIMER
        jp      z8c_simh_command

; Rewind/detach ACIA1 file routes. Attach uses the current command tail
; and returns A = status, Z on success.
z8c_simh_rewind:
        ld      a, Z8C_SIMH_CMD_REWIND
        jp      z8c_simh_command
z8c_simh_attach_read:
        ld      a, Z8C_SIMH_CMD_ATTACH_READ
        jp      z8c_simh_status
z8c_simh_detach_read:
        ld      a, Z8C_SIMH_CMD_DETACH_READ
        jp      z8c_simh_command
z8c_simh_attach_write:
        ld      a, Z8C_SIMH_CMD_ATTACH_WRITE
        jp      z8c_simh_status
z8c_simh_detach_write:
        ld      a, Z8C_SIMH_CMD_DETACH_WRITE
        jp      z8c_simh_command

; Read six BCD ZSDOS or five CP/M 3 clock bytes into HL.
; Clobbers AF, BC and advances HL. An unavailable clock returns zeros.
z8c_simh_get_zsdos_clock:
        ld      a, Z8C_SIMH_CMD_GET_ZSDOS
        ld      b, 6
        jr      z8c_simh_read_clock
z8c_simh_get_cpm3_clock:
        ld      a, Z8C_SIMH_CMD_GET_CPM3
        ld      b, 5
z8c_simh_read_clock:
        out     (Z8C_SIMH_PORT), a
        ld      c, Z8C_SIMH_PORT
        inir
        ret

; Set the board RTC from the clock record at HL. Preserves HL and BC.
; Both formats change the same clock. Read it back to verify the write.
z8c_simh_set_zsdos_clock:
        ld      a, Z8C_SIMH_CMD_SET_ZSDOS
        jp      z8c_simh_word_out
z8c_simh_set_cpm3_clock:
        ld      a, Z8C_SIMH_CMD_SET_CPM3
        jp      z8c_simh_word_out

; Reset parser, command tail, file search and timer stack.
z8c_simh_reset:
        ld      a, Z8C_SIMH_CMD_RESET
        jp      z8c_simh_command

; Start and stop periodic interrupt requests.
z8c_simh_start_int:
        ld      a, Z8C_SIMH_CMD_START_INT
        jp      z8c_simh_command
z8c_simh_stop_int:
        ld      a, Z8C_SIMH_CMD_STOP_INT
        jp      z8c_simh_command

; Set interrupt period in milliseconds in HL.
z8c_simh_int_interval:
        ld      a, Z8C_SIMH_CMD_INT_INTERVAL
        jp      z8c_simh_word_out

; Reset stopwatch or return elapsed milliseconds modulo 65536 in HL.
z8c_simh_reset_stopwatch:
        ld      a, Z8C_SIMH_CMD_RESET_STOPWATCH
        jp      z8c_simh_command
z8c_simh_read_stopwatch:
        ld      a, Z8C_SIMH_CMD_READ_STOPWATCH
        jp      z8c_simh_word_in

; Send the legacy idle command (no action on z80ctrl).
z8c_simh_idle:
        ld      a, Z8C_SIMH_CMD_IDLE
        jp      z8c_simh_command

; Return path separator in A.
z8c_simh_separator:
        ld      a, Z8C_SIMH_CMD_SEPARATOR
        out     (Z8C_SIMH_PORT), a
        in      a, (Z8C_SIMH_PORT)
        ret

; Read one NUL-terminated wildcard match into a 140-byte buffer at HL.
; Z on an empty reply (end of search), HL points past the terminator.
z8c_simh_find:
        ld      a, Z8C_SIMH_CMD_FIND
        out     (Z8C_SIMH_PORT), a
        in      a, (Z8C_SIMH_PORT)
        or      a
        push    af
z8c_simh_find_byte:
        ld      (hl), a
        inc     hl
        or      a
        jr      z, z8c_simh_find_end
        in      a, (Z8C_SIMH_PORT)
        jr      z8c_simh_find_byte
z8c_simh_find_end:
        pop     af
        ret

; Read or set CPU speed in kHz in HL. Zero requests maximum speed.
z8c_simh_get_speed:
        ld      a, Z8C_SIMH_CMD_GET_SPEED
        jp      z8c_simh_word_in
z8c_simh_set_speed:
        ld      a, Z8C_SIMH_CMD_SET_SPEED
        jp      z8c_simh_word_out

; Request interrupt, L = source number, H = acknowledge byte.
z8c_simh_request_int:
        ld      a, Z8C_SIMH_CMD_REQUEST_INT
        jp      z8c_simh_word_out

; Set command-tail address to HL (upper two address bytes are zero).
z8c_simh_set_tail:
        ld      a, Z8C_SIMH_CMD_SET_TAIL
        call    z8c_simh_word_out
        xor     a
        out     (Z8C_SIMH_PORT), a
        jp      z8c_simh_command

z8c_simh_status:
        out     (Z8C_SIMH_PORT), a
        in      a, (Z8C_SIMH_PORT)
        or      a
        ret
z8c_simh_word_in:
        out     (Z8C_SIMH_PORT), a
        in      a, (Z8C_SIMH_PORT)
        ld      l, a
        in      a, (Z8C_SIMH_PORT)
        ld      h, a
        ret
z8c_simh_word_out:
        out     (Z8C_SIMH_PORT), a
        ld      a, l
        out     (Z8C_SIMH_PORT), a
        ld      a, h
z8c_simh_command:
        out     (Z8C_SIMH_PORT), a
        ret

; ============================================================================
; SIMH hard disk controller
; ============================================================================
; Drain any incomplete parameter sequence, then reset the parser.
; Match the 32 reset bytes used by RomWBW. Preserves BC, DE and HL.
z8c_hdsk_reset:
        push    bc
        ld      b, 32
        ld      a, Z8C_HDSK_CMD_RESET
z8c_hdsk_reset_byte:
        out     (Z8C_HDSK_PORT), a
        djnz    z8c_hdsk_reset_byte
        pop     bc
        ret

; Read/write sector. A = HDSK unit (0-6), C = sector, DE = track,
; HL = mapped buffer. A = status, Z on success. Preserves BC, DE, HL.
z8c_hdsk_read:
        push    af
        ld      a, Z8C_HDSK_CMD_READ
        jr      z8c_hdsk_transfer
z8c_hdsk_write:
        push    af
        ld      a, Z8C_HDSK_CMD_WRITE
z8c_hdsk_transfer:
        out     (Z8C_HDSK_PORT), a
        pop     af
        out     (Z8C_HDSK_PORT), a
        ld      a, c
        out     (Z8C_HDSK_PORT), a
        ld      a, e
        out     (Z8C_HDSK_PORT), a
        ld      a, d
        out     (Z8C_HDSK_PORT), a
        ld      a, l
        out     (Z8C_HDSK_PORT), a
        ld      a, h
        out     (Z8C_HDSK_PORT), a
        in      a, (Z8C_HDSK_PORT)
        or      a
        ret

; Read the 19-byte AltairZ80 parameter record. A = unit, HL = buffer.
; Clobbers AF, BC and advances HL. Only supported on AltairZ80 media.
z8c_hdsk_params:
        push    af
        ld      a, Z8C_HDSK_CMD_PARAM
        out     (Z8C_HDSK_PORT), a
        pop     af
        out     (Z8C_HDSK_PORT), a
        ld      bc, 1300h + Z8C_HDSK_PORT
        inir
        ret

; ============================================================================
; Native FatFs DMA wrappers
; ============================================================================

; File transfer setup can be reused across calls and handles.
; HL = buffer, DE = length. Preserves BC, DE and HL.
z8c_fat_setup:
        call    z8c_fat_set_buffer
; DE = length. Preserves BC, DE and HL.
z8c_fat_set_length:
        ld      a, Z8C_CMD_FLENGTH
        out     (Z8C_CTRL_SEL), a
        ld      a, e
        out     (Z8C_CTRL_DAT), a
        ld      a, d
        out     (Z8C_CTRL_DAT), a
        ret

; HL = buffer. Preserves BC, DE and HL.
z8c_fat_set_buffer:
        ld      a, Z8C_CMD_FBUFFER
        out     (Z8C_CTRL_SEL), a
        jp      z8c_word_out

; A = handle, C = base opcode, BC returns actual count.
z8c_fat_rw:
        push    af
        call    z8c_fat_setup
        pop     af
z8c_fat_rw_prepared:
        cp      4
        jp      nc, z8c_fat_invalid
        add     a, c
        out     (Z8C_CTRL_SEL), a
        in      a, (Z8C_CTRL_DAT)
        or      a
        jr      nz, z8c_fat_partial
        ld      b, d
        ld      c, e
        ret
z8c_fat_partial:
        push    af
        call    z8c_word_in
        ld      b, h
        ld      c, l
        pop     af
        cp      0fdh
        jp      z, z8c_fat_success
        cp      0feh
        jp      z, z8c_fat_success
        or      a
        ret
z8c_fat_success:
        xor     a
        ret
z8c_fat_invalid:
        ld      bc, 0
        ld      a, FR_INVALID_OBJ
        or      a
        ret

; Open file (HL = path, A = mode; A = status, B = handle).
z8c_fat_open:
        push    af
        ld      a, Z8C_CMD_FOPEN
        out     (Z8C_CTRL_SEL), a
        call    z8c_word_out
        pop     af
        out     (Z8C_CTRL_DAT), a
        call    z8c_fat_handle
        ret

z8c_fat_handle:
        in      a, (Z8C_CTRL_DAT)
        cp      0ffh
        jr      nz, z8c_fat_check_error
        or      a
        ret
z8c_fat_check_error:
        bit     7, a
        jr      nz, z8c_fat_open_error
        ld      b, a
        xor     a
        ret
z8c_fat_open_error:
        and     7fh
        ret

z8c_fat_close:
        cp      0ffh
        jr      z, z8c_fat_close_all
        cp      4
        jp      nc, z8c_fat_invalid
        add     a, Z8C_CMD_FCLOSE
        jp      z8c_fat_cmd_status
z8c_fat_close_all:
        ld      a, Z8C_CMD_FCLOSE_ALL
z8c_fat_cmd_status:
        out     (Z8C_CTRL_SEL), a
        jp      z8c_status

z8c_fat_read:
        ld      c, Z8C_CMD_FREAD
        jr      z8c_fat_rw
z8c_fat_write:
        ld      c, Z8C_CMD_FWRITE
        jr      z8c_fat_rw
; Prepared transfers use the selected buffer and length. A = handle,
; DE = selected length. Status in A, BC = actual count. Preserves DE.
z8c_fat_read_prepared:
        ld      c, Z8C_CMD_FREAD
        jr      z8c_fat_rw_prepared
z8c_fat_write_prepared:
        ld      c, Z8C_CMD_FWRITE
        jr      z8c_fat_rw_prepared

; Seek A = handle, DE:HL = offset.
z8c_fat_seek:
        push    af
        ld      a, Z8C_CMD_FSEEK
        out     (Z8C_CTRL_SEL), a
        pop     af
        out     (Z8C_CTRL_DAT), a
        call    z8c_word_out
        ex      de, hl
        call    z8c_word_out
        jp      z8c_status

; Stat HL = path, DE = metadata destination.
z8c_fat_stat:
        ld      a, Z8C_CMD_FSTAT
        jr      z8c_fat_two_words

; Open directory HL = path, DE = metadata destination.
z8c_fat_opendir:
        ld      a, Z8C_CMD_FOPENDIR
        out     (Z8C_CTRL_SEL), a
        call    z8c_word_out
        ex      de, hl
        call    z8c_word_out
        jp      z8c_fat_handle

; Read next directory entry, A = directory handle.
; EOF returns success with empty record name.
z8c_fat_readdir:
        cp      2
        jp      nc, z8c_fat_invalid
        add     a, Z8C_CMD_FREADDIR
        call    z8c_fat_cmd_status
        cp      0fdh
        jp      z, z8c_fat_success
        or      a
        ret
z8c_fat_closdir:
        cp      2
        jp      nc, z8c_fat_invalid
        add     a, Z8C_CMD_FCLOSDIR
        jp      z8c_fat_cmd_status

z8c_fat_mkdir:
        ld      a, Z8C_CMD_FMKDIR
        jr      z8c_fat_path1
z8c_fat_unlink:
        ld      a, Z8C_CMD_FUNLINK
z8c_fat_path1:
        out     (Z8C_CTRL_SEL), a
        call    z8c_word_out
        jp      z8c_status
z8c_fat_rename:
        ld      a, Z8C_CMD_FRENAME
z8c_fat_two_words:
        out     (Z8C_CTRL_SEL), a
        call    z8c_word_out
        ex      de, hl
        call    z8c_word_out
        jp      z8c_status

; Get current directory, HL = buffer, E = capacity.
z8c_fat_getcwd:
        ld      a, Z8C_CMD_FGETCWD
        out     (Z8C_CTRL_SEL), a
        call    z8c_word_out
        ld      a, e
        out     (Z8C_CTRL_DAT), a
        jp      z8c_status

; Free KiB in DE:HL, sectors per cluster in BC.
z8c_fat_getfree:
        ld      a, Z8C_CMD_FGETFREE
        out     (Z8C_CTRL_SEL), a
        in      a, (Z8C_CTRL_DAT)
        push    af
        call    z8c_word_in
        push    hl
        call    z8c_word_in
        ex      de, hl
        call    z8c_word_in
        ld      b, h
        ld      c, l
        pop     hl
        pop     af
        or      a
        ret

; Look up error message for FR_* result code
;   IN: A = FR_* code; OUT: DE = pointer to NUL-terminated error text
z8c_fat_errstr:
        cp      FR_MAX + 1
        jr      c, z8c_error_lookup
        ld      a, FR_MAX + 1           ; Use the final message for an unknown FatFs result
z8c_error_lookup:
        ld      de, z8c_fr_text
        or      a
        ret     z
        ld      b, a
z8c_skip_error:
        call    z8c_arg_next
        djnz    z8c_skip_error
        ret

z8c_fr_text:
        db      "OK", 0
        db      "disk error", 0
        db      "internal error", 0
        db      "drive not ready", 0
        db      "file not found", 0
        db      "path not found", 0
        db      "invalid path name", 0
        db      "access denied", 0
        db      "file already exists", 0
        db      "invalid object", 0
        db      "write protected", 0
        db      "invalid drive number", 0
        db      "drive not mounted", 0
        db      "invalid filesystem", 0
        db      "mkfs aborted", 0
        db      "timeout", 0
        db      "file locked", 0
        db      "out of memory", 0
        db      "too many open files", 0
        db      "invalid parameter", 0
        db      "unknown error", 0
