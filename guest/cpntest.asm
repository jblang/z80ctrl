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

; Exercise the exported-drive BDOS mailbox on a disposable share A.
        org     0fah
        db      Z8C_PRG_MAGIC, Z8C_PRG_BANKS
        dw      0100h, 0
        ld      sp,Z8C_STACK
        call    z8c_dma_require
        jp      main

        include "z80ctrl.asm"
        include "test_fixture.asm"

; Native FAT calls in check_fixture also use FEF0h. Rebuild all input fields.
submit:
        push    af
        ld      a,51h
        out     (05h),a
        ld      a,e
        out     (06h),a
        ld      a,d
        out     (06h),a
        ld      a,52h
        out     (05h),a
        ld      hl,record
        ld      a,l
        out     (06h),a
        ld      a,h
        out     (06h),a
        pop     af
        cp      20
        jr      z,submit_read
        cp      21
        jr      z,submit_write
        ld      b,a
        ld      a,50h
        out     (05h),a
        ld      a,b
        out     (06h),a
        xor     a
        out     (06h),a
        out     (06h),a
        jr      submit_result
submit_read:
        ld      a,54h
        jr      submit_record
submit_write:
        ld      a,55h
submit_record:
        out     (05h),a
submit_result:
        in      a,(06h)
        or      a
        ret

marker_open:
        ld      de,marker
        ld      a,15
        jp      submit
marker_close:
        ld      de,marker
        ld      a,16
        jp      submit
check_marker_status:
        cp      0ffh
        ret

main:
        ld      a,01h                   ; SYSINFO
        out     (05h),a
        in      a,(06h)
        in      a,(06h)
        in      a,(06h)
        in      a,(06h)
        and     04h                     ; FEAT_CPNET_FAT
        jp      z,failed
        call    check_fixture
        jp      nz,failed
        ld      a,22                    ; Create only after verifying the export.
        call    fileop
        jp      nz,failed
        ld      hl,record
        ld      b,128
fill:
        ld      (hl),b
        inc     hl
        djnz    fill
        ld      a,21
        call    fileop
        jr      nz,cleanup
        ld      a,16
        call    fileop
        jr      nz,cleanup
        xor     a
        ld      (file+32),a
        ld      a,15
        call    fileop
        jr      nz,cleanup
        ld      hl,record
        ld      b,128
clear_record:
        ld      (hl),0
        inc     hl
        djnz    clear_record
        ld      a,20
        call    fileop
        jr      nz,cleanup
        ld      hl,record
        ld      b,128
compare:
        ld      a,(hl)
        cp      b
        jr      nz,cleanup
        inc     hl
        djnz    compare
        ld      a,20
        call    fileop
        cp      1                       ; EOF after the first record
cleanup:
        push    af
        ld      a,16
        call    fileop
        push    af
        ld      a,19
        call    fileop
        jr      nz,failed
        pop     af
        jr      nz,failed
        pop     af
        jr      nz,failed
        ld      hl,passed
        jr      report
failed:
        ld      hl,error
report:
        call    z8c_con_puts
        halt
fileop:
        ld      de,file
        jp      submit

marker: db      1,"Z8CPROBETST"
        ds      24
file:   db      1,"CPNF1   DAT"
        ds      24
p_marker: db    "/_CPNTST/Z8CPROBE.TST",0
p_dir:  db      "/_CPNTST",0
fixture_buf:
record: ds      128
passed: db      "CPNTEST PASS",13,10,0
error:  db      "CPNTEST FAIL (requires empty /_CPNTST shared as A)",13,10,0
