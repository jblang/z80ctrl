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

; @file bdostest.asm: Standalone CALL 5 integration suite

        org     0100h


start:
        jp      main

        include "z80ctrl.asm"

; ============================================================================
; BDOS function codes (firmware/lib/emulation/bdos/calls.h)
; ============================================================================
BDOS_FN_TERM:   equ     0
BDOS_FN_ALLRST: equ     13
BDOS_FN_DRVSET: equ     14
BDOS_FN_OPEN:   equ     15
BDOS_FN_CLOSE:  equ     16
BDOS_FN_SFIRST: equ     17
BDOS_FN_SNEXT:  equ     18
BDOS_FN_DELETE: equ     19
BDOS_FN_READ:   equ     20
BDOS_FN_WRITE:  equ     21
BDOS_FN_MAKE:   equ     22
BDOS_FN_RENAME: equ     23
BDOS_FN_LOGVEC: equ     24
BDOS_FN_ALVEC:  equ     27
BDOS_FN_ROVEC:  equ     29
BDOS_FN_ATTRIB: equ     30
BDOS_FN_RDRAND: equ     33
BDOS_FN_WRRAND: equ     34
BDOS_FN_SIZE:   equ     35
BDOS_FN_RANDREC: equ     36
BDOS_FN_DRVRST: equ     37
BDOS_FN_WRZF:   equ     40

; ============================================================================
; BDOS return codes & geometry
; ============================================================================
BDOS_OK:        equ     00h
BDOS_EOF:       equ     01h
BDOS_FULL:      equ     02h
BDOS_UNWRIT:    equ     04h
BDOS_RANGE:     equ     06h
BDOS_ERR:       equ     0ffh

BDOS_RECSIZ:    equ     128
BDOS_FCBSIZ:    equ     36
BDOS_ALVSIZ:    equ     128

; ============================================================================
; State & FCB helpers
; ============================================================================

; Select return-to-caller error handling so intentional failures can be tested.
bdos_init:
        ld      de,3
        ld      c,45
        jp      5

bdos_set_dma:
        ex      de,hl                   ; CALL 5 takes the record buffer address in DE
        ld      c,26
        jp      5

bdos_set_drv:
        ld      e,a
        ld      c,14
        jp      5

bdos_set_user:
        ld      e,a
        ld      c,32
        jp      5

; The test protects only its own drive.
bdos_set_ro:
        or      a                       ; Nonzero requests protection on the current drive
        ld      c,28
        jp      nz,5
        ld      a,(bdos_drive)
        call    make_mask               ; Reset only the fixture drive when clearing protection
        ld      e,a
        ld      d,0
        ld      c,37
        jp      5

; Zero all 36 bytes of FCB at HL (preserves HL)
bdos_fcb_clr:
        push    hl
        ld      b, BDOS_FCBSIZ
        xor     a
clear_fcb_byte:
        ld      (hl), a
        inc     hl
        djnz    clear_fcb_byte
        pop     hl
        ret

; Initialize 36-byte FCB at HL with drive A (0..8) and 11-byte name DE
;   Preserves HL
bdos_fcb_init:
        push    hl
        push    af
        push    de
        call    bdos_fcb_clr
        pop     de
        pop     af
        ld      (hl), a
        inc     hl
        ex      de, hl
        ld      bc, 11
        ldir
        pop     hl
        ret

; Set 16-bit random record number DE into FCB+33..35 (r0..r2); preserves HL
bdos_fcb_rand:
        push    hl
        ld      bc, 33
        add     hl, bc
        ld      (hl), e
        inc     hl
        ld      (hl), d
        inc     hl
        ld      (hl), 0
        pop     hl
        ret

; ============================================================================
; A selects the function and DE carries its operand. Return HL and set Z from A.
bdos_call:
        ld      c,a
        call    5
        or      a
        ret

bdos_allrst:
        ld      de, 0
        ld      a, BDOS_FN_ALLRST
        jr      bdos_call

