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

; @file cpntest.asm: Self-checking suite for CP/NET DMA

        org     0feh
        dw      0100h                   ; .prg load/entry address

ramtop: equ     0ffffh

start:
        ld      sp, ramtop
        jp      main

        include "z80ctrl.asm"

; CP/NET DMA helpers for this suite.

; ============================================================================
; CP/NET framing & protocol constants (cpnet.h, cpnet.c, cpmfs.h)
; ============================================================================
CPN_FMT_REQ:    equ     00h
CPN_FMT_RSP:    equ     01h
CPN_SRV_ID:     equ     00h
CPN_DEF_CID:    equ     0feh

CPN_FN_ALLRST:  equ     13
CPN_FN_DRVSET:  equ     14
CPN_FN_OPEN:    equ     15
CPN_FN_CLOSE:   equ     16
CPN_FN_SFIRST:  equ     17
CPN_FN_SNEXT:   equ     18
CPN_FN_DELETE:  equ     19
CPN_FN_READ:    equ     20
CPN_FN_WRITE:   equ     21
CPN_FN_MAKE:    equ     22
CPN_FN_RENAME:  equ     23
CPN_FN_LOGVEC:  equ     24
CPN_FN_ALVEC:   equ     27
CPN_FN_SETRO:   equ     28
CPN_FN_ROVEC:   equ     29
CPN_FN_ATTRIB:  equ     30
CPN_FN_DPB:     equ     31
CPN_FN_RDRAND:  equ     33
CPN_FN_WRRAND:  equ     34
CPN_FN_SIZE:    equ     35
CPN_FN_RANDREC: equ     36
CPN_FN_DRVRST:  equ     37
CPN_FN_WRZF:    equ     40
CPN_FN_LOCK:    equ     42
CPN_FN_UNLOCK:  equ     43
CPN_FN_SPACE:   equ     46
CPN_FN_FLUSH:   equ     48
CPN_FN_LOGIN:   equ     64
CPN_FN_LOGOFF:  equ     65
CPN_FN_SETCOMP: equ     70
CPN_FN_SRVSTAT: equ     71
CPN_FN_FREEBLK: equ     98
CPN_FN_TRUNC:   equ     99
CPN_FN_DIRLBL:  equ     101
CPN_FN_TIMEDAT: equ     102
CPN_FN_GETTIME: equ     105
CPN_FN_NTWKDN:  equ     0feh
CPN_FN_NTWKIN:  equ     0ffh
CPN_BAD_REPLY:  equ     0feh            ; test diagnostic, distinct from "not found"

; ============================================================================
; Core transport
; ============================================================================

; Send cpn_pkt to CP/NET server via Z8C_CMD_CPNSEND (0C0h)
;   OUT: Z set if DMA ran, NZ if magic check failed
cpn_send:
        ld      hl, cpn_pkt
        ld      a, Z8C_CMD_CPNSEND
        jp      z8c_dma_raw

; Receive reply into cpn_pkt via Z8C_CMD_CPNRECV (0C1h)
;   OUT: Z set if DMA ran, NZ if magic check failed
cpn_recv:
        ld      hl, cpn_pkt
        ld      a, Z8C_CMD_CPNRECV
        jp      z8c_dma_raw

; Populate request header, send packet, receive reply, verify FMT==1 & FNC
;   IN:  A = CPN_FN_*, B = siz (payload length - 1), payload in cpn_msg
;   OUT: Z set if valid reply received (else A = CPN_BAD_REPLY, NZ)
cpn_xchg_raw:
        ld      (cpn_req_fn), a
        ld      (cpn_fnc), a
        ld      a, b
        ld      (cpn_siz), a
        xor     a
        ld      (cpn_fmt), a
        ld      (cpn_did), a
        ld      a, (cpn_cid)
        ld      (cpn_sid), a
        call    cpn_send
        jr      nz, cpn_bad_reply
        call    cpn_recv
        jr      nz, cpn_bad_reply
        ld      a, (cpn_fmt)
        cp      CPN_FMT_RSP
        jr      nz, cpn_bad_reply
        ld      a, (cpn_req_fn)
        ld      hl, cpn_fnc
        cp      (hl)
        ret     z
cpn_bad_reply:
        ld      a, CPN_BAD_REPLY
        or      a
        ret

; Exchange packet and return first reply byte in A (Z set iff A == 0)
;   IN:  A = CPN_FN_*, B = siz
;   OUT: A = cpn_msg[0] (CPN_BAD_REPLY on transport error), Z iff A == 0, HL = cpn_msg
cpn_xchg:
        call    cpn_xchg_raw
        ld      hl, cpn_msg
        ret     nz
        ld      a, (hl)
        or      a
        ret

; ============================================================================
; Session & system wrappers
; ============================================================================

