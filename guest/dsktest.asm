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

; @file dsktest.asm: Self-checking suite for the Altair 88-DISK floppy controller

        org     0feh
        dw      0100h                   ; .prg load/entry address

start:
        ld      sp, z8c_mb
        call    z8c_dma_require
        jp      main

        include "z80ctrl.asm"

; Altair 88-DISK floppy controller helpers for this suite.

; ============================================================================
; 88-DISK I/O ports, status/control bitmasks & geometry
; ============================================================================
DSK_STAT_PORT:  equ     08h             ; R: status (active low), W: drive select
DSK_CTRL_PORT:  equ     09h             ; R: current sector << 1, W: control cmd
DSK_DATA_PORT:  equ     0ah             ; R/W: 137-byte sector data stream

; Active-low status bits (IN 08h: 0 = asserted, 1 = negated)
DSK_ST_WRRDY:   equ     01h             ; ready to accept write data
DSK_ST_MOVE:    equ     02h             ; head movement allowed
DSK_ST_LOAD:    equ     04h             ; head loaded
DSK_ST_EN:      equ     08h             ; drive enabled
DSK_ST_MNT:     equ     10h             ; disk image mounted on selected drive
DSK_ST_INTE:    equ     20h             ; interrupts enabled
DSK_ST_TRK0:    equ     40h             ; head at track 0
DSK_ST_RDRDY:   equ     80h             ; read data available

; Control command bits (OUT 09h)
DSK_C_STEPIN:   equ     01h
DSK_C_STEPOUT:  equ     02h
DSK_C_LOAD:     equ     04h
DSK_C_UNLOAD:   equ     08h
DSK_C_WRITE:    equ     80h

DSK_SECSIZ:     equ     137
DSK_SPT:        equ     32
DSK_DRIVES:     equ     8
DSK_MIN_BYTES:  equ     (DSK_SPT + 6) * DSK_SECSIZ ; through track 1 sector 5

; ============================================================================
; Drive, head & sector primitives
; ============================================================================

; Select active drive (IN: A = 0..7, or 0ffh to deselect)
dsk_select:
        out     (DSK_STAT_PORT), a
        ret

; Read active-low status byte into A
dsk_status:
        in      a, (DSK_STAT_PORT)
        ret

; Return Z set if selected drive has a mounted disk image
dsk_is_mnt:
        in      a, (DSK_STAT_PORT)
        and     DSK_ST_MNT
        ret

; Issue control command byte A
dsk_ctrl:
        out     (DSK_CTRL_PORT), a
        ret

; Advance rotational sector and return sector 0..31 in A
dsk_sector:
        in      a, (DSK_CTRL_PORT)
        rrca                            ; The controller returns the sector number in bits 1 through 5
        and     1fh
        ret

; Step out until Track 0 flag (bit 6 == 0) or 255 steps; returns Z on success
dsk_home:
        ld      b, 255
step_toward_home:
        in      a, (DSK_STAT_PORT)
        and     DSK_ST_TRK0
        ret     z                       ; Track zero is asserted low
        ld      a, DSK_C_STEPOUT
        out     (DSK_CTRL_PORT), a
        djnz    step_toward_home
        ld      a, 1
        or      a
        ret

; Seek to track B from Track 0 (Z set on success)
dsk_seek:
        push    bc
        call    dsk_home
        pop     bc
        ret     nz
        ld      a, b
        or      a
        ret     z
step_to_track:
        ld      a, DSK_C_STEPIN
        out     (DSK_CTRL_PORT), a
        djnz    step_to_track
        xor     a
        ret

; Poll sector register (head must be loaded) until sector == B (Z set on match)
dsk_wait_sec:
        ld      c, DSK_SPT + 2          ; Allow one revolution plus two polls to reach sector B
poll_sector:
        call    dsk_sector
        cp      b
        ret     z
        dec     c
        jr      nz, poll_sector
        ld      a, 0ffh
        or      a
        ret

; Read 137-byte sector into buffer HL (head loaded & sector positioned); preserves HL
dsk_read_sec:
        push    hl
        ld      b, DSK_SECSIZ
        ld      c, DSK_DATA_PORT
        inir
        pop     hl
        ret

