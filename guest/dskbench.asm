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

; @file dskbench.asm: SIMH HDSK checks and timings.
; Requires a disposable writable 8 MiB image in slot I: (8 MiB + 128 KiB for
; RomWBW), 1 KiB raw image in slot J:, absent slot K:, read-only copy in
; slot L:, and a 254-track floppy in slot A:.
; An optional argument 0 selects AltairZ80, or 3 for RomWBW.
; The benchmark overwrites blocks 0..127 and the final block of unit 0 (I:).

        org     0fah
        db      Z8C_PRG_MAGIC, Z8C_PRG_BANKS
        dw      0100h, arg_count

        ld      sp, Z8C_STACK
        jp      main

        include "z80ctrl.asm"

HDSK:   equ     0fdh
SIMH:   equ     0feh
HDSK_CMD_RESET: equ 01h
HDSK_CMD_READ:  equ 02h
HDSK_CMD_WRITE: equ 03h
BUF:    equ     8000h
READBUF: equ    8200h

main:
        ld      hl, name_discovery
        call    begin_test
        call    z8c_dma_probe
        jp      nz, fail
        call    simh_probe
        jp      nz, fail
        call    load_mode
        ld      a, HDSK_CMD_READ       ; Reset must recover even mid-request
        out     (HDSK), a
        call    hdsk_reset
        call    pass

        ld      hl, name_small
        call    begin_test
        ld      a, 2
        ld      (command), a
        ld      b, 1
        ld      hl, 0
        ld      de, READBUF
        ; The 1 KiB image on J: always uses the default 512-byte geometry.
        ld      c, 1
        call    hdsk_request
        jp      nz, fail
        ld      c, 2
        call    hdsk_bad
        call    pass

        ld      hl, name_dpb
        call    begin_test
        xor     a
        call    check_dpb
        ld      a, 3
        call    check_dpb
        ld      a, (hdsk_mode)
        cp      3
        jr      z, dpb_done
        ld      a, 2
        call    check_dpb
dpb_done:
        call    pass

        ; Seed one block and read it back through HDSK.
        ld      hl, name_cross_read
        call    begin_test
        ld      a, 35h
        call    fill_block
        ld      hl, 0
        ld      de, BUF
        call    hdsk_write_group
        ld      a, 2
        ld      (command), a
        ld      hl, 0
        ld      de, READBUF
        call    hdsk_group
        call    compare_block
        call    pass

        ; Change a byte in the final physical sector of block zero.
        ld      hl, name_cross_write
        call    begin_test
        ld      hl, BUF + 512
        ld      de, (hdsk_size)
        or      a
        sbc     hl, de
        ld      a, (hl)
        cpl
        ld      (hl), a
        ex      de, hl
        ld      a, 3
        ld      (command), a
        ld      hl, 0
        ld      a, (hdsk_group_count)
        dec     a
        ld      c, a
        ld      b, 0
        call    hdsk_request
        jp      nz, fail
        ld      hl, 0
        ld      de, READBUF
        call    hdsk_read_group
        call    compare_block
        call    pass

        ld      hl, name_last
        call    begin_test
        ld      a, 91h
        call    fill_block
        ld      hl, (hdsk_last_lba)
        ld      de, BUF
        call    hdsk_write_group
        ld      a, 2
        ld      (command), a
        ld      hl, (hdsk_last_lba)
        ld      de, READBUF
        call    hdsk_group
        call    compare_block
        ; Write the final legal HDSK record and read it back.
        ld      a, (BUF + 384)
        cpl
        ld      (BUF + 384), a
        ld      a, 3
        ld      (command), a
        ld      hl, BUF + 512
        ld      de, (hdsk_size)
        or      a
        sbc     hl, de
        ex      de, hl
        ld      hl, (hdsk_tracks)
        dec     hl
        ld      a, (hdsk_spt)
        dec     a
        ld      c, a
        ld      b, 0
        call    hdsk_request
        jp      nz, fail
        ld      hl, (hdsk_last_lba)
        ld      de, READBUF
        call    hdsk_read_group
        call    compare_block
        call    pass

        ld      hl, name_hdsk_errors
        call    begin_test
        ld      a, 2
        ld      (command), a
        ld      hl, 0
        ld      c, 0
        ld      de, READBUF
        ld      b, 4
        call    hdsk_bad
        ld      b, 2
        call    hdsk_bad
        ld      b, 0
        ld      a, (hdsk_spt)
        or      a
        jr      z, hdsk_read_bad_track
        ld      c, a
        call    hdsk_bad