; Initialize network session; stores assigned client ID into cpn_cid
cpn_ntwkin:
        xor     a
        ld      (cpn_msg), a
        ld      b, 0
        ld      a, CPN_FN_NTWKIN
        call    cpn_xchg
        ret     nz
        push    af
        ld      a, (cpn_did)
        ld      (cpn_cid), a
        pop     af
        ret

; Shut down network session (send-only; server emits no reply packet)
cpn_ntwkdn:
        xor     a
        ld      (cpn_fmt), a
        ld      (cpn_did), a
        ld      (cpn_siz), a
        ld      (cpn_msg), a
        ld      a, (cpn_cid)
        ld      (cpn_sid), a
        ld      a, CPN_FN_NTWKDN
        ld      (cpn_fnc), a
        jp      cpn_send

cpn_login:
        xor     a
        ld      (cpn_msg), a
        ld      b, 0
        ld      a, CPN_FN_LOGIN
        jr      cpn_xchg

cpn_logoff:
        xor     a
        ld      (cpn_msg), a
        ld      b, 0
        ld      a, CPN_FN_LOGOFF
        jr      cpn_xchg

; Query server status -> Z if valid reply, HL = cpn_msg (cpn_siz == 22)
cpn_srvstat:
        xor     a
        ld      (cpn_msg), a
        ld      b, 0
        ld      a, CPN_FN_SRVSTAT
        call    cpn_xchg_raw
        ld      hl, cpn_msg
        ret

; Query server RTC time -> Z if valid reply, HL = cpn_msg (cpn_siz == 4)
cpn_gettime:
        xor     a
        ld      (cpn_msg), a
        ld      b, 0
        ld      a, CPN_FN_GETTIME
        call    cpn_xchg_raw
        ld      hl, cpn_msg
        ret

cpn_flush:
        xor     a
        ld      (cpn_msg), a
        ld      b, 0
        ld      a, CPN_FN_FLUSH
        jp      cpn_xchg

cpn_freeblk:
        xor     a
        ld      (cpn_msg), a
        ld      b, 0
        ld      a, CPN_FN_FREEBLK
        jp      cpn_xchg

; ============================================================================
; Drive operations
; ============================================================================

cpn_allrst:
        xor     a
        ld      (cpn_msg), a
        ld      b, 0
        ld      a, CPN_FN_ALLRST
        jp      cpn_xchg

; OUT: Z if reply valid, HL = 16-bit vector
cpn_logvec:
        ld      a, CPN_FN_LOGVEC
read_drive_vector:
        ld      b, 0
        call    cpn_xchg_raw
        jr      nz, bad_drive_vector
        ld      a, (cpn_siz)
        cp      1
        jr      nz, bad_drive_vector
        ld      hl, (cpn_msg)
        xor     a
        ret
bad_drive_vector:
        ld      hl, 0
        ld      a, 0ffh
        or      a
        ret

cpn_rovec:
        ld      a, CPN_FN_ROVEC
        jr      read_drive_vector

; Single-byte drive request helper (IN: A = fn, E = drive 0..7)
cpn_drv_u8:
        ld      c, a
        ld      a, e
        ld      (cpn_msg), a
        ld      b, 0
        ld      a, c
        jp      cpn_xchg

cpn_drvset:
        ld      e, a
        ld      a, CPN_FN_DRVSET
        jr      cpn_drv_u8

cpn_setro:
        ld      e, a
        ld      a, CPN_FN_SETRO
        jr      cpn_drv_u8

; Reset drives by 16-bit bitmask (IN: HL = mask)
cpn_drvrst:
        ld      (cpn_msg), hl
        ld      b, 1
        ld      a, CPN_FN_DRVRST
        jp      cpn_xchg

; Drive metadata replies using cpn_xchg_raw (IN: A = drive 0..7 -> Z if reply valid, HL = cpn_msg)
cpn_dpb:
        ld      (cpn_msg), a
        ld      b, 0
        ld      a, CPN_FN_DPB
        call    cpn_xchg_raw
        ld      hl, cpn_msg
        ret

cpn_alvec:
        ld      (cpn_msg), a
        ld      b, 0
        ld      a, CPN_FN_ALVEC
        call    cpn_xchg_raw
        ld      hl, cpn_msg
        ret

cpn_space:
        ld      (cpn_msg), a
        ld      b, 0
        ld      a, CPN_FN_SPACE
        call    cpn_xchg_raw
        ld      hl, cpn_msg
        ret

cpn_dirlbl:
        ld      (cpn_msg), a
        ld      b, 0
        ld      a, CPN_FN_DIRLBL
        call    cpn_xchg_raw
        ld      hl, cpn_msg
        ret

; ============================================================================
; FCB & directory search wrappers
; ============================================================================