; Write and flush 137-byte buffer HL to positioned sector (Z on success).
;   Preserves HL.
dsk_write_sec:
        call    dsk_write_buf
        ret     nz
        xor     a
        out     (DSK_DATA_PORT), a      ; The byte following the 137 data bytes commits the sector
        in      a, (DSK_STAT_PORT)
        and     DSK_ST_WRRDY
        xor     DSK_ST_WRRDY
        ret

; Send sector data without the flush byte. Position changes flush it later.
dsk_write_buf:
        ld      a, DSK_C_WRITE
        out     (DSK_CTRL_PORT), a
        in      a, (DSK_STAT_PORT)
        and     DSK_ST_WRRDY
        ret     nz
        push    hl
        ld      b, DSK_SECSIZ
        ld      c, DSK_DATA_PORT
        otir                            ; Write one 137-byte sector to the data port
        pop     hl
        xor     a
        ret

; ============================================================================
; Drive discovery & test runner
; ============================================================================
main:
        ld      hl, s_banner
        call    z8c_con_puts
        call    z8c_sys_info
        jr      nz, no_controller
        ld      a, (z8c_mb + 1)
        and     Z8C_FEAT_SIMH_FLOPPY
        jr      nz, discover_drives
no_controller:
        ld      hl, s_no_controller
        call    z8c_con_puts
        halt

discover_drives:

        ld      a, 0ffh
        ld      (tgt_drv), a
        ld      (unm_drv), a

        ; An explicit unit opts in to write tests against a disposable image.
        ld      hl, argbuf
        ld      de, 128
        call    z8c_sys_args
        jr      nz, bad_arg
        ld      a, b
        cp      2
        jr      c, scan_drvs
        jr      nz, bad_arg
        call    z8c_arg_next            ; DE -> argv[1]
        ld      a, (de)
        sub     '0'
        cp      DSK_DRIVES
        jr      nc, bad_arg
        ld      b, a
        inc     de
        ld      a, (de)
        or      a
        jr      nz, bad_arg
        ld      a, b
        push    bc
        call    check_dsk_drv
        pop     bc
        jr      nz, bad_arg
        ld      a, b
        ld      (tgt_drv), a
        ; The controller zero-pads short reads. Check the real backing length
        ; before saving sectors so restoration cannot extend a short image.
        call    z8c_floppy_info
        jr      nz, bad_fixture
        ld      a, (z8c_mb + 11)
        and     Z8C_DISK_RO
        jr      nz, bad_fixture
        ld      hl, (z8c_mb + 6)        ; A nonzero high word already exceeds the fixture's minimum length
        ld      a, h
        or      l
        jr      nz, enable_writes
        ld      hl, (z8c_mb + 4)
        ld      de, DSK_MIN_BYTES
        or      a
        sbc     hl, de
        jr      c, bad_fixture
enable_writes:
        ld      a, 1
        ld      (write_enabled), a
        jr      scan_unm

bad_arg:
        ld      hl, s_badarg
        call    z8c_con_puts
        halt

bad_fixture:
        ld      hl, s_fixture
        call    z8c_con_puts
        halt

scan_drvs:
        ld      b, 0
check_mounted_unit:
        ld      a, b
        push    bc
        call    check_dsk_drv
        pop     bc
        jr      nz, next_mounted_unit
        ld      a, b
        ld      (tgt_drv), a
        jr      scan_unm
next_mounted_unit:
        inc     b
        ld      a, b
        cp      DSK_DRIVES
        jr      c, check_mounted_unit

scan_unm:
        ld      b, 0
check_unmounted_unit:
        ld      a, b
        push    bc
        call    dsk_select
        call    dsk_is_mnt
        pop     bc
        jr      z, next_unmounted_unit
        ld      a, b
        ld      (unm_drv), a
        jr      run_suite
next_unmounted_unit:
        inc     b
        ld      a, b
        cp      DSK_DRIVES
        jr      c, check_unmounted_unit