hdsk_read_bad_track:
        ld      c, 0
        ld      hl, (hdsk_tracks)
        call    hdsk_bad
        ld      hl, 0
        ld      de, (hdsk_bad_addr)
        call    hdsk_bad
        ld      de, READBUF
        ld      b, 3
        call    hdsk_request
        jp      nz, fail
        ld      a, (READBUF)
        cpl
        ld      (READBUF), a
        ld      a, 3
        ld      (command), a
        ld      b, 3
        call    hdsk_bad
        ld      b, 4
        call    hdsk_bad
        ld      b, 2
        call    hdsk_bad
        ld      b, 0
        ld      a, (hdsk_spt)
        or      a
        jr      z, hdsk_write_bad_track
        ld      c, a
        call    hdsk_bad
hdsk_write_bad_track:
        ld      c, 0
        ld      hl, (hdsk_tracks)
        call    hdsk_bad
        ld      hl, 0
        ld      de, (hdsk_bad_addr)
        call    hdsk_bad
        call    pass

        ld      hl, name_reset
        call    begin_test
        ld      a, (hdsk_mode)
        cp      3
        jr      z, reset_transfer
        ld      a, 4
        out     (HDSK), a
        xor     a
        out     (HDSK), a
        in      a, (HDSK)            ; Consume only the first DPB byte
        cp      32
        jp      nz, fail
        ld      a, 1
        out     (HDSK), a            ; Abandon remaining DPB
        in      a, (HDSK)
        cp      1
        jp      nz, fail
reset_transfer:
        ld      a, 2
        out     (HDSK), a
        xor     a
        out     (HDSK), a            ; Partial transfer command
        in      a, (HDSK)            ; Premature status cancels parameters
        cp      1
        jp      nz, fail
        ld      a, 1
        out     (HDSK), a

        ; Save the current block, stage a different record, and reset
        ; before reading status. The old data must remain on the disk.
        ld      hl, 0
        ld      de, BUF
        call    hdsk_read_group
        ld      a, (BUF)
        cpl
        ld      (READBUF), a
        ld      a, 3
        ld      (command), a
        ld      hl, 0
        ld      bc, 0
        ld      de, READBUF
        call    hdsk_stage
        ld      a, 1
        out     (HDSK), a
        in      a, (HDSK)
        cp      1
        jp      nz, fail
        ld      hl, 0
        ld      de, READBUF
        call    hdsk_read_group
        call    compare_block
        call    pass

        ld      hl, checks_done
        call    z8c_con_puts
        jp      benchmark

; A = status, Z succeeds. Test name saved for immediate failure reporting.
begin_test:
        ld      (test_name), hl
        ret

pass:
        ld      hl, pass_msg
        call    z8c_con_puts
        ld      hl, (test_name)
        call    z8c_con_puts
        jp      z8c_con_crlf

fail:
        ld      hl, fail_msg
        call    z8c_con_puts
        ld      hl, (test_name)
        call    z8c_con_puts
        call    z8c_con_crlf
        halt

; Select expected HDSK geometry from the optional mode argument.
load_mode:
        ld      a, (arg_count)
        ld      de, argbuf
        cp      1
        ret     z                   ; AltairZ80 defaults
        cp      2
        jp      nz, fail
        call    z8c_arg_next
        ld      a, (de)
        sub     '0'
        or      a
        jr      z, mode_valid
        cp      3
        jp      nz, fail
mode_valid:
        ld      c, a
        inc     de
        ld      a, (de)
        or      a
        jp      nz, fail
        ld      a, c
        or      a
        ret     z
        ld      hl, romwbw_geometry
        ld      de, hdsk_group_count
        ld      bc, 11
        ldir
        ret