; Zero and initialize 36-byte FCB at HL with drive A (1..8) and 11-byte name DE
;   Preserves HL
cpn_fcb_init:
        push    hl
        push    af
        push    de
        push    hl
        ld      b, 36
        xor     a
clear_fcb_byte:
        ld      (hl), a
        inc     hl
        djnz    clear_fcb_byte
        pop     hl
        pop     de
        pop     af
        ld      (hl), a
        inc     hl
        ex      de, hl
        ld      bc, 11
        ldir
        pop     hl
        ret

; Set 16-bit random record DE into FCB+33..35 (preserves HL)
cpn_fcb_rand:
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

; Execute FCB-only CP/NET operation and copy updated FCB back (except DELETE/RENAME)
;   IN:  A = CPN_FN_*, C = user (0), HL = 36-byte FCB
;   OUT: A = status (Z iff 0), HL preserved
cpn_fcb_op:
        push    hl
        push    af
        ld      a, c
        ld      (cpn_msg), a
        ld      de, cpn_msg + 1
        ld      bc, 36
        ldir
        pop     af
        ld      b, 36
        call    cpn_xchg_raw
        pop     hl
        jr      nz, bad_fcb_reply
        ld      a, (cpn_req_fn)
        cp      CPN_FN_DELETE
        jr      z, read_fcb_status
        cp      CPN_FN_RENAME
        jr      z, read_fcb_status
        ld      a, (cpn_siz)
        cp      36
        jr      c, cpn_short_fcb
        push    hl
        ex      de, hl
        ld      hl, cpn_msg + 1
        ld      bc, 36
        ldir
        pop     hl
read_fcb_status:
        ld      a, (cpn_msg)
        or      a
        ret
cpn_short_fcb:
        ld      a, (cpn_msg)            ; a short error reply may omit the FCB
        or      a
        ret     nz
bad_fcb_reply:
        ld      a, CPN_BAD_REPLY
        or      a
        ret

; Execute FCB write operation with 128-byte payload
;   IN:  A = CPN_FN_WRITE/WRRAND/WRZF, C = user, HL = 36-byte FCB, DE = 128B src
;   OUT: A = status (Z iff 0), HL & DE preserved
cpn_fcb_wr:
        push    de
        push    hl
        push    af
        ld      a, c
        ld      (cpn_msg), a
        ld      de, cpn_msg + 1
        ld      bc, 36
        ldir
        pop     af              ; A = cmd
        pop     bc              ; BC = caller FCB (temp)
        pop     hl              ; HL = 128B src (popped after BC)
        push    hl              ; save 128B src
        push    bc              ; save caller FCB
        push    af              ; save cmd
        ld      bc, 128
        ldir                    ; DE already points to cpn_msg + 37
        pop     af
        ld      b, 164          ; 1 + 36 + 128 - 1
        call    cpn_xchg_raw
        pop     hl              ; caller FCB
        pop     de              ; caller src
        jr      nz, bad_fcb_reply
        ld      a, (cpn_siz)
        cp      36
        jr      c, cpn_short_fcb
        push    de
        push    hl
        ex      de, hl
        ld      hl, cpn_msg + 1
        ld      bc, 36
        ldir
        pop     hl
        pop     de
        jr      read_fcb_status

; Execute FCB read operation and copy 128-byte payload on success
;   IN:  A = CPN_FN_READ/RDRAND, C = user, HL = 36-byte FCB, DE = 128B dst
;   OUT: A = status (Z iff 0), HL & DE preserved
cpn_fcb_rd:
        push    de
        push    hl
        push    af
        ld      a, c
        ld      (cpn_msg), a
        ld      de, cpn_msg + 1
        ld      bc, 36
        ldir
        pop     af
        ld      b, 36
        call    cpn_xchg_raw
        pop     hl              ; caller FCB
        pop     de              ; caller dst
        jr      nz, bad_fcb_reply
        ld      a, (cpn_msg)
        or      a
        jr      nz, cpn_rd_fcb
        ld      a, (cpn_siz)
        cp      164
        jr      c, bad_fcb_reply
cpn_rd_fcb:
        ld      a, (cpn_siz)
        cp      36
        jr      c, read_fcb_status      ; a short error reply has no FCB
        push    de
        push    hl
        ex      de, hl
        ld      hl, cpn_msg + 1
        ld      bc, 36
        ldir
        pop     hl
        pop     de
        ld      a, (cpn_msg)
        or      a
        ret     nz
        push    hl
        push    de
        ld      hl, cpn_msg + 37
        ld      bc, 128
        ldir
        pop     de
        pop     hl
        xor     a
        ret

; Search first matching file on drive A (0..7), user C, FCB HL
;   OUT: A = status (Z iff 0), HL = cpn_msg + 1 (32-byte dir_t)
cpn_sfirst:
        ld      (cpn_msg + 0), a
        ld      a, c
        ld      (cpn_msg + 1), a
        ld      de, cpn_msg + 2
        ld      bc, 36
        ldir
        ld      b, 37
        ld      a, CPN_FN_SFIRST
        jr      cpn_search_reply