run_suite:
        ld      a, 0ffh
        call    dsk_select

        ld      hl, t_unmounted
        ld      de, nm_unmounted
        call    run_test

        ld      hl, t_sel_stat
        ld      de, nm_sel_stat
        call    run_test

        ld      hl, t_home_step
        ld      de, nm_home_step
        call    run_test

        ld      hl, t_head_sec
        ld      de, nm_head_sec
        call    run_test

        ld      hl, t_rw_trk0
        ld      de, nm_rw_trk0
        call    run_test

        ld      hl, t_rw_trk1
        ld      de, nm_rw_trk1
        call    run_test

        ld      hl, t_multi_sec
        ld      de, nm_multi_sec
        call    run_test

        ld      hl, t_reselect
        ld      de, nm_reselect
        call    run_test

        ; Cleanly deselect drive on exit
        ld      a, 0ffh
        call    dsk_select

        ld      hl, s_summary
        call    z8c_con_puts
        ld      a, (n_pass)
        call    print_decimal_byte
        ld      hl, s_passed
        call    z8c_con_puts
        ld      a, (n_fail)
        call    print_decimal_byte
        ld      hl, s_failed
        call    z8c_con_puts
        ld      a, (n_skip)
        call    print_decimal_byte
        ld      hl, s_skipped
        call    z8c_con_puts
        call    z8c_con_crlf

        ld      a, (write_enabled)
        or      a
        jr      nz, done
        ld      hl, s_hint
        call    z8c_con_puts
done:
        halt

; Return Z iff drive A (0..7) is mounted and is not a 512-byte block image.
check_dsk_drv:
        ld      (chk_tmp), a
        call    z8c_disk_info
        cp      Z8C_ST_NOMEDIA
        ret     nz
        ld      a, (chk_tmp)
        call    dsk_select
        jp      dsk_is_mnt

; Call the test at HL and report its name from DE. B gives pass, fail or skip (0, 1, 2).
run_test:
        push    de
        call    call_test
        pop     de
        ld      c, a
        ld      a, b
        or      a
        jr      z, report_pass
        cp      2
        jr      z, report_skip

        ld      hl, n_fail
        inc     (hl)
        ld      hl, s_fail
        call    z8c_con_puts
        ex      de, hl
        call    z8c_con_puts
        ld      hl, s_det_l
        call    z8c_con_puts
        ld      a, c
        call    print_hex_byte
        ld      a, ')'
        call    z8c_con_putc
        jp      z8c_con_crlf

report_pass:
        ld      hl, n_pass
        inc     (hl)
        ld      hl, s_pass
        call    z8c_con_puts
        ex      de, hl
        call    z8c_con_puts
        jp      z8c_con_crlf

report_skip:
        ld      hl, n_skip
        inc     (hl)
        ld      hl, s_skip
        call    z8c_con_puts
        ex      de, hl
        call    z8c_con_puts
        jp      z8c_con_crlf

call_test:
        jp      (hl)

ret_pass:
        ld      b, 0
        xor     a
        ret

ret_fail:
        ld      b, 1
        ret

ret_skip:
        ld      b, 2
        xor     a
        ret

; Return the target unit in A. Z means no unit was selected.
require_tgt:
        ld      a, (tgt_drv)
        cp      0ffh
        ret

; A write test may run only on an explicitly selected writable fixture.
require_write:
        ld      a, (write_enabled)
        or      a
        ret     z
        jr      require_tgt

; ============================================================================
; Test 1: Unmounted drive status & ports
; ============================================================================
t_unmounted:
        ld      a, (unm_drv)
        cp      0ffh
        jp      z, ret_skip
        call    dsk_select
        call    dsk_status
        cp      0ffh
        ld      a, 0e1h
        jp      nz, ret_fail
        in      a, (DSK_CTRL_PORT)
        or      a
        ld      a, 0e2h
        jp      nz, ret_fail
        in      a, (DSK_DATA_PORT)
        cp      0ffh
        ld      a, 0e3h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 2: Select mounted drive status flags
; ============================================================================
t_sel_stat:
        call    require_tgt
        jp      z, ret_skip
        call    dsk_select
        call    dsk_status
        ld      b, a
        and     DSK_ST_MNT + DSK_ST_EN + DSK_ST_MOVE
        ld      a, 0e1h
        jp      nz, ret_fail
        ld      a, b
        and     DSK_ST_LOAD
        ld      a, 0e2h
        jp      z, ret_fail
        jp      ret_pass

; ============================================================================
; Test 3: Home to Track 0, step in, step out
; ============================================================================
t_home_step:
        call    require_tgt
        jp      z, ret_skip
        call    dsk_select
        call    dsk_home
        ld      a, 0e1h
        jp      nz, ret_fail

        ld      a, DSK_C_STEPIN
        call    dsk_ctrl
        call    dsk_status
        and     DSK_ST_TRK0
        ld      a, 0e2h
        jp      z, ret_fail             ; TRK0 must negate on Track 1

        ld      a, DSK_C_STEPOUT
        call    dsk_ctrl
        call    dsk_status
        and     DSK_ST_TRK0
        ld      a, 0e3h
        jp      nz, ret_fail            ; TRK0 must reassert on Track 0
        jp      ret_pass

