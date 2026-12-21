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

; @file rawdiskbench.asm: Direct block DMA and SIMH HDSK checks and timings.
; Requires a disposable writable 8 MiB image in slot 1, read-only copy in
; slot 7, a 254-track floppy in slot 3, 1 KiB raw image in slot 4,
; absent slot 6, and auto slot 0.
; An optional argument 0 selects AltairZ80, or 3 for RomWBW.
; The benchmark overwrites blocks 0..127 and the final block of slot 1.

        org     0feh
        dw      0100h

        ld      sp, z8c_mb
        jp      main

        include "z80ctrl.asm"

HDSK:   equ     0fdh
SIMH:   equ     0feh
BUF:    equ     8000h
READBUF: equ    8200h

main:
        ld      hl, name_discovery
        call    begin_test
        call    z8c_dma_probe
        jp      nz, fail
        call    z8c_sys_info
        jp      nz, fail
        ld      a, (z8c_mb + 1)
        and     Z8C_FEAT_SIMH_FLOPPY
        jp      z, fail
        call    load_mode
        call    z8c_disk_init
        jp      nz, fail
        ld      a, b
        and     0dbh
        cp      093h
        jp      nz, fail
        call    pass

        ld      hl, name_metadata
        call    begin_test
        ld      a, 1
        call    z8c_disk_info
        jp      nz, fail
        call    check_geometry
        ld      a, (z8c_mb + 11)
        or      a
        jp      nz, fail
        ld      a, 7
        call    z8c_disk_info
        jp      nz, fail
        call    check_geometry
        ld      a, (z8c_mb + 11)
        cp      Z8C_DISK_RO
        jp      nz, fail
        ld      a, 0
        call    z8c_disk_info
        jp      nz, fail
        ld      a, (z8c_mb + 11)
        and     Z8C_DISK_AUTO
        jp      z, fail
        ld      a, 3
        call    z8c_floppy_info
        jp      nz, fail
        ld      hl, (z8c_mb + 4)
        ld      de, 0fdc0h
        or      a
        sbc     hl, de
        jp      nz, fail
        ld      hl, (z8c_mb + 6)
        ld      de, 10h
        or      a
        sbc     hl, de
        jp      nz, fail
        ld      a, 1
        call    z8c_floppy_info
        cp      Z8C_ST_NOMEDIA
        jp      nz, fail
        ld      a, 6
        call    z8c_floppy_info
        cp      Z8C_ST_NOMEDIA
        jp      nz, fail
        ld      a, 8
        call    check_no_info
        ld      a, 6
        call    check_no_info
        ld      a, 3
        call    check_no_info
        call    pass

        ; Check a two-block image and reject requests beyond its length.
        ; AltairZ80 HDSK requires an 8 MiB image.
        ld      hl, name_small
        call    begin_test
        ld      a, 4
        call    z8c_disk_info
        jp      nz, fail
        ld      hl, (z8c_mb + 4)
        ld      de, 2
        or      a
        sbc     hl, de
        jp      nz, fail
        ld      hl, (z8c_mb + 6)
        ld      a, h
        or      l
        jp      nz, fail
        ld      hl, 1
        ld      de, READBUF
        call    dma_setup
        ld      a, 4
        ld      (z8c_mb), a
        call    z8c_disk_read
        jp      nz, fail
        ld      hl, READBUF
        ld      bc, 512
small_data:
        ld      a, (hl)
        or      a
        jp      nz, fail
        inc     hl
        dec     bc
        ld      a, b
        or      c
        jr      nz, small_data
        ld      hl, 2
        ld      (z8c_mb + 4), hl
        call    z8c_disk_read
        cp      Z8C_ST_RANGE
        jp      nz, fail
        ld      a, 2
        ld      (command), a
        ld      b, 3
        ld      hl, 0
        ld      de, READBUF
        ; The 1 KiB image always uses the default RomWBW geometry.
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
        ld      a, 6
        call    check_dpb
        ld      a, (hdsk_mode)
        cp      3
        jr      z, dpb_done
        ld      a, 5
        call    check_dpb