; Search next matching file on drive A (0..7), user C
;   OUT: A = status (Z iff 0), HL = cpn_msg + 1 (32-byte dir_t)
cpn_snext:
        ld      (cpn_msg + 0), a
        ld      a, c
        ld      (cpn_msg + 1), a
        ld      b, 1
        ld      a, CPN_FN_SNEXT
cpn_search_reply:
        call    cpn_xchg
        ret     nz
        ld      a, (cpn_siz)
        cp      32                      ; status plus a complete directory entry
        jp      nz, bad_fcb_reply
        ld      hl, cpn_msg + 1
        xor     a
        ret

; ============================================================================
; State & 261-byte CP/NET message buffer (cpnet_msg_t)
; ============================================================================
cpn_cid:        db      CPN_DEF_CID
cpn_req_fn:     db      0

cpn_pkt:
cpn_fmt:        db      0               ; +0: 0=req, 1=rsp
cpn_did:        db      0               ; +1: destination node ID
cpn_sid:        db      0               ; +2: source node ID
cpn_fnc:        db      0               ; +3: function code
cpn_siz:        db      0               ; +4: payload bytes - 1
cpn_msg:        ds      256             ; +5..260: payload

; ============================================================================
; Setup, test dispatch, and unconditional cleanup
; ============================================================================
main:
        ld      hl, s_banner
        call    z8c_con_puts

        ; Find first unmounted CP/NET drive 0..7 (A:..H:)
        ld      d, 0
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
        ld      (server_drive), a
        inc     a
        ld      (fcb_drv), a

        ld      hl, p_dir
        call    z8c_fat_mkdir
        jr      nz, setup_err

        ld      a, (server_drive)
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
        ld      hl, t_session
        ld      de, nm_session
        call    run_test

        ld      hl, t_drv_meta
        ld      de, nm_drv_meta
        call    run_test

        ld      hl, t_gettime
        ld      de, nm_gettime
        call    run_test

        ld      hl, t_make_wr
        ld      de, nm_make_wr
        call    run_test

        ld      hl, t_open_rd
        ld      de, nm_open_rd
        call    run_test

        ld      hl, t_rand_tr
        ld      de, nm_rand_tr
        call    run_test

        ld      hl, t_search
        ld      de, nm_search
        call    run_test

        ld      hl, t_rename
        ld      de, nm_rename
        call    run_test

        ld      hl, t_attrib_td
        ld      de, nm_attrib_td
        call    run_test

        ld      hl, t_lock_free
        ld      de, nm_lock_free
        call    run_test

        ld      hl, t_ro_reset
        ld      de, nm_ro_reset
        call    run_test

        ld      hl, t_del_logoff
        ld      de, nm_del_logoff
        call    run_test

        ; Unconditional teardown
        call    cpn_logoff
        call    cpn_ntwkdn
        ld      a, (server_drive)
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
; Test 1: NTWKIN, N_LOGIN, N_GETSRVSTAT
; ============================================================================
t_session:
        call    cpn_ntwkin
        jp      nz, ret_fail
        ld      a, (cpn_did)
        cp      CPN_DEF_CID
        ld      a, 0e1h
        jp      nz, ret_fail

        call    cpn_login
        jp      nz, ret_fail

        call    cpn_srvstat
        jp      nz, ret_fail
        ld      a, (cpn_siz)
        cp      22
        ld      a, 0e2h
        jp      nz, ret_fail
        ld      a, (cpn_msg + 0)
        or      a
        ld      a, 0e3h
        jp      nz, ret_fail
        ld      a, (cpn_msg + 4)
        cp      1
        ld      a, 0e4h
        jp      nz, ret_fail
        ld      a, (cpn_msg + 7)
        cp      CPN_DEF_CID
        ld      a, 0e5h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 2: Drive vectors, DRV_SET, DPB, ALLOCVEC, SPACE, DIRLBL