; ============================================================================
; Test 4: Head load, 0..31..0 sector wraparound, head unload
; ============================================================================
t_head_sec:
        call    require_tgt
        jp      z, ret_skip
        call    dsk_select
        ld      a, DSK_C_LOAD
        call    dsk_ctrl
        call    dsk_status
        and     DSK_ST_LOAD + DSK_ST_RDRDY
        ld      a, 0e1h
        jp      nz, ret_fail

        ld      b, 0
check_sector_wrap:
        push    bc
        call    dsk_sector
        pop     bc
        ld      c, a
        ld      a, b
        and     1fh                     ; Compare the controller position modulo 32 sectors
        cp      c
        ld      a, 0e2h
        jp      nz, ret_fail
        inc     b
        ld      a, b
        cp      DSK_SPT + 1             ; 33 reads verify 0..31 -> 0 wrap
        jr      c, check_sector_wrap

        ld      a, DSK_C_UNLOAD
        call    dsk_ctrl
        call    dsk_status
        and     DSK_ST_LOAD
        ld      a, 0e3h
        jp      z, ret_fail
        in      a, (DSK_CTRL_PORT)
        or      a
        ld      a, 0e4h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 5: Track 0 Sector 0 write, WRRDY clear, readback & restore
; ============================================================================
t_rw_trk0:
        call    require_write
        jp      z, ret_skip
        call    dsk_select
        call    dsk_home
        jp      nz, ret_fail
        ld      a, DSK_C_LOAD
        call    dsk_ctrl
        ld      b, 0
        call    dsk_wait_sec
        jp      nz, ret_fail
        ld      hl, orig0
        call    dsk_read_sec

        ld      hl, wbuf
        ld      c, 5ah
        call    fill_pat
        ld      b, 0
        call    dsk_wait_sec
        jr      nz, restore_track0_on_failure
        ld      hl, wbuf
        call    dsk_write_sec
        ld      a, 0e1h
        jr      nz, restore_track0_on_failure

        ld      b, 0
        call    dsk_wait_sec
        ld      a, 0e3h
        jr      nz, restore_track0_on_failure
        ld      hl, rbuf
        call    dsk_read_sec
        ld      hl, rbuf
        ld      de, wbuf
        call    cmp_sec
        ld      a, 0e4h
        jr      nz, restore_track0_on_failure

        ; Read the saved sector back after restoring it.
        call    restore_track0_sector
        ld      a, 0e5h
        jp      nz, ret_fail
        jp      ret_pass

; Preserve the first failure code while restoring the saved bytes.
restore_track0_on_failure:
        push    af
        call    restore_track0_sector
        jp      report_restore

restore_track0_sector:
        ld      a, (tgt_drv)
        call    dsk_select
        call    dsk_home
        ret     nz
        ld      a, DSK_C_LOAD
        call    dsk_ctrl
        ld      b, 0
        ld      hl, orig0
        jp      restore_sec

; ============================================================================
; Test 6: Track 1 Sector 5 write, cross-track seek flush, readback & restore
; ============================================================================
t_rw_trk1:
        call    require_write
        jp      z, ret_skip
        call    dsk_select
        ld      b, 1
        call    dsk_seek
        jp      nz, ret_fail
        ld      a, DSK_C_LOAD
        call    dsk_ctrl
        ld      b, 5
        call    dsk_wait_sec
        jp      nz, ret_fail
        ld      hl, orig0
        call    dsk_read_sec

        ld      hl, wbuf
        ld      c, 0a5h
        call    fill_pat
        ld      b, 5
        call    dsk_wait_sec
        jr      nz, restore_track1_on_failure
        ld      hl, wbuf
        call    dsk_write_buf
        ld      a, 0e1h
        jr      nz, restore_track1_on_failure

        ; Stepping away flushes the pending sector before we read it back.
        call    dsk_home
        ld      a, 0e2h
        jr      nz, restore_track1_on_failure
        ld      b, 1
        call    dsk_seek
        ld      a, 0e2h
        jr      nz, restore_track1_on_failure
        ld      a, DSK_C_LOAD
        call    dsk_ctrl
        ld      b, 5
        call    dsk_wait_sec
        ld      a, 0e3h
        jr      nz, restore_track1_on_failure
        ld      hl, rbuf
        call    dsk_read_sec
        ld      hl, rbuf
        ld      de, wbuf
        call    cmp_sec
        ld      a, 0e4h
        jr      nz, restore_track1_on_failure

        call    restore_track1_sector
        ld      a, 0e5h
        jp      nz, ret_fail
        jp      ret_pass