; IN: A = drive 0..7
bdos_drvset:
        ld      e, a
        ld      d, 0
        ld      a, BDOS_FN_DRVSET
        jr      bdos_call

; OUT: HL = login vector bitmask
bdos_logvec:
        ld      de, 0
        ld      a, BDOS_FN_LOGVEC
        jr      bdos_call

; OUT: HL = read-only vector bitmask
bdos_rovec:
        ld      de, 0
        ld      a, BDOS_FN_ROVEC
        jr      bdos_call

; OUT: Z if function 27 returns a runtime pointer and a vector with four reserved blocks
bdos_alvec:
        ld      de,0ffffh
        ld      c,BDOS_FN_ALVEC
        call    5
        ld      a,h                     ; Reject addresses in page FFh (including the error return FFFFh)
        inc     a
        jr      z,bdos_alvec_bad
        ld      de,(6)                  ; Page zero holds the CALL 5 target at address 0006h
        or      a
        sbc     hl,de
        jr      c,bdos_alvec_bad        ; Reject a vector below the runtime entry
        add     hl,de
        ld      a,(hl)
        cp      0f0h
        ret     nz
        ld      b,127
        xor     a
bdos_alvec_tail:
        inc     hl
        or      (hl)                    ; Accumulate any unexpected allocated blocks in the rest of the vector
        djnz    bdos_alvec_tail
        ret
bdos_alvec_bad:
        ld      a,0e1h
        or      a
        ret

; File & search wrappers (IN: DE = FCB address, except snext/drvrst)
bdos_open:
        ld      a, BDOS_FN_OPEN
        jr      bdos_call

bdos_close:
        ld      a, BDOS_FN_CLOSE
        jr      bdos_call

bdos_sfirst:
        ld      a, BDOS_FN_SFIRST
        jr      bdos_call

bdos_snext:
        ld      de, 0
        ld      a, BDOS_FN_SNEXT
        jr      bdos_call

bdos_delete:
        ld      a, BDOS_FN_DELETE
        jr      bdos_call

bdos_read:
        ld      a, BDOS_FN_READ
        jr      bdos_call

bdos_write:
        ld      a, BDOS_FN_WRITE
        jr      bdos_call

bdos_make:
        ld      a, BDOS_FN_MAKE
        jr      bdos_call

bdos_rename:
        ld      a, BDOS_FN_RENAME
        jr      bdos_call

bdos_attrib:
        ld      a, BDOS_FN_ATTRIB
        jr      bdos_call

bdos_rdrand:
        ld      a, BDOS_FN_RDRAND
        jr      bdos_call

bdos_wrrand:
        ld      a, BDOS_FN_WRRAND
        jr      bdos_call

bdos_wrzf:
        ld      a, BDOS_FN_WRZF
        jp      bdos_call

bdos_size:
        ld      a, BDOS_FN_SIZE
        jp      bdos_call

bdos_randrec:
        ld      a, BDOS_FN_RANDREC
        jp      bdos_call

; DE is the bitmap of drives whose temporary state should be reset.
bdos_drvrst:
        ld      a, BDOS_FN_DRVRST
        jp      bdos_call


; ============================================================================
; Setup, test dispatch, and unconditional cleanup
; ============================================================================
main:
        ld      hl, s_banner
        call    z8c_con_puts
        call    z8c_dma_probe
        jp      nz, setup_err

        call    bdos_init
        xor     a
        call    bdos_set_user
        ld      hl, dmabuf
        call    bdos_set_dma
        call    check_fixture           ; Verify B: against its native FAT directory before creating test files
        jr      nz, setup_err
        ld      a, (bdos_drive)
        call    bdos_set_drv
        jr      setup_ok
setup_err:
        push    af
        ld      hl, s_setuperr
        call    z8c_con_puts
        pop     af
        call    print_hex_byte
        call    z8c_con_crlf
        jp      0