; A = HDSK unit. AltairZ80 returns the fixed DPB and sector size.
check_dpb:
        ld      c, a
        ld      a, 4
        out     (HDSK), a
        ld      a, c
        out     (HDSK), a
        ld      a, (hdsk_mode)
        cp      3
        jr      nz, dpb_read
        in      a, (HDSK)            ; RomWBW does not supply a CP/M DPB
        cp      1
        jp      nz, fail
        ret
dpb_read:
        ld      hl, dpb
        ld      b, 19
        call    check_dpb_bytes
        in      a, (HDSK)
        cp      1
        jp      nz, fail
        ret
check_dpb_bytes:
dpb_byte:
        in      a, (HDSK)
        cp      (hl)
        jp      nz, fail
        inc     hl
        djnz    dpb_byte
        ret

hdsk_write_group:
        ld      a, 3
        jr      hdsk_set_group_command
hdsk_read_group:
        ld      a, 2
hdsk_set_group_command:
        ld      (command), a
        jp      hdsk_group

; B = unit, C = sector, HL = track, DE = buffer. Preserves BC/DE/HL.
hdsk_stage:
        ld      a, (command)
        out     (HDSK), a
        ld      a, b
        out     (HDSK), a
        ld      a, c
        out     (HDSK), a
        ld      a, l
        out     (HDSK), a
        ld      a, h
        out     (HDSK), a
        ld      a, e
        out     (HDSK), a
        ld      a, d
        out     (HDSK), a
        ret

hdsk_request:
        ex      de, hl
        ld      a, (command)
        cp      2
        ld      a, b
        jr      nz, hdsk_submit_write
        call    hdsk_read
        jr      hdsk_submit_done
hdsk_submit_write:
        call    hdsk_write
hdsk_submit_done:
        ex      de, hl
        ret

simh_probe:
        ld      a, 06h
        out     (SIMH), a
        ld      hl, simh_id
        ld      b, 8
simh_probe_byte:
        in      a, (SIMH)
        cp      (hl)
        ret     nz
        inc     hl
        djnz    simh_probe_byte
        ret
simh_id: db     "SIMH003", 0

hdsk_reset:
        push    bc
        ld      b, 32
        ld      a, HDSK_CMD_RESET
hdsk_reset_byte:
        out     (HDSK), a
        djnz    hdsk_reset_byte
        pop     bc
        ret

hdsk_read:
        push    af
        ld      a, HDSK_CMD_READ
        jr      hdsk_transfer
hdsk_write:
        push    af
        ld      a, HDSK_CMD_WRITE
hdsk_transfer:
        out     (HDSK), a
        pop     af
        out     (HDSK), a
        ld      a, c
        out     (HDSK), a
        ld      a, e
        out     (HDSK), a
        ld      a, d
        out     (HDSK), a
        ld      a, l
        out     (HDSK), a
        ld      a, h
        out     (HDSK), a
        in      a, (HDSK)
        or      a
        ret

hdsk_bad:
        call    hdsk_request
        cp      1
        jp      nz, fail
        ret

; Transfer one 512-byte block HL to/from DE using the configured sector size.
hdsk_group:
        ld      a, (hdsk_mode)
        cp      3
        jr      nz, group_altair
        ld      c, l                ; RomWBW: 256 sectors per track
        ld      l, h
        ld      h, 0
        ld      b, 0
        call    hdsk_request
        jp      nz, fail
        ret
group_altair:
        ld      a, l
        and     7
        add     a, a
        add     a, a
        ld      c, a
        srl     h
        rr      l
        srl     h
        rr      l
        srl     h
        rr      l
        ld      b, 0
        call    hdsk_request
        jp      nz, fail
        ld      a, (hdsk_group_count)
        dec     a
        ret     z
        ld      b, a
next_record:
        push    bc
        inc     c
        push    hl
        ld      hl, (hdsk_size)
        add     hl, de
        ex      de, hl
        pop     hl
        ld      b, 0
        call    hdsk_request
        jp      nz, fail
        pop     bc
        inc     c
        djnz    next_record
        ret