dpb_done:
        call    pass

        ; Seed one block by DMA, then read it via HDSK.
        ld      hl, name_cross_read
        call    begin_test
        ld      a, 35h
        call    fill_block
        ld      hl, 0
        ld      de, BUF
        call    dma_setup
        call    z8c_disk_write
        jp      nz, fail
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
        call    dma_setup
        call    z8c_disk_read
        jp      nz, fail
        call    compare_block
        call    pass

        ld      hl, name_last
        call    begin_test
        ld      a, 91h
        call    fill_block
        ld      hl, 3fffh
        ld      de, BUF
        call    dma_setup
        call    z8c_disk_write
        jp      nz, fail
        ld      hl, 3fffh
        ld      de, READBUF
        call    dma_setup
        ld      a, 80h
        ld      (z8c_mb + 7), a
        call    z8c_disk_read
        jp      nz, fail
        call    compare_block
        ld      a, 2
        ld      (command), a
        ld      hl, 3fffh
        ld      de, READBUF
        call    hdsk_group
        call    compare_block
        ; Write the final legal HDSK record and read it back through DMA.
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
        ld      hl, 3fffh
        ld      de, READBUF
        call    dma_setup
        call    z8c_disk_read
        jp      nz, fail
        call    compare_block
        call    pass

        ld      hl, name_dma_errors
        call    begin_test
        ld      hl, 4000h
        ld      de, READBUF
        call    dma_setup
        call    z8c_disk_read
        cp      Z8C_ST_RANGE
        jp      nz, fail
        call    z8c_disk_write
        cp      Z8C_ST_RANGE
        jp      nz, fail
        ld      hl, 0
        ld      de, z8c_mb - 1
        call    dma_setup
        call    z8c_disk_read
        cp      Z8C_ST_RANGE
        jp      nz, fail
        call    z8c_disk_write
        cp      Z8C_ST_RANGE
        jp      nz, fail
        ld      hl, 0
        ld      de, 0ff00h
        call    dma_setup
        call    z8c_disk_read
        cp      Z8C_ST_RANGE
        jp      nz, fail
        ld      hl, 0
        ld      de, READBUF
        call    dma_setup
        ld      a, 8
        call    dma_no_media
        ld      a, 6
        call    dma_no_media
        ld      a, 3
        call    dma_no_media
        ld      a, 7
        ld      (z8c_mb), a
        call    z8c_disk_read
        jp      nz, fail
        ld      a, (READBUF)
        cpl
        ld      (READBUF), a
        call    z8c_disk_write
        cp      Z8C_ST_RO
        jp      nz, fail
        call    pass

        ld      hl, name_hdsk_errors
        call    begin_test
        ld      a, 2
        ld      (command), a
        ld      hl, 0
        ld      c, 0
        ld      de, READBUF
        ld      b, 7
        call    hdsk_bad
        ld      b, 5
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
        ld      b, 6
        call    hdsk_request
        jp      nz, fail
        ld      a, (READBUF)
        cpl
        ld      (READBUF), a
        ld      a, 3
        ld      (command), a
        ld      b, 6
        call    hdsk_bad
        ld      b, 7
        call    hdsk_bad
        ld      b, 5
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
        call    dma_setup
        call    z8c_disk_read
        jp      nz, fail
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
        call    dma_setup
        call    z8c_disk_read
        jp      nz, fail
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

; Check geometry for exact 8 MiB hard disk, 16384 blocks and 16 sectors/track.
check_geometry:
        ld      hl, (z8c_mb + 4)
        ld      de, 4000h
        or      a
        sbc     hl, de
        jp      nz, fail
        ld      hl, (z8c_mb + 6)
        ld      a, h
        or      l
        jp      nz, fail
        ld      a, (z8c_mb + 8)
        cp      4
        jp      nz, fail
        ld      a, (z8c_mb + 9)
        or      a
        jp      nz, fail
        ld      a, (z8c_mb + 10)
        cp      16
        jp      nz, fail
        ret

; Check that querying an unavailable block unit clears all geometry fields.
check_no_info:
        call    z8c_disk_info
        cp      Z8C_ST_NOMEDIA
        jp      nz, fail
        ld      hl, z8c_mb + 4
        ld      b, 8
clear_info:
        ld      a, (hl)
        or      a
        jp      nz, fail
        inc     hl
        djnz    clear_info
        ret

; Select expected HDSK geometry from the optional mode argument.
load_mode:
        ld      hl, READBUF
        ld      de, 512
        call    z8c_sys_args
        jp      nz, fail
        ld      a, b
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
        ld      bc, 9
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

; Prepare block DMA for slot 1; HL = LBA, DE = buffer.
dma_setup:
        ld      (z8c_mb + 4), hl
        ld      (z8c_mb + 2), de
        ld      hl, 0
        ld      (z8c_mb + 6), hl
        ld      a, 1
        ld      (z8c_mb), a
        ret