restore_track1_on_failure:
        push    af
        call    restore_track1_sector
        jp      report_restore

restore_track1_sector:
        ld      a, (tgt_drv)
        call    dsk_select
        ld      b, 1
        call    dsk_seek
        ret     nz
        ld      a, DSK_C_LOAD
        call    dsk_ctrl
        ld      b, 5
        ld      hl, orig0
        jp      restore_sec

; ============================================================================
; Test 7: Independent multi-sector addressing (Track 0 Sectors 1 and 2)
; ============================================================================
t_multi_sec:
        call    require_write
        jp      z, ret_skip
        call    dsk_select
        call    dsk_home
        jp      nz, ret_fail
        ld      a, DSK_C_LOAD
        call    dsk_ctrl

        ld      b, 1
        call    dsk_wait_sec
        jp      nz, ret_fail
        ld      hl, orig0
        call    dsk_read_sec

        ld      b, 2
        call    dsk_wait_sec
        jp      nz, ret_fail
        ld      hl, orig1
        call    dsk_read_sec

        ld      hl, wbuf
        ld      c, 33h
        call    fill_pat
        ld      hl, wbuf2
        ld      c, 0cch
        call    fill_pat

        ld      b, 1
        call    dsk_wait_sec
        jr      nz, restore_two_on_failure
        ld      hl, wbuf
        call    dsk_write_sec
        ld      a, 0e1h
        jr      nz, restore_two_on_failure

        ld      b, 2
        call    dsk_wait_sec
        jr      nz, restore_two_on_failure
        ld      hl, wbuf2
        call    dsk_write_sec
        ld      a, 0e2h
        jr      nz, restore_two_on_failure

        ld      b, 1
        call    dsk_wait_sec
        jr      nz, restore_two_on_failure
        ld      hl, rbuf
        call    dsk_read_sec
        ld      hl, rbuf
        ld      de, wbuf
        call    cmp_sec
        ld      a, 0e3h
        jr      nz, restore_two_on_failure

        ld      b, 2
        call    dsk_wait_sec
        jr      nz, restore_two_on_failure
        ld      hl, rbuf
        call    dsk_read_sec
        ld      hl, rbuf
        ld      de, wbuf2
        call    cmp_sec
        ld      a, 0e4h
        jr      nz, restore_two_on_failure

        call    restore_two_sectors
        ld      a, 0e5h
        jp      nz, ret_fail
        jp      ret_pass

restore_two_on_failure:
        push    af
        call    restore_two_sectors
        jp      report_restore

; Attempt both restores even if sector 1 fails. Return NZ if either one fails.
restore_two_sectors:
        ld      a, (tgt_drv)
        call    dsk_select
        call    dsk_home
        ret     nz
        ld      a, DSK_C_LOAD
        call    dsk_ctrl
        ld      b, 1
        ld      hl, orig0
        call    restore_sec
        push    af
        ld      b, 2
        ld      hl, orig1
        call    restore_sec
        jr      nz, stop_sector_restore
        pop     af
        ret
stop_sector_restore:
        pop     bc
        ret

; Write and verify the saved sector at B using the buffer at HL.
restore_sec:
        call    dsk_wait_sec
        ret     nz
        push    bc
        call    dsk_write_sec
        pop     bc
        ret     nz
        call    dsk_wait_sec
        ret     nz
        ex      de, hl
        ld      hl, rbuf
        call    dsk_read_sec
        jp      cmp_sec

; AF on the stack holds the failed test result. A restore failure takes priority.
report_restore:
        jr      nz, restore_err
        pop     af
        jp      ret_fail
restore_err:
        pop     af
        ld      a, 0e5h
        jp      ret_fail