setup_ok:
        ld      hl, t_vectors
        ld      de, nm_vectors
        call    run_test

        ld      hl, t_allocvec
        ld      de, nm_allocvec
        call    run_test

        ld      hl, t_make_wr
        ld      de, nm_make_wr
        call    run_test

        ld      hl, t_open_rd
        ld      de, nm_open_rd
        call    run_test

        ld      hl, t_size_rnd
        ld      de, nm_size_rnd
        call    run_test

        ld      hl, t_wrrnd_zf
        ld      de, nm_wrrnd_zf
        call    run_test

        ld      hl, t_search
        ld      de, nm_search
        call    run_test

        ld      hl, t_rename
        ld      de, nm_rename
        call    run_test

        ld      hl, t_attrib
        ld      de, nm_attrib
        call    run_test

        ld      hl, t_ro_guard
        ld      de, nm_ro_guard
        call    run_test

        ld      hl, t_user
        ld      de, nm_user
        call    run_test

        ld      hl, t_file_dates
        ld      de, nm_file_dates
        call    run_test

        ld      hl, t_delete
        ld      de, nm_delete
        call    run_test

        ; Unconditional teardown
        xor     a
        call    bdos_set_ro
        xor     a
        call    bdos_set_user
        call    bdos_allrst
        call    fat_cleanup
        jr      z, summary
teardown_err:
        ld      hl, n_fail
        inc     (hl)
        call    cleanup_err

summary:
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
        call    z8c_con_crlf
        jp      0

; Remove all three possible fixture names, including the rename destination.
fat_cleanup:
        ld      hl, p_f3
        call    z8c_fat_unlink
        ld      hl, p_f2
        call    z8c_fat_unlink
        ld      hl, p_f1
        call    z8c_fat_unlink

        jp      fixture_empty

        include "test_fixture.asm"

marker_open:
        ld      a, (fcb_drv)
        ld      de, nm_marker
        ld      hl, fcb1
        call    bdos_fcb_init
        ld      de, fcb1
        jp      bdos_open

; An ordinary miss returns FFh in A with zero extended error in B.
check_marker_status:
        cp      0ffh                    ; file not found
        ret     nz
        ld      a, b                    ; BDOS extended error
        or      a
        ret

marker_close:
        ld      de, fcb1
        jp      bdos_close

cleanup_err:
        ld      hl, s_cleanup
        jp      z8c_con_puts

; ============================================================================
; Test runner
; ============================================================================
; Call the test at HL and report its name from DE. The test sets B to 0 or 1 (failure).
run_test:
        push    de
        call    call_test
        pop     de
        ld      c, a
        ld      a, b
        or      a
        jr      z, report_pass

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

call_test:
        jp      (hl)

ret_pass:
        ld      b, 0
        xor     a
        ret

ret_fail:
        ld      b, 1
        ret

; ============================================================================
; Test 1: DRV_LOGINVEC, DRV_SET, DRV_ROVEC
; ============================================================================
t_vectors:
        ld      e, 8                    ; Request fast relog on removable media.
        ld      c, 101
        call    5
        ld      c, 100
        call    5
        bit     3, l                    ; Removable media must leave the fast-relog bit clear
        ld      a, 0e5h
        jp      nz, ret_fail
        ld      c, 39                   ; Fixed-disk vector is empty.
        call    5
        ld      a, h
        or      l
        ld      a, 0e6h
        jp      nz, ret_fail
        call    bdos_logvec
        bit     0, l
        ld      a, 0e1h
        jp      z, ret_fail
        ld      a, (bdos_drive)
        call    drv_bit_hl              ; A = HL bit bdos_drive
        or      a
        ld      a, 0e2h
        jp      z, ret_fail

        xor     a
        call    bdos_drvset
        jp      nz, ret_fail
        ld      a, (bdos_drive)
        call    bdos_drvset
        jp      nz, ret_fail
        ld      a, 8                    ; First drive outside the A: through H: range
        call    bdos_drvset
        cp      BDOS_ERR
        jp      nz, ret_fail

        ld      a, (bdos_drive)
        call    bdos_set_drv
        call    bdos_rovec
        ld      a, (bdos_drive)
        call    drv_bit_hl
        or      a
        ld      a, 0e3h
        jp      nz, ret_fail

        ld      a, (bdos_drive)
        call    make_mask
        call    bdos_set_ro
        call    bdos_rovec
        ld      a, (bdos_drive)
        call    drv_bit_hl
        push    af
        xor     a
        call    bdos_set_ro
        pop     af
        or      a
        ld      a, 0e4h
        jp      z, ret_fail
        jp      ret_pass

