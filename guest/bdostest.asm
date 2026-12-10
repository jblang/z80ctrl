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

; @file bdostest.asm: Self-checking suite for FAT-backed BDOS DMA

        org     0feh
        dw      0100h                   ; .prg load/entry address

ramtop: equ     0ffffh

start:
        ld      sp, ramtop
        jp      main

        include "z80ctrl.asm"

; ============================================================================
; BDOS function codes (firmware/lib/emulation/cpmfs.h)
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

; Initialize BDOS mailbox defaults (rodsk=0, curdrv=0, usernum=0, dma=0080h)
bdos_init:
        xor     a
        ld      (bdos_mb + 0), a
        ld      (bdos_mb + 1), a
        ld      (bdos_mb + 8), a
        ld      (bdos_mb + 9), a
        ld      hl, 0
        ld      (bdos_mb + 2), hl
        ld      (bdos_mb + 6), hl
        ld      hl, 0080h
        ld      (bdos_mb + 4), hl
        ret

; Set BDOS DMA transfer address (IN: HL = address)
bdos_set_dma:
        ld      (bdos_mb + 4), hl
        ret

; Set current BDOS drive 0..7 (IN: A = drive)
bdos_set_drv:
        ld      (bdos_mb + 8), a
        ret

; Set current BDOS user 0..15 (IN: A = user)
bdos_set_user:
        ld      (bdos_mb + 9), a
        ret

; Set BDOS read-only drive bitmask (IN: A = rodsk bits 0..7)
bdos_set_ro:
        ld      (bdos_mb + 1), a
        ret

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
; Core BDOS DMA dispatch & function wrappers
; ============================================================================

; Execute BDOS call via port 0x07 (Z8C_CMD_BDOS = 50h)
;   IN:  A = BDOS_FN_*, DE = DE parameter
;   OUT: HL = 16-bit ret (bdos_mb+6), A = L, Z set iff L == 0
bdos_call:
        ld      (bdos_mb + 0), a
        ld      (bdos_mb + 2), de
        ld      hl, bdos_mb
        ld      a, Z8C_CMD_BDOS
        call    z8c_dma_raw
        jr      z, read_bdos_result
        ld      hl, 0ffffh
        ld      a, 0ffh
        or      a
        ret
read_bdos_result:
        ld      hl, (bdos_mb + 6)
        ld      a, l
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

; IN: DE = 128-byte ALV destination buffer
bdos_alvec:
        ld      a, BDOS_FN_ALVEC
        jr      bdos_call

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

; IN: DE = drive mask (not currently used to mutate rovec on server)
bdos_drvrst:
        ld      a, BDOS_FN_DRVRST
        jp      bdos_call

; 10-byte BDOS DMA mailbox (firmware/lib/emulation/bdos.h)
bdos_mb:
        ds      10

; ============================================================================
; Setup, test dispatch, and unconditional cleanup
; ============================================================================
main:
        ld      hl, s_banner
        call    z8c_con_puts

        ; Find first unmounted CP/NET drive 1..7 (B:..H:)
        ld      d, 1
find_drv:
        ld      a, d
        ld      b, 0
        ld      hl, 0
        push    de
        call    z8c_net_info
        pop     de
        jr      nz, setup_err
        ld      a, (z8c_mb + 2)
        and     Z8C_NET_MOUNTED
        jr      z, have_drv
        inc     d
        ld      a, d
        cp      8
        jr      c, find_drv
no_drv:
        ld      hl, s_nodrv
        call    z8c_con_puts
        halt

have_drv:
        ld      a, d
        ld      (bdos_drive), a
        inc     a
        ld      (fcb_drv), a

        ld      hl, p_dir
        call    z8c_fat_mkdir
        jr      nz, setup_err

        ld      a, (bdos_drive)
        ld      b, 0                    ; R/W mount
        ld      hl, p_dir
        call    z8c_net_mount
        jr      z, setup_ok
        push    af
        ld      hl, p_dir
        call    z8c_fat_unlink
        call    nz, cleanup_err
        pop     af