; A = unit expected to reject read and write as no media.
dma_no_media:
        ld      (z8c_mb), a
        call    z8c_disk_read
        cp      Z8C_ST_NOMEDIA
        jp      nz, fail
        call    z8c_disk_write
        cp      Z8C_ST_NOMEDIA
        jp      nz, fail
        ret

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
        call    hdsk_stage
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
        jr      z, bench_done
        ld      (test_name), de
        ld      a, (hl)
        inc     hl
        ld      (method), a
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

        ld      a, 1
        out     (SIMH), a
        call    run_extent
        ld      a, 2
        out     (SIMH), a
        call    verify_extent
        jr      next_row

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
        ld      a, (method)
        or      a
        jr      nz, timed_hdsk
        call    dma_setup
        ld      a, (command)
        call    z8c_disk_exec
        jp      nz, fail
        jr      check_group
timed_hdsk:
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

; Verify writes via DMA. Repeat reads through the interface under test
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
        cp      3
        jr      z, verify_dma
        ld      a, (method)
        or      a
        jr      z, verify_dma
        call    hdsk_group
        jr      verify_data
verify_dma:
        call    dma_setup
        call    z8c_disk_read
        jp      nz, fail
verify_data:
        call    compare_block
        ld      hl, verify_id
        inc     (hl)
        ld      a, (hl)
        cp      128
        jr      nz, verify_group
        ret

; Row descriptor: name, interface (0 DMA / 1 HDSK), command, stride, seed.
bench_rows:
        dw      row_dma_sw
        db      0, 3, 1, 11h
        dw      row_dma_sr
        db      0, 2, 1, 11h
        dw      row_hdsk_sw
        db      1, 3, 1, 22h
        dw      row_hdsk_sr
        db      1, 2, 1, 22h
        dw      row_dma_rw
        db      0, 3, 73, 33h
        dw      row_dma_rr
        db      0, 2, 73, 33h
        dw      row_hdsk_rw
        db      1, 3, 73, 44h
        dw      row_hdsk_rr
        db      1, 2, 73, 44h
        dw      0

dpb:    db      32, 0, 5, 31, 1, 0f9h, 7, 0ffh, 3, 0ffh
        db      0, 0, 0, 6, 0, 0, 0, 128, 0
; Group count, sectors/track, mode, sector size, invalid DMA address, tracks.
romwbw_geometry:
        db      1, 0, 3             ; 256 sectors per track, encoded as zero
        dw      512, 0fe01h, 64
hdsk_group_count: db 4
hdsk_spt:       db 32
hdsk_mode:      db 0
hdsk_size:      dw 128
hdsk_bad_addr:  dw 0ff81h
hdsk_tracks:    dw 2048
test_name:      dw 0
row_ptr:        dw 0
command:        db 0
method:         db 0
stride:         db 0
group_id:       db 0
groups_left:    db 0
verify_id:      db 0

pass_msg:       db "PASS: ", 0
fail_msg:       db "FAIL: ", 0
checks_done:    db "RAW CHECKS PASS", 13, 10, 0
bench_complete: db "RAW BENCH PASS", 13, 10, 0
name_discovery: db "DMA discovery/init", 0
name_metadata:  db "disk/floppy metadata", 0
name_small:     db "small raw image and bounds", 0
name_dpb:       db "HDSK parameter reply", 0
name_cross_read: db "DMA write/HDSK read", 0
name_cross_write: db "HDSK write/DMA read/neighbors", 0
name_last:      db "last block and bit31 alias", 0
name_dma_errors: db "DMA ranges/media/read-only", 0
name_hdsk_errors: db "HDSK ranges/media/read-only", 0
name_reset:     db "HDSK partial/reset/pending cancellation", 0
row_dma_sw:     db "BENCH dma-seq-write 65536", 0
row_dma_sr:     db "BENCH dma-seq-read 65536", 0
row_hdsk_sw:    db "BENCH hdsk-seq-write 65536", 0
row_hdsk_sr:    db "BENCH hdsk-seq-read 65536", 0
row_dma_rw:     db "BENCH dma-random-write 65536", 0
row_dma_rr:     db "BENCH dma-random-read 65536", 0
row_hdsk_rw:    db "BENCH hdsk-random-write 65536", 0
row_hdsk_rr:    db "BENCH hdsk-random-read 65536", 0