; ============================================================================
t_drv_meta:
        call    cpn_logvec
        jp      nz, ret_fail
        ld      a, (server_drive)
        call    drv_bit_hl
        or      a
        ld      a, 0e1h
        jp      z, ret_fail

        ld      a, (server_drive)
        call    cpn_drvset
        jp      nz, ret_fail
        ld      a, 8
        call    cpn_drvset
        cp      0ffh
        jp      nz, ret_fail

        ld      a, (server_drive)
        call    cpn_dpb
        jp      nz, ret_fail
        ld      a, (cpn_siz)
        cp      15
        ld      a, 0e2h
        jp      nz, ret_fail
        ld      hl, (cpn_msg + 0)       ; SPT == 64
        ld      de, 64
        or      a
        sbc     hl, de
        ld      a, 0e3h
        jp      nz, ret_fail
        ld      a, (cpn_msg + 2)        ; BSH == 6
        cp      6
        ld      a, 0e4h
        jp      nz, ret_fail
        ld      hl, (cpn_msg + 5)       ; DSM == 1023
        ld      de, 1023
        or      a
        sbc     hl, de
        ld      a, 0e5h
        jp      nz, ret_fail

        ld      a, (server_drive)
        call    cpn_alvec
        jp      nz, ret_fail
        ld      a, (cpn_siz)
        cp      127
        ld      a, 0e6h
        jp      nz, ret_fail
        ld      a, (cpn_msg + 0)
        and     0f0h
        cp      0f0h
        ld      a, 0e7h
        jp      nz, ret_fail

        ld      a, (server_drive)
        call    cpn_space
        jp      nz, ret_fail
        ld      a, (cpn_siz)
        cp      2
        ld      a, 0e8h
        jp      nz, ret_fail
        ld      a, (cpn_msg + 0)
        ld      hl, cpn_msg + 1
        or      (hl)
        inc     hl
        or      (hl)
        ld      a, 0e9h
        jp      z, ret_fail

        ld      a, (server_drive)
        call    cpn_dirlbl
        jp      nz, ret_fail
        ld      a, (cpn_msg + 0)
        cp      21h
        ld      a, 0eah
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 3: S_GETTIME (CP/NET 3 server time)
; ============================================================================
t_gettime:
        call    cpn_gettime
        jp      nz, ret_fail
        ld      a, (cpn_siz)
        cp      4
        ld      a, 0e1h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 4: F_MAKE, F_WRITE (2 records), F_FLUSH, F_CLOSE
; ============================================================================
t_make_wr:
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_f1
        call    cpn_fcb_init
        ld      a, CPN_FN_MAKE
        ld      c, 0
        call    cpn_fcb_op
        jp      nz, ret_fail

        ld      a, 55h
        call    fill_buf
        ld      hl, fcb1
        ld      de, iobuf
        ld      c, 0
        ld      a, CPN_FN_WRITE
        call    cpn_fcb_wr
        jp      nz, ret_fail

        ld      a, 0aah
        call    fill_buf
        ld      hl, fcb1
        ld      de, iobuf
        ld      c, 0
        ld      a, CPN_FN_WRITE
        call    cpn_fcb_wr
        jp      nz, ret_fail

        call    cpn_flush
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      c, 0
        ld      a, CPN_FN_CLOSE
        call    cpn_fcb_op
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 5: F_OPEN, F_READ (2 records + EOF), F_CLOSE
; ============================================================================
t_open_rd:
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_f1
        call    cpn_fcb_init
        ld      c, 0
        ld      a, CPN_FN_OPEN
        call    cpn_fcb_op
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      de, iobuf
        ld      c, 0
        ld      a, CPN_FN_READ
        call    cpn_fcb_rd
        jp      nz, ret_fail
        ld      a, 55h
        call    check_buf
        ld      a, 0e1h
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      de, iobuf
        ld      c, 0
        ld      a, CPN_FN_READ
        call    cpn_fcb_rd
        jp      nz, ret_fail
        ld      a, 0aah
        call    check_buf
        ld      a, 0e2h
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      de, iobuf
        ld      c, 0
        ld      a, CPN_FN_READ
        call    cpn_fcb_rd
        cp      1                       ; EOF
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      c, 0
        ld      a, CPN_FN_CLOSE
        call    cpn_fcb_op
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 6: F_SIZE, F_WRITERAND, F_WRITEZF, F_READRAND, F_RANDREC, F_TRUNC
; ============================================================================
t_rand_tr:
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_f1
        call    cpn_fcb_init
        ld      c, 0
        ld      a, CPN_FN_SIZE
        call    cpn_fcb_op
        jp      nz, ret_fail
        ld      a, (fcb1 + 33)
        cp      2
        ld      a, 0e1h
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      c, 0
        ld      a, CPN_FN_OPEN
        call    cpn_fcb_op
        jp      nz, ret_fail

        ld      a, 33h
        call    fill_buf
        ld      hl, fcb1
        ld      de, 4
        call    cpn_fcb_rand
        ld      de, iobuf
        ld      c, 0
        ld      a, CPN_FN_WRRAND
        call    cpn_fcb_wr
        jp      nz, ret_fail

        ld      a, 77h
        call    fill_buf
        ld      hl, fcb1
        ld      de, 5
        call    cpn_fcb_rand
        ld      de, iobuf
        ld      c, 0
        ld      a, CPN_FN_WRZF
        call    cpn_fcb_wr
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      de, 4
        call    cpn_fcb_rand
        ld      de, iobuf
        ld      c, 0
        ld      a, CPN_FN_RDRAND
        call    cpn_fcb_rd
        jp      nz, ret_fail
        ld      a, 33h
        call    check_buf
        ld      a, 0e2h
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      de, 5
        call    cpn_fcb_rand
        ld      de, iobuf
        ld      c, 0
        ld      a, CPN_FN_RDRAND
        call    cpn_fcb_rd
        jp      nz, ret_fail
        ld      a, 77h
        call    check_buf
        ld      a, 0e3h
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      c, 0
        ld      a, CPN_FN_RANDREC
        call    cpn_fcb_op
        jp      nz, ret_fail
        ld      a, (fcb1 + 33)
        cp      5
        ld      a, 0e4h
        jp      nz, ret_fail

        ; Truncate file back to 2 records (256 bytes)
        ld      hl, fcb1
        ld      de, 2
        call    cpn_fcb_rand
        ld      c, 0
        ld      a, CPN_FN_TRUNC
        call    cpn_fcb_op
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      c, 0
        ld      a, CPN_FN_CLOSE
        call    cpn_fcb_op
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_f1
        call    cpn_fcb_init
        ld      c, 0
        ld      a, CPN_FN_SIZE
        call    cpn_fcb_op
        jp      nz, ret_fail
        ld      a, (fcb1 + 33)
        cp      2
        ld      a, 0e5h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 7: F_SFIRST / F_SNEXT remote wildcard search