; ============================================================================
; Test 2: DRV_ALLOCVEC on mounted drive d
; ============================================================================
t_allocvec:
        ld      a, (bdos_drive)
        call    bdos_set_drv
        call    bdos_alvec
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 3: F_MAKE, sequential F_WRITE (2 records), F_CLOSE
; ============================================================================
t_make_wr:
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_t1
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_make
        jp      nz, ret_fail

        ld      a, 0a1h
        call    fill_dma
        ld      de, fcb1
        call    bdos_write
        jp      nz, ret_fail

        ld      a, 0b2h
        call    fill_dma
        ld      de, fcb1
        call    bdos_write
        jp      nz, ret_fail

        ld      de, fcb1
        call    bdos_close
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 4: F_OPEN, sequential F_READ, EOF check, F_CLOSE
; ============================================================================
t_open_rd:
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_t1
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_open
        jp      nz, ret_fail

        ld      de, fcb1
        call    bdos_read
        jp      nz, ret_fail
        ld      a, 0a1h
        call    check_dma
        ld      a, 0e1h
        jp      nz, ret_fail

        ld      de, fcb1
        call    bdos_read
        jp      nz, ret_fail
        ld      a, 0b2h
        call    check_dma
        ld      a, 0e2h
        jp      nz, ret_fail

        ld      de, fcb1
        call    bdos_read
        cp      BDOS_EOF
        jp      nz, ret_fail

        ld      de, fcb1
        call    bdos_close
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 5: F_SIZE, F_READRAND, F_RANDREC
; ============================================================================
t_size_rnd:
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_t1
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_size
        jp      nz, ret_fail
        ld      a, (fcb1 + 33)
        cp      2
        ld      a, 0e1h
        jp      nz, ret_fail
        ld      a, (fcb1 + 34)
        ld      hl, fcb1 + 35
        or      (hl)
        ld      a, 0e2h
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      de, nm_t1
        ld      a, (fcb_drv)
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_open
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      de, 1
        call    bdos_fcb_rand
        ex      de, hl
        call    bdos_rdrand
        jp      nz, ret_fail
        ld      a, 0b2h
        call    check_dma
        ld      a, 0e3h
        jp      nz, ret_fail

        ld      de, fcb1
        call    bdos_randrec
        jp      nz, ret_fail
        ld      a, (fcb1 + 33)
        cp      1
        ld      a, 0e4h
        jp      nz, ret_fail

        ld      de, fcb1
        call    bdos_close
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 6: F_WRITERAND, F_WRITEZF, sparse zero-fill gap, F_SIZE
; ============================================================================
t_wrrnd_zf:
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_t1
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_open
        jp      nz, ret_fail

        ld      a, 0c4h
        call    fill_dma
        ld      hl, fcb1
        ld      de, 4
        call    bdos_fcb_rand
        ex      de, hl
        call    bdos_wrrand
        jp      nz, ret_fail

        ld      a, 0d5h
        call    fill_dma
        ld      hl, fcb1
        ld      de, 5
        call    bdos_fcb_rand
        ex      de, hl
        call    bdos_wrzf
        jp      nz, ret_fail

        ld      de, fcb1
        call    bdos_close
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_t1
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_size
        jp      nz, ret_fail
        ld      a, (fcb1 + 33)
        cp      6                       ; Highest record written was 5, so size must be 6 records
        ld      a, 0e1h
        jp      nz, ret_fail

        ld      de, fcb1
        call    bdos_open
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      de, 2                   ; gap record -> 0x00
        call    bdos_fcb_rand
        ex      de, hl
        call    bdos_rdrand
        jp      nz, ret_fail
        xor     a
        call    check_dma
        ld      a, 0e2h
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      de, 4
        call    bdos_fcb_rand
        ex      de, hl
        call    bdos_rdrand
        jp      nz, ret_fail
        ld      a, 0c4h
        call    check_dma
        ld      a, 0e3h
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      de, 5
        call    bdos_fcb_rand
        ex      de, hl
        call    bdos_rdrand
        jp      nz, ret_fail
        ld      a, 0d5h
        call    check_dma
        ld      a, 0e4h
        jp      nz, ret_fail

        ld      de, fcb1
        call    bdos_close
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 7: F_SFIRST / F_SNEXT wildcard search
; ============================================================================
t_search:
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_t2
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_make
        jp      nz, ret_fail
        ld      de, fcb1
        call    bdos_close
        jp      nz, ret_fail

        xor     a
        ld      (found_mask), a
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_wild
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_sfirst
        cp      4
        jp      nc, ret_fail
        call    record_match
        jr      nz, bad_search_match