setup_err:
        push    af
        ld      hl, s_setuperr
        call    z8c_con_puts
        pop     af
        call    print_hex_byte
        call    z8c_con_crlf
        halt

setup_ok:
        call    bdos_init
        ld      a, (bdos_drive)
        call    bdos_set_drv
        ld      hl, dmabuf
        call    bdos_set_dma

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

        ld      hl, t_delete
        ld      de, nm_delete
        call    run_test

        ; Unconditional teardown
        xor     a
        call    bdos_set_ro
        xor     a
        call    bdos_set_user
        call    bdos_allrst
        ld      a, (bdos_drive)
        ld      b, Z8C_NET_UNMOUNT
        ld      hl, 0
        call    z8c_net_mount
        jr      nz, teardown_err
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
        halt

fat_cleanup:
        ld      hl, p_f3
        call    z8c_fat_unlink
        ld      hl, p_f2
        call    z8c_fat_unlink
        ld      hl, p_f1
        call    z8c_fat_unlink
        ld      hl, p_dir
        jp      z8c_fat_unlink

cleanup_err:
        ld      hl, s_cleanup
        jp      z8c_con_puts

; ============================================================================
; Test runner
; ============================================================================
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
        ld      a, 8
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
        ld      de, alvbuf
        call    bdos_alvec
        jp      nz, ret_fail
        ld      a, (alvbuf)
        and     0f0h
        cp      0f0h
        ld      a, 0e1h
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
        cp      6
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
        jp      nz, ret_fail
        call    record_match
        jr      nz, bad_search_match

search_next_match:
        call    bdos_snext
        cp      BDOS_ERR
        jr      z, check_search_matches
        or      a
        jp      nz, ret_fail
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
        jp      nz, ret_fail
        ld      a, (dmabuf + 9)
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
        jp      nz, ret_fail
        ld      a, (dmabuf + 9)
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
        push    af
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
; Test 11: usernum filtering & wildcard dr='?' search
; ============================================================================
t_user:
        ld      a, 1
        call    bdos_set_user
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_ren
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_open
        cp      BDOS_ERR
        jr      nz, restore_user_on_failure

        ld      hl, fcb1
        ld      a, '?'
        ld      de, nm_ren
        call    bdos_fcb_init
        ex      de, hl
        call    bdos_sfirst
        push    af
        xor     a
        call    bdos_set_user
        pop     af
        jp      nz, ret_fail
        jp      ret_pass

restore_user_on_failure:
        push    af
        xor     a
        call    bdos_set_user
        pop     af
        jp      ret_fail

; ============================================================================
; Test 12: F_DELETE + DRV_ALLRESET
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

; Match dmabuf+1..11 (masking high attrib bits) against nm_t1 / nm_t2
record_match:
        ld      hl, dmabuf + 1
        ld      de, nm_t1
        call    cmp11
        jr      nz, rm_try2
        ld      hl, found_mask
        bit     0, (hl)
        ret     nz                      ; duplicate entry
        set     0, (hl)
        xor     a
        ret
rm_try2:
        ld      hl, dmabuf + 1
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
        add     a, c
        push    af
        ld      a, d
        cp      '0'
        jr      nz, emit_decimal_digit
        bit     0, b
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
s_banner:       db "z80ctrl BDOS DMA test suite", 0dh, 0ah, 0
s_nodrv:        db "ERROR: no unmounted CP/NET drive B:-H:", 0dh, 0ah, 0
s_setuperr:     db "ERROR: setup /_BDOSTST failed with status ", 0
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
nm_user:        db "bdos_user_filter", 0
nm_delete:      db "bdos_delete", 0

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
bdos_drive:     db 0
fcb_drv:        db 0
found_mask:     db 0

; Scratch RAM immediately after the loaded program.
fcb1:           equ $
dmabuf:         equ fcb1 + 36
alvbuf:         equ dmabuf + 128