; ============================================================================
t_search:
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_f2
        call    cpn_fcb_init
        ld      c, 0
        ld      a, CPN_FN_MAKE
        call    cpn_fcb_op
        jp      nz, ret_fail
        ld      hl, fcb1
        ld      c, 0
        ld      a, CPN_FN_CLOSE
        call    cpn_fcb_op
        jp      nz, ret_fail

        xor     a
        ld      (found_mask), a
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_wild
        call    cpn_fcb_init
        ld      a, (server_drive)
        ld      c, 0
        call    cpn_sfirst
        jp      nz, ret_fail
        call    record_match
        jr      nz, bad_search_match

search_next_match:
        ld      a, (server_drive)
        ld      c, 0
        call    cpn_snext
        cp      0ffh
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
        ld      de, nm_f2
        call    cpn_fcb_init
        ld      hl, nm_ren
        ld      de, fcb1 + 17
        ld      bc, 11
        ldir
        ld      hl, fcb1
        ld      c, 0
        ld      a, CPN_FN_RENAME
        call    cpn_fcb_op
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_f2
        call    cpn_fcb_init
        ld      c, 0
        ld      a, CPN_FN_OPEN
        call    cpn_fcb_op
        cp      0ffh
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_ren
        call    cpn_fcb_init
        ld      c, 0
        ld      a, CPN_FN_OPEN
        call    cpn_fcb_op
        jp      nz, ret_fail
        ld      hl, fcb1
        ld      c, 0
        ld      a, CPN_FN_CLOSE
        call    cpn_fcb_op
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 9: F_TIMEDATE and F_ATTRIB set/verify/clear
; ============================================================================
t_attrib_td:
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_ren
        call    cpn_fcb_init
        ; Poison the update stamp to detect a reply that just echoes the FCB.
        ld      de, 0ffffh
        ld      (fcb1 + 28), de
        ld      (fcb1 + 30), de
        ld      c, 0
        ld      a, CPN_FN_TIMEDAT
        call    cpn_fcb_op
        jp      nz, ret_fail
        ld      hl, p_f3
        ld      de, iobuf
        call    z8c_fat_stat
        jp      nz, ret_fail
        call    check_stamp
        ld      a, 0e3h
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_ren
        call    cpn_fcb_init
        ld      hl, fcb1 + 9
        set     7, (hl)
        ld      hl, fcb1
        ld      c, 0
        ld      a, CPN_FN_ATTRIB
        call    cpn_fcb_op
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_ren
        call    cpn_fcb_init
        ld      a, (server_drive)
        ld      c, 0
        call    cpn_sfirst
        jp      nz, ret_fail
        ld      bc, 9
        add     hl, bc
        ld      a, (hl)
        and     80h
        ld      a, 0e1h
        jp      z, ret_fail

        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_ren
        call    cpn_fcb_init
        ld      c, 0
        ld      a, CPN_FN_ATTRIB
        call    cpn_fcb_op
        jp      nz, ret_fail

        ld      a, (server_drive)
        ld      c, 0
        ld      hl, fcb1
        call    cpn_sfirst
        jp      nz, ret_fail
        ld      bc, 9
        add     hl, bc
        ld      a, (hl)
        and     80h
        ld      a, 0e2h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 10: F_LOCK, F_UNLOCK, F_FREEBLK