search_next_match:
        call    bdos_snext
        cp      BDOS_ERR
        jr      z, check_search_matches
        cp      4
        jp      nc, ret_fail
        call    record_match
        jr      nz, bad_search_match
        jr      search_next_match

bad_search_match:
        ld      a, 0e1h
        jp      ret_fail

check_search_matches:
        ld      a, (found_mask)
        cp      03h
        ld      a, 0e2h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 8: F_RENAME
; ============================================================================
t_rename:
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_t2
        call    bdos_fcb_init
        ld      hl, nm_ren
        ld      de, fcb1 + 17
        ld      bc, 11
        ldir
        ld      de, fcb1
        call    bdos_rename
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_t2
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_open
        cp      BDOS_ERR
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_ren
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_open
        jp      nz, ret_fail
        ld      de, fcb1
        call    bdos_close
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 9: F_ATTRIB (set & clear AM_RDO on t1)
; ============================================================================
t_attrib:
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_ren
        call    bdos_fcb_init
        ld      hl, fcb1 + 9
        set     7, (hl)
        ld      de, fcb1
        call    bdos_attrib
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_ren
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_sfirst
        cp      4
        jp      nc, ret_fail
        call    directory_entry
        ld      de, 9
        add     hl, de
        ld      a, (hl)
        and     80h
        ld      a, 0e1h
        jp      z, ret_fail

        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_ren
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_attrib
        jp      nz, ret_fail

        ld      de, fcb1
        call    bdos_sfirst
        cp      4
        jp      nc, ret_fail
        call    directory_entry
        ld      de, 9
        add     hl, de
        ld      a, (hl)
        and     80h
        ld      a, 0e2h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 10: rodsk read-only guard blocks F_DELETE
; ============================================================================
t_ro_guard:
        ld      a, (bdos_drive)
        call    make_mask
        call    bdos_set_ro

        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_ren
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_delete
        push    af                      ; Keep the delete result across removal of temporary protection
        xor     a
        call    bdos_set_ro
        pop     af
        cp      BDOS_ERR
        jp      nz, ret_fail
        ld      de, fcb1
        call    bdos_open
        jp      nz, ret_fail
        ld      de, fcb1
        call    bdos_close
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 11: users share files, with one entry per file in an all-user search
; ============================================================================
t_user:
        ld      a, 31
        call    bdos_set_user
        ld      a, 0ffh
        call    bdos_set_user
        cp      31
        jr      nz, restore_user_on_failure
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_ren
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_open
        jr      nz, restore_user_on_failure
        ld      de, fcb1
        call    bdos_close
        jr      nz, restore_user_on_failure
        ld      de, fcb1
        call    bdos_sfirst
        cp      4
        jr      nc, restore_user_on_failure
        call    directory_entry
        ld      a, (hl)
        cp      31
        jr      nz, restore_user_on_failure

        xor     a
        ld      (found_mask), a
        ld      hl, fcb1
        ld      a, '?'
        ld      de, nm_ren
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_sfirst
t_user_entry:
        cp      4
        jr      nc, restore_user_on_failure
        call    directory_entry
        ld      a, (hl)
        or      a                       ; All-user search reports the shared directory under user zero
        jr      nz, restore_user_on_failure
        ld      hl, found_mask
        inc     (hl)
        call    bdos_snext
        cp      BDOS_ERR
        jr      nz, t_user_entry
        ld      a, (found_mask)
        cp      2
        jr      nz, restore_user_on_failure
        xor     a
        call    bdos_set_user
        jp      ret_pass