; Seed each of four records differently and vary every byte within it.
fill_block:
        ld      hl, BUF
        ld      bc, 512
        ld      d, a
fill_byte:
        ld      a, l
        xor     d
        xor     h
        ld      (hl), a
        inc     hl
        dec     bc
        ld      a, b
        or      c
        jr      nz, fill_byte
        ret

compare_block:
        ld      hl, BUF
        ld      de, READBUF
        ld      bc, 512
compare_byte:
        ld      a, (de)
        cp      (hl)
        jp      nz, fail
        inc     hl
        inc     de
        dec     bc
        ld      a, b
        or      c
        jr      nz, compare_byte
        ret

; Mark the first byte of each 128-byte record with the block number in A.
; Preserve A, HL and DE for the transfer.
tag_block:
        ld      (BUF), a
        ld      (BUF + 128), a
        ld      (BUF + 256), a
        ld      (BUF + 384), a
        ret

; FFh cannot match a block number. Preserve no registers.
clear_readbuf:
        ld      hl, READBUF
        ld      de, READBUF + 1
        ld      bc, 511
        ld      (hl), 0ffh
        ldir
        ret

; Benchmark every 512-byte block in a 64 KiB extent. Random rows visit
; the same blocks with a stride of 73 modulo 128, giving a permutation.
benchmark:
        ld      hl, bench_rows
        ld      (row_ptr), hl
next_row:
        ld      hl, (row_ptr)
        ld      e, (hl)
        inc     hl
        ld      d, (hl)
        inc     hl
        ld      a, d
        or      e
        jp      z, bench_done
        ld      (test_name), de
        ld      a, (hl)
        inc     hl
        ld      (command), a
        ld      a, (hl)
        inc     hl
        ld      (stride), a
        ld      a, (hl)
        inc     hl
        ld      (row_ptr), hl
        call    fill_block

        ld      hl, (test_name)
        call    z8c_con_puts
        call    z8c_con_crlf
        call    clear_readbuf

        ld      hl, bench_start
        call    read_uptime_ms
        call    run_extent
        ld      hl, bench_end
        call    read_uptime_ms
        call    print_elapsed
        call    verify_extent
        jr      next_row

read_uptime_ms:
        ld      a, Z8C_CMD_UPTIME_MS
        out     (Z8C_CTRL_SEL), a
        ld      bc, 0400h + Z8C_CTRL_DAT
        inir
        ret

print_elapsed:
        ld      de, (bench_start)
        ld      hl, (bench_end)
        or      a
        sbc     hl, de
        push    hl
        ld      de, (bench_start + 2)
        ld      hl, (bench_end + 2)
        sbc     hl, de
        ex      de, hl                  ; DE:HL = elapsed milliseconds
        pop     hl
        push    hl
        push    de
        ld      hl, elapsed_msg
        call    z8c_con_puts
        pop     de
        pop     hl
        call    print_u32
        ld      a, '.'
        call    z8c_con_putc
        jp      z8c_con_crlf

; Print unsigned 32-bit value in DE:HL in decimal.
print_u32:
        ld      ix, u32_buf
        ld      b, 0
u32_div_loop:
        call    div_u32_10
        add     a, '0'
        ld      (ix+0), a
        inc     ix
        inc     b
        ld      a, h
        or      l
        or      d
        or      e
        jr      nz, u32_div_loop
u32_emit:
        dec     ix
        ld      a, (ix+0)
        call    z8c_con_putc
        djnz    u32_emit
        ret

; Divide DE:HL by 10. Returns quotient in DE:HL, remainder in A.
div_u32_10:
        push    bc
        ld      c, 32
        xor     a
div10_bit:
        add     hl, hl
        rl      e
        rl      d
        rla
        cp      10
        jr      c, div10_skip
        sub     10
        inc     l
div10_skip:
        dec     c
        jr      nz, div10_bit
        pop     bc
        ret

bench_done:
        ld      hl, bench_complete
        call    z8c_con_puts
        halt

; Run the timed pass, with all transfer statuses checked before returning.
run_extent:
        xor     a
        ld      (group_id), a
        ld      a, 128
        ld      (groups_left), a