; ============================================================================
t_lock_free:
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_ren
        call    cpn_fcb_init
        ld      c, 0
        ld      a, CPN_FN_LOCK
        call    cpn_fcb_op
        jp      nz, ret_fail
        ld      a, (cpn_siz)
        cp      36
        ld      a, 0e1h
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      c, 0
        ld      a, CPN_FN_UNLOCK
        call    cpn_fcb_op
        jp      nz, ret_fail
        ld      a, (cpn_siz)
        cp      36
        ld      a, 0e2h
        jp      nz, ret_fail

        call    cpn_freeblk
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 11: DRV_SETRO write block and DRV_RESET clear
; ============================================================================
t_ro_reset:
        ld      a, (server_drive)
        call    cpn_setro
        jp      nz, ret_fail

        call    cpn_rovec
        jp      nz, ret_fail
        ld      a, (server_drive)
        call    drv_bit_hl
        or      a
        ld      a, 0e1h
        jp      z, ret_fail

        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_ren
        call    cpn_fcb_init
        ld      c, 0
        ld      a, CPN_FN_DELETE
        call    cpn_fcb_op
        cp      0ffh
        jp      nz, clear_read_only_on_failure

        ld      a, (server_drive)
        call    make_mask
        ld      l, a
        ld      h, 0
        call    cpn_drvrst
        jp      nz, ret_fail

        call    cpn_rovec
        jp      nz, ret_fail
        ld      a, (server_drive)
        call    drv_bit_hl
        or      a
        ld      a, 0e2h
        jp      nz, ret_fail
        ld      hl, fcb1
        ld      c, 0
        ld      a, CPN_FN_OPEN
        call    cpn_fcb_op
        jp      nz, ret_fail
        ld      c, 0
        ld      a, CPN_FN_CLOSE
        call    cpn_fcb_op
        jp      nz, ret_fail
        jp      ret_pass

clear_read_only_on_failure:
        push    af
        ld      a, (server_drive)
        call    make_mask
        ld      l, a
        ld      h, 0
        call    cpn_drvrst
        pop     af
        jp      ret_fail

; ============================================================================
; Test 12: F_DELETE + N_LOGOFF
; ============================================================================
t_del_logoff:
        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_f1
        call    cpn_fcb_init
        ld      c, 0
        ld      a, CPN_FN_DELETE
        call    cpn_fcb_op
        jp      nz, ret_fail

        ld      hl, fcb1
        ld      a, (fcb_drv)
        ld      de, nm_ren
        call    cpn_fcb_init
        ld      c, 0
        ld      a, CPN_FN_DELETE
        call    cpn_fcb_op
        jp      nz, ret_fail

        ; Independently check deletion before native FatFs teardown.
        ld      hl, p_f1
        ld      de, 0
        call    z8c_fat_stat
        cp      FR_NO_FILE
        jp      nz, ret_fail
        ld      hl, p_f3
        ld      de, 0
        call    z8c_fat_stat
        cp      FR_NO_FILE
        jp      nz, ret_fail
        call    cpn_logoff
        jp      nz, ret_fail

        call    cpn_srvstat
        jp      nz, ret_fail
        ld      a, (cpn_msg + 4)
        or      a
        ld      a, 0e1h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Helpers
; ============================================================================
make_mask:
        or      a
        ld      b, a
        ld      a, 1
        ret     z
shift_drive_mask:
        add     a, a
        djnz    shift_drive_mask
        ret

drv_bit_hl:
        call    make_mask
        and     l
        ret

fill_buf:
        ld      hl, iobuf
        ld      b, 128
fill_buffer_byte:
        ld      (hl), a
        inc     hl
        djnz    fill_buffer_byte
        ret

check_buf:
        ld      hl, iobuf
        ld      b, 128
compare_buffer_byte:
        cp      (hl)
        ret     nz
        inc     hl
        djnz    compare_buffer_byte
        xor     a
        ret

; Compare the CP/M update stamp against the independent FatFs stat record.
; FAT stores a calendar date, CP/M counts days starting at 1 on 1978-01-01.
check_stamp:
        ld      hl, (iobuf + 4)
        ld      a, l
        and     31
        jr      z, stamp_undated
        ld      c, a                    ; day of month
        ld      a, h
        srl     a
        ld      b, a                    ; years since 1980
        add     hl, hl
        add     hl, hl
        add     hl, hl
        ld      a, h
        and     15
        dec     a
        cp      12
        jr      nc, stamp_undated
        ld      e, a                    ; months before this one
        ld      hl, month_days
        ld      a, b
        call    stamp_leap
        jr      nz, stamp_month
        ld      hl, leap_month_days
stamp_month:
        ld      a, e
        or      a
        ld      de, 730                 ; days in 1978 and 1979
        jr      z, stamp_day