restore_user_on_failure:
        push    af
        xor     a
        call    bdos_set_user
        pop     af
        jp      ret_fail

; ============================================================================
; Check an unavailable read, invalid stamps and a leap-day write/search round trip.
; ============================================================================
t_file_dates:
        ld      hl,fcb1
        ld      a,(fcb_drv)
        ld      de,nm_t1
        call    bdos_fcb_init
        ld      a,6dh                   ; Fill the buffer with invalid BCD to detect unexpected reads or writes
        call    fill_dma
        ld      de,fcb1
        ld      c,102
        call    5
        cp      BDOS_ERR
        jp      nz,ret_fail
        ld      a,h
        or      b
        jp      nz,ret_fail
        ld      de,fcb1
        ld      c,103
        call    5
        cp      BDOS_ERR
        jp      nz,ret_fail
        ld      a,h
        or      b
        jp      nz,ret_fail
        ld      a,6dh
        call    check_dma
        jp      nz,ret_fail
        ld      hl,valid_mtime
        ld      de,dmabuf+10            ; The third five-byte ZSDOS stamp is the modification time
        ld      bc,5
        ldir
        call    write_mtime
        cp      1
        jp      nz,ret_fail
        ld      a,30h                   ; February 30 must leave the leap-day stamp intact
        ld      (dmabuf+12),a
        call    write_mtime
        cp      BDOS_ERR
        jp      nz,ret_fail
        ld      de,fcb1
        call    bdos_sfirst
        cp      3                       ; A successful search returns a file slot from 0 through 2
        jp      nc,ret_fail
        ld      hl,dmabuf+101           ; modification stamp of directory slot zero
        ld      de,10                   ; Ten bytes of stamp data per directory slot
        or      a
        jr      z,check_mtime
next_mtime:
        add     hl,de
        dec     a
        jr      nz,next_mtime
check_mtime:
        ld      de,expected_mtime
        ld      b,4
compare_mtime:
        ld      a,(de)
        cp      (hl)
        jp      nz,ret_fail
        inc     hl
        inc     de
        djnz    compare_mtime
        jp      ret_pass

; Apply the three stamps at the current DMA address to the file in fcb1.
write_mtime:
        ld      de,fcb1
        ld      c,103
        jp      5
valid_mtime: db 24h,02h,29h,23h,59h
expected_mtime: dw 16861                ; CP/M day number of 2024-02-29
        db      23h,59h

; ============================================================================
; Test 13: F_DELETE + DRV_ALLRESET
; ============================================================================
t_delete:
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_t1
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_delete
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_ren
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_delete
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_t1
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_open
        cp      BDOS_ERR
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_ren
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_open
        cp      BDOS_ERR
        jp      nz, ret_fail

        call    bdos_allrst
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Helpers
; ============================================================================

; Convert drive index A (0..7) -> single-bit mask in A
make_mask:
        or      a
        ld      b, a
        ld      a, 1
        ret     z
shift_drive_mask:
        add     a, a
        djnz    shift_drive_mask
        ret

; Test bit A (0..7) of HL -> returns A = 0 or non-zero
drv_bit_hl:
        call    make_mask
        and     l
        ret