; ============================================================================
; Test 8: Unload & drive reselect resets head load and sector wrap
; ============================================================================
t_reselect:
        call    require_tgt
        jp      z, ret_skip
        call    dsk_select
        ld      a, DSK_C_UNLOAD
        call    dsk_ctrl
        ld      a, (tgt_drv)
        call    dsk_select
        call    dsk_status
        and     DSK_ST_LOAD
        ld      a, 0e1h
        jp      z, ret_fail

        ld      a, DSK_C_LOAD
        call    dsk_ctrl
        call    dsk_sector
        or      a
        ld      a, 0e2h
        jp      nz, ret_fail
        ld      a, DSK_C_UNLOAD
        call    dsk_ctrl
        jp      ret_pass

; ============================================================================
; Helpers
; ============================================================================

; Fill 137-byte buffer at HL with (i ^ C)
fill_pat:
        ld      b, DSK_SECSIZ
        ld      d, 0
fill_pattern_byte:
        ld      a, d
        xor     c
        ld      (hl), a
        inc     hl
        inc     d
        djnz    fill_pattern_byte
        ret

; Compare 137 bytes HL vs DE (Z if equal)
cmp_sec:
        ld      b, DSK_SECSIZ
compare_sector_byte:
        ld      a, (de)
        cp      (hl)
        ret     nz
        inc     hl
        inc     de
        djnz    compare_sector_byte
        xor     a
        ret

print_hex_byte:
        push    af
        rrca
        rrca
        rrca
        rrca
        call    print_hex_digit
        pop     af
print_hex_digit:
        and     0fh
        add     a, '0'
        cp      '9' + 1
        jr      c, emit_hex_digit
        add     a, 'A' - '9' - 1
emit_hex_digit:
        jp      z8c_con_putc

print_decimal_byte:
        ld      b, 0
        ld      c, 100
        call    print_decimal_digit
        ld      c, 10
        call    print_decimal_digit
        add     a, '0'
        jp      z8c_con_putc

print_decimal_digit:
        ld      d, '0' - 1
count_decimal_digit:
        inc     d
        sub     c
        jr      nc, count_decimal_digit
        add     a, c                    ; Recover the remainder for the next digit
        push    af
        ld      a, d
        cp      '0'
        jr      nz, emit_decimal_digit
        bit     0, b                    ; Suppress a leading zero until a digit has been printed
        jr      z, finish_decimal_digit
emit_decimal_digit:
        ld      b, 1
        call    z8c_con_putc
finish_decimal_digit:
        pop     af
        ret

; ============================================================================
; Strings & buffers
; ============================================================================
s_no_controller: db "Altair controller unavailable", 0dh, 0ah, 0
s_banner:       db "z80ctrl 88-DISK floppy test suite", 0dh, 0ah, 0
s_badarg:       db "usage: dsktest [drive 0-7 with a disposable .dsk mounted]", 0dh, 0ah, 0
s_fixture:      db "Cannot verify a writable .dsk of at least 5206 bytes. No writes performed.", 0dh, 0ah, 0
s_hint:         db "Sector write tests require an explicit drive with a disposable .dsk.", 0dh, 0ah, 0
s_pass:         db "PASS: ", 0
s_fail:         db "FAIL: ", 0
s_skip:         db "SKIP: ", 0
s_det_l:        db " (", 0
s_summary:      db "Summary: ", 0
s_passed:       db " passed, ", 0
s_failed:       db " failed, ", 0
s_skipped:      db " skipped", 0

nm_unmounted:   db "dsk_unmounted", 0
nm_sel_stat:    db "dsk_select_stat", 0
nm_home_step:   db "dsk_home_step", 0
nm_head_sec:    db "dsk_head_sector", 0
nm_rw_trk0:     db "dsk_rw_trk0", 0
nm_rw_trk1:     db "dsk_rw_trk1", 0
nm_multi_sec:   db "dsk_multi_sec", 0
nm_reselect:    db "dsk_reselect", 0

n_pass:         db 0
n_fail:         db 0
n_skip:         db 0
tgt_drv:        db 0ffh
unm_drv:        db 0ffh
write_enabled:  db 0
chk_tmp:        db 0

; Scratch RAM immediately after the loaded program.
argbuf:         equ $
orig0:          equ argbuf + 128
orig1:          equ orig0 + DSK_SECSIZ
wbuf:           equ orig1 + DSK_SECSIZ
wbuf2:          equ wbuf + DSK_SECSIZ
rbuf:           equ wbuf2 + DSK_SECSIZ