stamp_month_loop:
        push    af
        ld      a, e
        add     a, (hl)
        ld      e, a
        jr      nc, stamp_next_month
        inc     d
stamp_next_month:
        inc     hl
        pop     af
        dec     a
        jr      nz, stamp_month_loop
stamp_day:
        ld      a, (hl)
        cp      c
        jr      c, stamp_undated
        ld      h, 0
        ld      l, c
        add     hl, de
        ld      de, 365
        ld      a, b
        or      a
        jr      z, stamp_compare
stamp_year_loop:
        dec     b
        add     hl, de
        ld      a, b
        call    stamp_leap
        jr      nz, stamp_next_year
        inc     hl
stamp_next_year:
        ld      a, b
        or      a
        jr      nz, stamp_year_loop
stamp_compare:
        ld      de, (fcb1 + 28)
        or      a
        sbc     hl, de
        ret     nz
        ld      hl, (iobuf + 6)         ; FAT time = hhhhhmmmmmmsssss
        ld      a, h
        rrca
        rrca
        rrca
        and     31
        cp      24
        call    stamp_bcd
        ld      de, fcb1 + 30
        ld      c, a
        ld      a, (de)
        cp      c
        ret     nz
        add     hl, hl
        add     hl, hl
        add     hl, hl
        ld      a, h
        and     63
        cp      60
        call    stamp_bcd
        ld      hl, fcb1 + 31
        cp      (hl)
        ret
stamp_undated:
        ld      hl, (fcb1 + 28)
        ld      de, (fcb1 + 30)
        ld      a, h
        or      l
        or      d
        or      e
        ret
stamp_leap:                             ; Z for a leap year in 1980..2107
        cp      120                     ; 2100 is the only century exception
        jr      nz, stamp_mod4
        or      a
        ret
stamp_mod4:
        and     3
        ret
stamp_bcd:                              ; carry = valid binary hour or minute
        jr      c, stamp_valid_time
        xor     a
        ret
stamp_valid_time:
        ld      c, 0
stamp_tens:
        cp      10
        jr      c, stamp_units
        sub     10
        inc     c
        jr      stamp_tens
stamp_units:
        ld      b, a
        ld      a, c
        rlca
        rlca
        rlca
        rlca
        or      b
        ret
month_days:      db 31,28,31,30,31,30,31,31,30,31,30,31
leap_month_days: db 31,29,31,30,31,30,31,31,30,31,30,31

; Match 32B dir_t at HL (+1..11) against nm_f1 / nm_f2
record_match:
        inc     hl                      ; HL -> dir_t.fn[0]
        push    hl
        ld      de, nm_f1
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
        ld      de, nm_f2
        call    cmp11
        ret     nz
        ld      hl, found_mask
        bit     1, (hl)
        ret     nz
        set     1, (hl)
        xor     a
        ret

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
s_banner:       db "z80ctrl CP/NET DMA test suite", 0dh, 0ah, 0
s_nodrv:        db "ERROR: no unmounted CP/NET drive A:-H:", 0dh, 0ah, 0
s_setuperr:     db "ERROR: setup /_CPNTST failed with status ", 0
s_cleanup:      db "ERROR: cleanup /_CPNTST failed", 0dh, 0ah, 0
s_pass:         db "PASS: ", 0
s_fail:         db "FAIL: ", 0
s_det_l:        db " (", 0
s_summary:      db "Summary: ", 0
s_passed:       db " passed, ", 0
s_failed:       db " failed", 0

nm_session:     db "cpn_session", 0
nm_drv_meta:    db "cpn_drv_meta", 0
nm_gettime:     db "cpn_gettime", 0
nm_make_wr:     db "cpn_make_write", 0
nm_open_rd:     db "cpn_open_read", 0
nm_rand_tr:     db "cpn_rand_trunc", 0
nm_search:      db "cpn_search", 0
nm_rename:      db "cpn_rename", 0
nm_attrib_td:   db "cpn_attrib_td", 0
nm_lock_free:   db "cpn_lock_free", 0
nm_ro_reset:    db "cpn_ro_reset", 0
nm_del_logoff:  db "cpn_del_logoff", 0

p_dir:          db "/_CPNTST", 0
p_f1:           db "/_CPNTST/CPNF1.DAT", 0
p_f2:           db "/_CPNTST/CPNF2.TXT", 0
p_f3:           db "/_CPNTST/CPNREN.TXT", 0

nm_f1:          db "CPNF1   DAT"
nm_f2:          db "CPNF2   TXT"
nm_ren:         db "CPNREN  TXT"
nm_wild:        db "CPNF???????"

n_pass:         db 0
n_fail:         db 0
server_drive:   db 0
fcb_drv:        db 0
found_mask:     db 0

; Scratch RAM immediately after the loaded program.
fcb1:           equ $
iobuf:          equ fcb1 + 36