timed_group:
        ld      a, (group_id)
        ld      l, a
        ld      h, 0
        ld      a, (command)
        cp      3
        jr      nz, timed_read
        ld      a, l
        call    tag_block
        ld      de, BUF
        jr      timed_buffer_ready
timed_read:
        ld      de, READBUF
timed_buffer_ready:
        call    hdsk_group
check_group:
        ; Consecutive groups always differ, so a skipped record retains
        ; either FFh or the preceding group's tag.
        ld      a, (command)
        cp      3
        jr      z, advance_group
        ld      a, (group_id)
        ld      hl, READBUF
        ld      de, 128
        ld      b, 4
check_tag:
        cp      (hl)
        jp      nz, fail
        add     hl, de
        djnz    check_tag
advance_group:
        ld      a, (stride)
        ld      hl, group_id
        add     a, (hl)
        and     127
        ld      (hl), a
        ld      hl, groups_left
        dec     (hl)
        jr      nz, timed_group
        ret

; Verify writes and repeat reads through HDSK
; with a fresh buffer and compare all 512 bytes outside the timed pass.
verify_extent:
        xor     a
        ld      (verify_id), a
verify_group:
        call    clear_readbuf
        ld      a, (verify_id)
        call    tag_block
        ld      l, a
        ld      h, 0
        ld      de, READBUF
        ld      a, (command)
        push    af
        call    hdsk_read_group
        pop     af
        ld      (command), a
verify_data:
        call    compare_block
        ld      hl, verify_id
        inc     (hl)
        ld      a, (hl)
        cp      128
        jr      nz, verify_group
        ret

; Row descriptor: name, command, stride, seed.
bench_rows:
        dw      row_hdsk_sw
        db      3, 1, 22h
        dw      row_hdsk_sr
        db      2, 1, 22h
        dw      row_hdsk_rw
        db      3, 73, 44h
        dw      row_hdsk_rr
        db      2, 73, 44h
        dw      0

dpb:    db      32, 0, 5, 31, 1, 0f9h, 7, 0ffh, 3, 0ffh
        db      0, 0, 0, 6, 0, 0, 0, 128, 0
; Group count, sectors/track, mode, sector size, invalid DMA address, tracks, last LBA.
romwbw_geometry:
        db      1, 0, 3             ; 256 sectors per track, encoded as zero
        dw      512, 0fe01h, 65, 40ffh
hdsk_group_count: db 4
hdsk_spt:       db 32
hdsk_mode:      db 0
hdsk_size:      dw 128
hdsk_bad_addr:  dw 0ff81h
hdsk_tracks:    dw 2048
hdsk_last_lba:  dw 3fffh
test_name:      dw 0
row_ptr:        dw 0
command:        db 0
stride:         db 0
group_id:       db 0
groups_left:    db 0
verify_id:      db 0

pass_msg:       db "PASS: ", 0
fail_msg:       db "FAIL: ", 0
checks_done:    db "RAW CHECKS PASS", 13, 10, 0
bench_complete: db "RAW BENCH PASS", 13, 10, 0
name_discovery: db "DMA and SIMH discovery", 0
name_small:     db "small raw image and bounds", 0
name_dpb:       db "HDSK parameter reply", 0
name_cross_read: db "HDSK write/read", 0
name_cross_write: db "HDSK write/read/neighbors", 0
name_last:      db "last block", 0
name_hdsk_errors: db "HDSK ranges/media/read-only", 0
name_reset:     db "HDSK partial/reset/pending cancellation", 0
row_hdsk_sw:    db "BENCH hdsk-seq-write 65536", 0
row_hdsk_sr:    db "BENCH hdsk-seq-read 65536", 0
row_hdsk_rw:    db "BENCH hdsk-random-write 65536", 0
row_hdsk_rr:    db "BENCH hdsk-random-read 65536", 0

elapsed_msg:    db "Elapsed time in milliseconds = ", 0
bench_start:    ds 4
bench_end:      ds 4
u32_buf:        ds 10

; Scratch RAM immediately after the loaded program.
arg_count:      equ $
argbuf:         equ arg_count + 1