; Fill 128-byte dmabuf with byte in A
fill_dma:
        ld      hl, dmabuf
        ld      b, BDOS_RECSIZ
fd_lp:
        ld      (hl), a
        inc     hl
        djnz    fd_lp
        ret

; Verify all 128 bytes of dmabuf equal A -> Z if match
check_dma:
        ld      hl, dmabuf
        ld      b, BDOS_RECSIZ
compare_dma_byte:
        cp      (hl)
        ret     nz
        inc     hl
        djnz    compare_dma_byte
        xor     a
        ret

; Resolve the 32-byte directory entry selected by the returned slot in A.
directory_entry:
        rlca
        rlca
        rlca
        rlca
        rlca
        ld      e, a                    ; E = byte offset of this 32-byte directory entry
        ld      d, 0
        ld      hl, dmabuf
        add     hl, de
        ret

; Match the selected entry against nm_t1 and nm_t2, masking attribute bits.
record_match:
        call    directory_entry
        inc     hl
        push    hl
        ld      de, nm_t1
        call    cmp11
        pop     hl
        jr      nz, rm_try2
        ld      hl, found_mask
        bit     0, (hl)
        ret     nz                      ; duplicate entry
        set     0, (hl)
        xor     a
        ret
rm_try2:
        ld      de, nm_t2
        call    cmp11
        ret     nz
        ld      hl, found_mask
        bit     1, (hl)
        ret     nz
        set     1, (hl)
        xor     a
        ret

; Compare 11 FCB chars HL & DE ignoring bit 7 of HL; returns Z if equal
cmp11:
        ld      b, 11
compare_name_byte:
        ld      a, (hl)
        and     7fh
        ld      c, a
        ld      a, (de)
        cp      c
        ret     nz
        inc     hl
        inc     de
        djnz    compare_name_byte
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
s_banner:       db "z80ctrl ZSDOS CALL 5 test suite", 0dh, 0ah, 0
s_setuperr:     db "ERROR: need empty /_BDOSTST exported as B: R/W; setup status ", 0
s_cleanup:      db "ERROR: cleanup /_BDOSTST failed", 0dh, 0ah, 0
s_pass:         db "PASS: ", 0
s_fail:         db "FAIL: ", 0
s_det_l:        db " (", 0
s_summary:      db "Summary: ", 0
s_passed:       db " passed, ", 0
s_failed:       db " failed", 0

nm_vectors:     db "bdos_vectors", 0
nm_allocvec:    db "bdos_allocvec", 0
nm_make_wr:     db "bdos_make_write", 0
nm_open_rd:     db "bdos_open_read", 0
nm_size_rnd:    db "bdos_size_rand", 0
nm_wrrnd_zf:    db "bdos_wrrand_zf", 0
nm_search:      db "bdos_sfirst_snext", 0
nm_rename:      db "bdos_rename", 0
nm_attrib:      db "bdos_attrib", 0
nm_ro_guard:    db "bdos_ro_guard", 0
nm_user:        db "bdos_user_aliases", 0
nm_file_dates: db "zsdos_file_dates", 0
nm_delete:      db "bdos_delete", 0

p_marker:       db "/_BDOSTST/Z8CPROBE.TST", 0
nm_marker:      db "Z8CPROBETST"
p_dir:          db "/_BDOSTST", 0
p_f1:           db "/_BDOSTST/TEST1.BIN", 0
p_f2:           db "/_BDOSTST/TEST2.TXT", 0
p_f3:           db "/_BDOSTST/RENAMED.TXT", 0

nm_t1:          db "TEST1   BIN"
nm_t2:          db "TEST2   TXT"
nm_ren:         db "RENAMED TXT"
nm_wild:        db "TEST???????"

n_pass:         db 0
n_fail:         db 0
bdos_drive:     db 1
fcb_drv:        db 2
found_mask:     db 0

; Scratch RAM immediately after the loaded program.
fcb1:           equ $
dmabuf:         equ fcb1 + 36
fixture_buf:    equ dmabuf
