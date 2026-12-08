; z80ctrl (https://github.com/jblang/z80ctrl)
; Copyright 2026 J.B. Langston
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

; @file z8ctest.asm: Self-checking suite for z80ctrl DMA and byte-I/O channels

        org     0feh
        dw      0100h                   ; .prg load/entry address

ramtop: equ     0ffffh

start:
        ld      sp, ramtop
        jp      main

        include "z80ctrl.asm"

; ============================================================================
; Test runner
; ============================================================================
main:
        ld      hl, s_banner
        call    z8c_con_puts

        ld      hl, t_dma_probe
        ld      de, nm_dma_probe
        call    run_test

        ld      hl, t_sys_info
        ld      de, nm_sys_info
        call    run_test

        ld      hl, t_clkdiv
        ld      de, nm_clkdiv
        call    run_test

        ld      hl, t_prg_args
        ld      de, nm_prg_args
        call    run_test

        ld      hl, t_timer_50hz
        ld      de, nm_timer_50hz
        call    run_test

        ld      hl, t_chan_def
        ld      de, nm_chan_def
        call    run_test

        ld      hl, t_chan_guard
        ld      de, nm_chan_guard
        call    run_test

        ld      hl, t_chan_acia
        ld      de, nm_chan_acia
        call    run_test

        ld      hl, t_altair
        ld      de, nm_altair
        call    run_test

        ld      hl, t_fat_io
        ld      de, nm_fat_io
        call    run_test

        ld      hl, t_chan_fat
        ld      de, nm_chan_fat
        call    run_test

        ld      hl, t_net_mount
        ld      de, nm_net_mount
        call    run_test

        ld      hl, t_rtc_nvram
        ld      de, nm_rtc_nvram
        call    run_test

        ld      hl, t_iox
        ld      de, nm_iox
        call    run_test

        ld      hl, t_disk_info
        ld      de, nm_disk_info
        call    run_test

        ld      hl, t_block_read
        ld      de, nm_block_read
        call    run_test

        ; Print summary
        ld      hl, s_summary
        call    z8c_con_puts
        ld      a, (n_pass)
        call    prdec8
        ld      hl, s_passed
        call    z8c_con_puts
        ld      a, (n_fail)
        call    prdec8
        ld      hl, s_failed
        call    z8c_con_puts
        ld      a, (n_skip)
        call    prdec8
        ld      hl, s_skipped
        call    z8c_con_puts
        call    z8c_con_crlf
        halt

; Execute test function HL with name string DE
;   Test returns: B = 0 (PASS), B = 1 (FAIL, A = detail), B = 2 (SKIP)
run_test:
        push    de
        call    call_hl
        pop     de
        ld      c, a                    ; save failure detail byte
        ld      a, b
        or      a
        jr      z, rt_pass
        cp      2
        jr      z, rt_skip

        ld      hl, n_fail
        inc     (hl)
        ld      hl, s_fail
        call    z8c_con_puts
        ex      de, hl
        call    z8c_con_puts
        ld      hl, s_det_l
        call    z8c_con_puts
        ld      a, c
        call    prhex8
        ld      a, ')'
        call    z8c_con_putc
        jp      z8c_con_crlf

rt_pass:
        ld      hl, n_pass
        inc     (hl)
        ld      hl, s_pass
        call    z8c_con_puts
        ex      de, hl
        call    z8c_con_puts
        jp      z8c_con_crlf

rt_skip:
        ld      hl, n_skip
        inc     (hl)
        ld      hl, s_skip
        call    z8c_con_puts
        ex      de, hl
        call    z8c_con_puts
        jp      z8c_con_crlf

call_hl:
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

; ============================================================================
; Test 1: Port 0x07 magic probe
; ============================================================================
t_dma_probe:
        call    z8c_dma_probe
        jr      z, ret_pass
        jp      ret_fail

; ============================================================================
; Test 2: SYS_INFO fields
; ============================================================================
t_sys_info:
        call    z8c_sys_info
        jr      nz, ret_fail
        ld      a, (z8c_mb + 1)         ; features
        ld      (sv_feat), a
        and     17h                     ; CLKDIV | UART | TIMER | FAT
        cp      17h
        ld      a, 0e1h
        jr      nz, ret_fail
        ld      a, (z8c_mb + 2)         ; clkdiv >= 2
        cp      2
        ld      a, 0e2h
        jr      c, ret_fail
        ld      a, (z8c_mb + 3)         ; base_clkdiv >= 2
        cp      2
        ld      a, 0e3h
        jr      c, ret_fail
        ld      hl, (z8c_mb + 4)        ; cpukhz != 0
        ld      a, h
        or      l
        ld      a, 0e4h
        jr      z, ret_fail
        jr      ret_pass

; ============================================================================
; Test 3: Clock divider change, rejection of 1, and unconditional restore
; ============================================================================
t_clkdiv:
        call    z8c_sys_info
        jr      nz, ret_fail
        ld      a, (z8c_mb + 2)
        ld      (sv_clkdiv), a
        ; Use two distinct, slow rates, independent of the starting divider.
        ld      a, 64
        call    z8c_sys_clkdiv
        jr      nz, cd_restore_fail
        ld      a, (z8c_mb + 2)
        cp      64
        ld      a, 0e1h
        jr      nz, cd_restore_fail
        ld      hl, (z8c_mb + 4)
        ld      (sv_khz), hl

        ld      a, 128
        call    z8c_sys_clkdiv
        jr      nz, cd_restore_fail
        ld      a, (z8c_mb + 2)
        cp      128
        ld      a, 0e1h
        jr      nz, cd_restore_fail
        ld      hl, (z8c_mb + 4)        ; new cpukhz < orig cpukhz
        ld      de, (sv_khz)
        or      a
        sbc     hl, de
        ld      a, 0e2h
        jr      nc, cd_restore_fail

        ; Reject clkdiv = 1 with Z8C_ST_RANGE
        ld      a, 1
        call    z8c_sys_clkdiv
        cp      Z8C_ST_RANGE
        jr      nz, cd_restore_fail

        ; Restore original clkdiv
        ld      a, (sv_clkdiv)
        call    z8c_sys_clkdiv
        jp      nz, ret_fail
        ld      a, (sv_clkdiv)
        ld      hl, z8c_mb + 2
        cp      (hl)
        ld      a, 0e3h
        jp      nz, ret_fail
        jp      ret_pass

cd_restore_fail:
        push    af
        ld      a, (sv_clkdiv)
        call    z8c_sys_clkdiv
        pop     af
        jp      ret_fail

; ============================================================================
; Test 4: .PRG CLI argument retrieval and maxlen boundary
; ============================================================================
t_prg_args:
        ld      hl, tbuf
        ld      de, 128
        call    z8c_sys_args
        jp      nz, ret_fail
        ld      a, b                    ; argc >= 1
        or      a
        ld      a, 0e1h
        jp      z, ret_fail
        ld      a, (tbuf)               ; argv[0] non-empty
        or      a
        ld      a, 0e2h
        jp      z, ret_fail
        ld      hl, (z8c_mb + 6)        ; total_len >= 2
        ld      de, 2
        or      a
        sbc     hl, de
        ld      a, 0e3h
        jp      c, ret_fail

        ; maxlen = 1 must return Z8C_ST_RANGE
        ld      hl, tbuf
        ld      de, 1
        call    z8c_sys_args
        cp      Z8C_ST_RANGE
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 5: 50 Hz system timer tick advance and SET/GET roundtrip
; ============================================================================
t_timer_50hz:
        call    z8c_tmr_get
        jp      nz, ret_fail
        ld      a, (z8c_mb + 2)
        cp      Z8C_TMR_FREQ
        ld      a, 0e1h
        jp      nz, ret_fail

        ld      hl, (z8c_mb + 4)        ; start ticks low16
        ld      (sv_tmr_lo), hl
        ld      de, 65535               ; bounded poll count (~1-2s max)
t50_poll:
        push    de
        call    z8c_tmr_get
        pop     de
        jp      nz, ret_fail
        ld      hl, (z8c_mb + 4)
        ld      bc, (sv_tmr_lo)
        or      a
        sbc     hl, bc                  ; elapsed ticks mod 65536
        ld      a, h
        or      a
        jr      nz, t50_set
        ld      a, l
        cp      3
        jr      nc, t50_set
        dec     de
        ld      a, d
        or      e
        jr      nz, t50_poll
        ld      a, 0e2h                 ; timeout waiting for 3 ticks
        jp      ret_fail

t50_set:
        ; Save original 32-bit ticks
        ld      hl, z8c_mb + 4
        ld      de, sv_ticks
        ld      bc, 4
        ldir

        ; Set ticks = 0x12345678
        call    z8c_mb_clear
        ld      a, Z8C_TMR_SETTICK
        ld      (z8c_mb + 1), a
        ld      hl, 5678h
        ld      (z8c_mb + 4), hl
        ld      hl, 1234h
        ld      (z8c_mb + 6), hl
        call    z8c_tmr_set
        jr      nz, t50_restore_fail

        call    z8c_tmr_get
        jr      nz, t50_restore_fail
        ld      hl, (z8c_mb + 6)
        ld      de, 1234h
        or      a
        sbc     hl, de
        ld      a, 0e3h
        jr      nz, t50_restore_fail
        ld      hl, (z8c_mb + 4)
        ld      de, 5678h
        or      a
        sbc     hl, de
        ld      a, 0e4h
        jr      c, t50_restore_fail

        ; Restore saved ticks
        call    t50_restore
        jp      nz, ret_fail
        jp      ret_pass

t50_restore_fail:
        push    af
        call    t50_restore
        pop     af
        jp      ret_fail

t50_restore:
        call    z8c_mb_clear
        ld      a, Z8C_TMR_SETTICK
        ld      (z8c_mb + 1), a
        ld      hl, sv_ticks
        ld      de, z8c_mb + 4
        ld      bc, 4
        ldir
        jp      z8c_tmr_set

; ============================================================================
; Test 6: Default channel bindings 0..3 and invalid channel 4
; ============================================================================
t_chan_def:
        xor     a                       ; Ch 0: UART 0 @ 00/01
        ld      de, 0001h
        ld      bc, Z8C_CHAN_UART * 256 + 0
        call    chk_chan
        bit     0, b
        ret     nz

        ld      a, 1                    ; Ch 1: UART 1 @ 02/03
        ld      de, 0203h
        ld      bc, Z8C_CHAN_UART * 256 + 1
        call    chk_chan
        bit     0, b
        ret     nz

        ld      a, 2                    ; Ch 2: IOX 1 @ 04/05
        ld      de, 0405h
        ld      bc, Z8C_CHAN_IOX * 256 + 1
        call    chk_chan
        bit     0, b
        ret     nz

        ld      a, 3                    ; Ch 3: NONE @ FF/FF
        ld      de, 0ffffh
        ld      bc, Z8C_CHAN_NONE * 256 + 0
        call    chk_chan
        bit     0, b
        ret     nz

        ld      a, 4
        call    z8c_chan_info
        cp      Z8C_ST_RANGE
        jp      nz, ret_fail
        jp      ret_pass

; Helper: check chan A has type=B, unit=C, ctl=D, dat=E; sets B=1 on fail
chk_chan:
        push    bc
        push    de
        call    z8c_chan_info
        pop     de
        pop     bc
        jr      nz, chk_ch_fail
        ld      a, (z8c_mb + 2)
        cp      b
        ld      a, 0e1h
        jr      nz, chk_ch_fail
        ld      a, (z8c_mb + 3)
        cp      c
        ld      a, 0e2h
        jr      nz, chk_ch_fail
        ld      a, (z8c_mb + 6)
        cp      d
        ld      a, 0e3h
        jr      nz, chk_ch_fail
        ld      a, (z8c_mb + 7)
        cp      e
        ld      a, 0e4h
        jr      nz, chk_ch_fail
        ld      b, 0
        ret
chk_ch_fail:
        jp      ret_fail

; ============================================================================
; Test 7: Channel configuration guardrails
; ============================================================================
t_chan_guard:
        ; Reject hijacking DMA port 0x07 -> Z8C_ST_RO
        call    z8c_mb_clear
        ld      a, 3
        ld      (z8c_mb + 1), a
        ld      a, 07h
        ld      (z8c_mb + 6), a
        ld      a, 0ffh
        ld      (z8c_mb + 7), a
        call    z8c_chan_cfg
        cp      Z8C_ST_RO
        jp      nz, ret_fail

        ; Reject ctrl_port == data_port -> Z8C_ST_RANGE
        call    z8c_mb_clear
        ld      a, 3
        ld      (z8c_mb + 1), a
        ld      a, 20h
        ld      (z8c_mb + 6), a
        ld      (z8c_mb + 7), a
        call    z8c_chan_cfg
        cp      Z8C_ST_RANGE
        jp      nz, ret_fail

        ; Reject invalid channel type 5 -> Z8C_ST_RANGE
        call    z8c_mb_clear
        ld      a, 3
        ld      (z8c_mb + 1), a
        ld      a, 5
        ld      (z8c_mb + 2), a
        ld      a, 0ffh
        ld      (z8c_mb + 6), a
        ld      (z8c_mb + 7), a
        call    z8c_chan_cfg
        cp      Z8C_ST_RANGE
        jp      nz, ret_fail

        ; Reject IOX unit = 0 -> Z8C_ST_RANGE
        call    z8c_mb_clear
        ld      a, 3
        ld      (z8c_mb + 1), a
        ld      a, Z8C_CHAN_IOX
        ld      (z8c_mb + 2), a
        ld      a, 0ffh
        ld      (z8c_mb + 6), a
        ld      (z8c_mb + 7), a
        call    z8c_chan_cfg
        cp      Z8C_ST_RANGE
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 8: ACIA channel mode on Ch 3 (ports 0x20/0x21)
; ============================================================================
t_chan_acia:
        ld      a, 3
        call    z8c_chan_info
        jp      nz, ret_fail
        ld      a, (z8c_mb + 2)
        cp      Z8C_CHAN_NONE
        jp      nz, ret_skip
        ld      a, (z8c_mb + 6)
        ld      hl, z8c_mb + 7
        and     (hl)
        cp      0ffh
        jp      nz, ret_skip

        call    z8c_mb_clear
        ld      a, 3
        ld      (z8c_mb + 1), a
        ld      a, Z8C_CHAN_ACIA
        ld      (z8c_mb + 2), a
        ld      a, 1                    ; UART1
        ld      (z8c_mb + 3), a
        ld      a, Z8C_ACIA_RESET
        ld      (z8c_mb + 4), a
        ld      a, 20h
        ld      (z8c_mb + 6), a
        ld      a, 21h
        ld      (z8c_mb + 7), a
        call    z8c_chan_cfg
        jp      nz, ret_fail
        ld      a, 1
        ld      (ch3_bound), a

        ; After Master Reset 0x03, ACIA status must read 0x00
        ld      c, 20h
        call    z8c_chan_ctl_in
        or      a
        ld      a, 0e1h
        jp      nz, ret_fail

        ; Enable ACIA (0x15): TDRE (bit 1) must be set
        ld      a, 15h
        call    z8c_chan_ctl_out
        call    z8c_chan_ctl_in
        bit     1, a
        ld      a, 0e2h
        jp      z, ret_fail

        ; Write 0x55 and verify CHAN_INFO reflects reg == 0x55
        ld      a, 55h
        call    z8c_chan_ctl_out
        ld      a, 3
        call    z8c_chan_info
        jp      nz, ret_fail
        ld      a, (z8c_mb + 4)
        cp      55h
        ld      a, 0e3h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 9: SIMH/Altair alias port 0x10 TX ready matches Ch 0 (0x00)
; ============================================================================
t_altair:
        in      a, (Z8C_ALT0_CTL)
        cp      0ffh
        jp      z, ret_fail
        and     Z8C_UART_TXRDY
        ld      b, a
        in      a, (Z8C_CH0_CTL)
        and     Z8C_UART_TXRDY
        cp      b
        ld      a, 0e1h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 10: Native FatFs directory, file, seek, stat, rename, getcwd, getfree
; ============================================================================
t_fat_io:
        ld      hl, p_dir
        call    z8c_fat_mkdir
        jp      nz, ret_fail            ; only clean up a directory we created

        ld      hl, p_file1
        ld      a, FA_WRITE + FA_CREATE_NEW
        call    z8c_fat_open
        jp      nz, fat_fail_clean
        ld      a, b
        ld      (fhnd), a

        ld      a, (fhnd)
        ld      hl, p_payload
        ld      de, 18
        call    z8c_fat_write
        jp      nz, fat_fail_clean
        ld      hl, 18
        or      a
        sbc     hl, bc
        ld      a, 0e1h
        jp      nz, fat_fail_clean

        call    fat_close_file
        jp      nz, fat_fail_clean

        ; Stat file and check fsize == 18
        ld      hl, p_file1
        ld      de, stbuf
        call    z8c_fat_stat
        jp      nz, fat_fail_clean
        ld      hl, (stbuf + 0)
        ld      de, 18
        or      a
        sbc     hl, de
        ld      a, 0e2h
        jp      nz, fat_fail_clean
        ld      hl, (stbuf + 2)
        ld      a, h
        or      l
        ld      a, 0e3h
        jp      nz, fat_fail_clean

        ; Reopen, read all 18 bytes and verify content
        ld      hl, p_file1
        ld      a, FA_READ
        call    z8c_fat_open
        jp      nz, fat_fail_clean
        ld      a, b
        ld      (fhnd), a

        ld      a, (fhnd)
        ld      hl, tbuf
        ld      de, 32
        call    z8c_fat_read
        jp      nz, fat_fail_clean
        ld      hl, 18
        or      a
        sbc     hl, bc
        ld      a, 0e4h
        jp      nz, fat_fail_clean
        ld      hl, tbuf
        ld      de, p_payload
        ld      b, 18
        call    mem_cmp
        ld      a, 0e5h
        jp      nz, fat_fail_clean

        ; Seek to offset 6 and verify "z80ctrl"
        ld      a, (fhnd)
        ld      de, 0
        ld      hl, 6
        call    z8c_fat_seek
        jp      nz, fat_fail_clean
        ld      a, (fhnd)
        ld      hl, tbuf
        ld      de, 7
        call    z8c_fat_read
        jp      nz, fat_fail_clean
        ld      hl, 7
        or      a
        sbc     hl, bc
        ld      a, 0e6h
        jp      nz, fat_fail_clean
        ld      hl, tbuf
        ld      de, p_substr
        ld      b, 7
        call    mem_cmp
        ld      a, 0e7h
        jp      nz, fat_fail_clean

        call    fat_close_file
        jp      nz, fat_fail_clean

        ; Rename TEST.DAT -> REN.DAT
        ld      hl, p_file1
        ld      de, p_file2
        call    z8c_fat_rename
        jp      nz, fat_fail_clean

        ; Scan /_Z8CTST via opendir/readdir/closedir for "REN.DAT"
        ld      hl, p_dir
        call    z8c_fat_opendir
        jp      nz, fat_fail_clean
        ld      a, b
        ld      (dhnd), a
        ld      a, (dhnd)
        ld      hl, stbuf
        call    z8c_fat_readdir
        jp      nz, fat_fail_clean
        ld      hl, stbuf + 9
        ld      de, p_rendat
        call    cstr_cmp
        ld      a, 0e8h
        jp      nz, fat_fail_clean
        ; REN.DAT is the only entry. A repeated or extra entry is a failure.
        ld      a, (dhnd)
        ld      hl, stbuf
        call    z8c_fat_readdir
        jp      nz, fat_fail_clean
        ld      a, (stbuf + 9)
        or      a
        ld      a, 0e8h
        jp      nz, fat_fail_clean
        call    fat_close_dir
        jp      nz, fat_fail_clean

        ; Check getcwd starts with '/' and getfree returns csize != 0
        ld      hl, tbuf
        ld      de, 64
        call    z8c_fat_getcwd
        jp      nz, fat_fail_clean
        ld      a, (tbuf)
        cp      '/'
        ld      a, 0e9h
        jp      nz, fat_fail_clean

        ld      hl, 0
        call    z8c_fat_getfree
        jp      nz, fat_fail_clean
        ld      hl, (z8c_mb + 6)
        ld      a, h
        or      l
        ld      a, 0eah
        jp      z, fat_fail_clean
        ld      a, 1
        ld      (fat_ready), a
        jp      ret_pass

fat_fail_clean:
        push    af
        call    fat_cleanup
        pop     af
        jp      ret_fail

fat_close_file:
        ld      a, (fhnd)
        inc     a
        ret     z
        dec     a
        call    z8c_fat_close
        ret     nz
        ld      a, 0ffh
        ld      (fhnd), a
        xor     a
        ret

fat_close_dir:
        ld      a, (dhnd)
        inc     a
        ret     z
        dec     a
        call    z8c_fat_closdir
        ret     nz
        ld      a, 0ffh
        ld      (dhnd), a
        xor     a
        ret

fat_cleanup:
        call    fat_close_file
        call    nz, fat_clean_msg
        call    fat_close_dir
        call    nz, fat_clean_msg
        ld      hl, p_file2
        call    z8c_fat_unlink
        ld      hl, p_file1
        call    z8c_fat_unlink
        ld      hl, p_dir
        call    z8c_fat_unlink
        ret     z
fat_clean_msg:
        push    af
        ld      hl, s_cleanup
        call    z8c_con_puts
        pop     af
        ret

; ============================================================================
; Test 11: Dynamic relocation + CHANNEL_FAT streaming on Ch 3 (0x22/0x23)
; ============================================================================
t_chan_fat:
        ld      a, (fat_ready)
        or      a
        jp      z, ret_skip
        ld      a, (ch3_bound)
        or      a
        jr      nz, cf_open
        call    fat_cleanup
        jp      nz, ret_fail
        jp      ret_skip
cf_open:
        ld      hl, p_file2
        ld      a, FA_READ
        call    z8c_fat_open
        jp      nz, cf_clean_fail
        ld      a, b
        ld      (fhnd), a

        ; Move Ch 3 to CHANNEL_FAT on 0x22/0x23 (relocating from 0x20/0x21)
        call    z8c_mb_clear
        ld      a, 3
        ld      (z8c_mb + 1), a
        ld      a, Z8C_CHAN_FAT
        ld      (z8c_mb + 2), a
        ld      a, (fhnd)
        ld      (z8c_mb + 3), a
        ld      a, Z8C_CHAN_AUTORST
        ld      (z8c_mb + 5), a
        ld      a, 22h
        ld      (z8c_mb + 6), a
        ld      a, 23h
        ld      (z8c_mb + 7), a
        call    z8c_chan_cfg
        jp      nz, cf_clean_fail

        ; Old dynamic port 0x20 must now be unassigned (0xFF)
        ld      c, 20h
        call    z8c_chan_ctl_in
        cp      0ffh
        ld      a, 0e1h
        jp      nz, cf_clean_fail

        ; Stream bytes via 0x22/0x23 while bit 0 (RDY) is set & bit 7 (ERR) clear
        ld      hl, tbuf
        ld      b, 0
cf_loop:
        ld      c, 22h
        call    z8c_chan_ctl_in
        bit     7, a
        ld      a, 0e2h
        jr      nz, cf_clean_fail
        ld      c, 22h
        call    z8c_chan_ctl_in
        bit     0, a
        jr      z, cf_eof
        ld      a, b
        cp      32
        ld      a, 0e3h
        jr      nc, cf_clean_fail
        ld      c, 23h
        call    z8c_chan_dat_in
        ld      (hl), a
        inc     hl
        inc     b
        jr      cf_loop

cf_eof:
        ld      a, b
        cp      18
        ld      a, 0e4h
        jr      nz, cf_clean_fail
        ld      hl, tbuf
        ld      de, p_payload
        ld      b, 18
        call    mem_cmp
        ld      a, 0e5h
        jr      nz, cf_clean_fail

        ; Closing handle must make 0x22 return error bit 0x80
        call    fat_close_file
        jr      nz, cf_clean_fail
        ld      c, 22h
        call    z8c_chan_ctl_in
        cp      80h
        ld      a, 0e6h
        jr      nz, cf_clean_fail

        call    fat_cleanup
        jp      nz, ret_fail
        jp      ret_pass

cf_clean_fail:
        jp      fat_fail_clean

; ============================================================================
; Test 12: CP/NET NET_MOUNT and NET_INFO non-destructive roundtrip
; ============================================================================
t_net_mount:
        ld      d, 0
nm_find:
        ld      a, d
        ld      b, 0
        ld      hl, 0
        push    de
        call    z8c_net_info
        pop     de
        jp      nz, ret_fail
        ld      a, (z8c_mb + 2)
        and     Z8C_NET_MOUNTED
        jr      z, nm_found
        inc     d
        ld      a, d
        cp      8
        jr      c, nm_find
        jp      ret_skip

nm_found:
        ld      a, d
        ld      (sv_netdrv), a
        ld      b, Z8C_NET_RO
        ld      hl, p_slash
        call    z8c_net_mount
        jp      nz, ret_fail

        ld      a, (sv_netdrv)
        ld      b, 64
        ld      hl, tbuf
        call    z8c_net_info
        jr      nz, nm_unmount_fail
        ld      a, (z8c_mb + 2)
        cp      Z8C_NET_MOUNTED + Z8C_NET_RO
        ld      a, 0e1h
        jr      nz, nm_unmount_fail
        ld      hl, tbuf
        ld      de, p_slash
        call    cstr_cmp
        ld      a, 0e2h
        jr      nz, nm_unmount_fail

        ld      a, (sv_netdrv)
        ld      b, Z8C_NET_UNMOUNT
        ld      hl, 0
        call    z8c_net_mount
        jp      nz, ret_fail

        ld      a, (sv_netdrv)
        ld      b, 64
        ld      hl, tbuf
        call    z8c_net_info
        jp      nz, ret_fail
        ld      a, (z8c_mb + 2)
        and     Z8C_NET_MOUNTED
        ld      a, 0e3h
        jp      nz, ret_fail
        jp      ret_pass

nm_unmount_fail:
        push    af
        ld      a, (sv_netdrv)
        ld      b, Z8C_NET_UNMOUNT
        ld      hl, 0
        call    z8c_net_mount
        pop     af
        jp      ret_fail

; ============================================================================
; Test 13: RTC GET_TIME + NVRAM read/write/restore + range check
; ============================================================================
t_rtc_nvram:
        ld      a, (sv_feat)
        and     Z8C_FEAT_WBWRTC
        jp      z, ret_skip

        call    z8c_rtc_get
        jp      nz, ret_fail
        ld      a, (z8c_mb + 8)         ; nvram_size > 0
        ld      (sv_nvsz), a
        or      a
        ld      a, 0e1h
        jp      z, ret_fail

        ld      a, (sv_nvsz)
        dec     a                       ; test last NVRAM byte
        ld      (sv_nvidx), a
        call    z8c_nvram_rd
        jp      nz, ret_fail
        ld      a, b
        ld      (sv_nvval), a

        xor     0a5h
        ld      e, a
        ld      a, (sv_nvidx)
        call    z8c_nvram_wr
        jr      nz, nv_restore_fail

        ld      a, (sv_nvidx)
        call    z8c_nvram_rd
        jr      nz, nv_restore_fail
        ld      a, (sv_nvval)
        xor     0a5h
        cp      b
        ld      a, 0e2h
        jr      nz, nv_restore_fail

        ; Restore original byte
        call    nv_restore
        jp      nz, ret_fail

        ; Reject index == nvram_size
        ld      a, (sv_nvsz)
        call    z8c_nvram_rd
        cp      Z8C_ST_RANGE
        jp      nz, ret_fail
        jp      ret_pass

nv_restore_fail:
        push    af
        call    nv_restore
        jr      nz, nv_restore_bad
        pop     af
        jp      ret_fail
nv_restore_bad:
        pop     bc
        jp      ret_fail

nv_restore:
        ld      a, (sv_nvval)
        ld      e, a
        ld      a, (sv_nvidx)
        call    z8c_nvram_wr
        ret     nz
        ld      a, (sv_nvidx)
        call    z8c_nvram_rd
        ret     nz
        ld      a, (sv_nvval)
        cp      b
        ld      a, 0e3h
        ret     nz
        xor     a
        ret

; ============================================================================
; Test 14: IOX DMA bounds checks, Ch 2 register select, and read consistency
; ============================================================================
t_iox:
        ld      b, 0                    ; chip 0 -> Z8C_ST_RANGE
        ld      e, Z8C_IOX_IODIRA
        call    z8c_iox_rd
        cp      Z8C_ST_RANGE
        jp      nz, ret_fail

        ld      b, 8                    ; chip 8 -> Z8C_ST_RANGE
        ld      e, Z8C_IOX_IODIRA
        call    z8c_iox_rd
        cp      Z8C_ST_RANGE
        jp      nz, ret_fail

        ld      b, 1                    ; reg 0x16 (> OLATB) -> Z8C_ST_RANGE
        ld      e, 16h
        call    z8c_iox_rd
        cp      Z8C_ST_RANGE
        jp      nz, ret_fail

        ; Select register 0x12 on Ch 2 and read register back
        ld      c, Z8C_CH2_CTL
        ld      a, Z8C_IOX_GPIOA
        call    z8c_chan_ctl_out
        call    z8c_chan_ctl_in
        cp      Z8C_IOX_GPIOA
        ld      a, 0e1h
        jp      nz, ret_fail

        ; Compare DMA IOX_READ(1, IODIRA) with Channel 2 IODIRA read
        ld      b, 1
        ld      e, Z8C_IOX_IODIRA
        call    z8c_iox_rd
        jp      nz, ret_fail
        push    de                      ; E = DMA value
        ld      c, Z8C_CH2_CTL
        ld      a, Z8C_IOX_IODIRA
        call    z8c_iox_chan_rd
        pop     de
        cp      e
        ld      a, 0e2h
        jp      nz, ret_fail
        jp      ret_pass

; ============================================================================
; Test 15: DISK_INFO validation (unit 8 invalid, units 0..7 mounted or no media)
; ============================================================================
t_disk_info:
        ld      a, 8
        call    z8c_disk_info
        cp      Z8C_ST_NOMEDIA
        jp      nz, ret_fail

        ld      d, 0
di_unit:
        ld      a, d
        call    z8c_disk_info
        or      a
        jr      nz, di_no_media
        ld      hl, (z8c_mb + 4)        ; capacity must be nonzero
        ld      bc, (z8c_mb + 6)
        ld      a, h
        or      l
        or      b
        or      c
        ld      a, 0e1h
        jp      z, ret_fail
        jr      di_next
di_no_media:
        cp      Z8C_ST_NOMEDIA
        jp      nz, ret_fail
di_next:
        inc     d
        ld      a, d
        cp      8
        jr      c, di_unit
        jp      ret_pass

; ============================================================================
; Test 16: Read a known 512-byte image block with "z8ctest block <unit>".
; The two-block fixture has a zero block, then ascending and descending bytes.
; ============================================================================
t_block_read:
        ld      hl, tbuf
        ld      de, 128
        call    z8c_sys_args
        jp      nz, ret_fail
        ld      a, b
        cp      2
        jp      c, ret_skip
        call    z8c_arg_next
        ld      hl, p_block
        call    cstr_cmp
        jp      nz, ret_skip            ; other arguments can exercise GET_ARGS
        ld      a, b
        cp      3
        jr      nz, block_usage
        inc     de                      ; cstr_cmp left DE at the terminator
        ld      a, (de)
        sub     '0'
        cp      8
        jr      nc, block_usage
        ld      c, a
        inc     de
        ld      a, (de)
        or      a
        jr      nz, block_usage
        ld      a, c
        call    z8c_disk_info
        jp      nz, ret_fail
        ld      hl, (z8c_mb + 4)
        ld      de, 2
        or      a
        sbc     hl, de
        ld      de, (z8c_mb + 6)
        ld      a, h
        or      l
        or      d
        or      e
        ld      a, 0e1h
        jp      nz, ret_fail

        ld      hl, tbuf
        ld      (hl), 55h               ; make a missing transfer visible
        ld      de, tbuf + 1
        ld      bc, 511
        ldir
        ld      hl, tbuf
        ld      (z8c_mb + 2), hl
        ld      hl, 1
        ld      (z8c_mb + 4), hl
        call    z8c_disk_read
        jp      nz, ret_fail
        ld      hl, tbuf
        xor     a
block_ascending:
        cp      (hl)
        jr      nz, block_mismatch
        inc     hl
        inc     a
        jr      nz, block_ascending
block_descending:
        dec     a
        cp      (hl)
        jr      nz, block_mismatch
        inc     hl
        or      a
        jr      nz, block_descending
        ld      hl, 2                   ; first LBA beyond the image
        ld      (z8c_mb + 4), hl
        call    z8c_disk_read
        cp      Z8C_ST_RANGE
        jp      nz, ret_fail
        jp      ret_pass
block_mismatch:
        ld      a, 0e2h
        jp      ret_fail
block_usage:
        ld      hl, s_block_usage
        call    z8c_con_puts
        ld      a, 0e0h
        jp      ret_fail

; ============================================================================
; Test utilities & formatting
; ============================================================================

; Compare B bytes at HL and DE; returns Z if equal, NZ if mismatch
mem_cmp:
        ld      a, (de)
        cp      (hl)
        ret     nz
        inc     hl
        inc     de
        djnz    mem_cmp
        xor     a
        ret

; Compare NUL-terminated strings HL and DE; returns Z if equal
cstr_cmp:
        ld      a, (de)
        cp      (hl)
        ret     nz
        or      a
        ret     z
        inc     hl
        inc     de
        jr      cstr_cmp

; Print byte in A as 2 hex digits
prhex8:
        push    af
        rrca
        rrca
        rrca
        rrca
        call    prhex4
        pop     af
prhex4:
        and     0fh
        add     a, '0'
        cp      '9' + 1
        jr      c, prh_out
        add     a, 'A' - '9' - 1
prh_out:
        jp      z8c_con_putc

; Print unsigned byte in A in decimal (0..255)
prdec8:
        ld      b, 0
        ld      c, 100
        call    prd8_dig
        ld      c, 10
        call    prd8_dig
        add     a, '0'
        jp      z8c_con_putc

prd8_dig:
        ld      d, '0' - 1
prd8_lp:
        inc     d
        sub     c
        jr      nc, prd8_lp
        add     a, c
        push    af
        ld      a, d
        cp      '0'
        jr      nz, prd8_emit
        bit     0, b
        jr      z, prd8_skip
prd8_emit:
        ld      b, 1
        call    z8c_con_putc
prd8_skip:
        pop     af
        ret

; ============================================================================
; Strings & buffers
; ============================================================================
s_banner:       db "z80ctrl hardware test suite", 0dh, 0ah, 0
s_pass:         db "PASS: ", 0
s_fail:         db "FAIL: ", 0
s_skip:         db "SKIP: ", 0
s_det_l:        db " (", 0
s_summary:      db "Summary: ", 0
s_passed:       db " passed, ", 0
s_failed:       db " failed, ", 0
s_skipped:      db " skipped", 0
s_cleanup:      db "ERROR: cleanup /_Z8CTST failed", 0dh, 0ah, 0

nm_dma_probe:   db "dma_probe", 0
nm_sys_info:    db "sys_info", 0
nm_clkdiv:      db "clkdiv_roundtrip", 0
nm_prg_args:    db "prg_args", 0
nm_timer_50hz:  db "timer_50hz", 0
nm_chan_def:    db "chan_defaults", 0
nm_chan_guard:  db "chan_guards", 0
nm_chan_acia:   db "chan_acia_mode", 0
nm_altair:      db "chan_altair_alias", 0
nm_fat_io:      db "fat_file_io", 0
nm_chan_fat:    db "chan_fat_stream", 0
nm_net_mount:   db "net_mount_info", 0
nm_rtc_nvram:   db "rtc_nvram", 0
nm_iox:         db "iox_dma_and_chan", 0
nm_disk_info:   db "disk_info_probe", 0
nm_block_read:  db "disk_block_read", 0
p_block:        db "block", 0
s_block_usage:  db "Usage: z8ctest block <unit 0-7>", 0dh, 0ah, 0

p_dir:          db "/_Z8CTST", 0
p_file1:        db "/_Z8CTST/TEST.DAT", 0
p_file2:        db "/_Z8CTST/REN.DAT", 0
p_rendat:       db "REN.DAT", 0
p_slash:        db "/", 0
p_payload:      db "Hello z80ctrl DMA!"
p_substr:       db "z80ctrl"

n_pass:         db 0
n_fail:         db 0
n_skip:         db 0

sv_feat:        db 0
sv_clkdiv:      db 0
sv_khz:         dw 0
sv_tmr_lo:      dw 0
sv_ticks:       ds 4
fhnd:           db 0ffh
dhnd:           db 0ffh
fat_ready:      db 0
ch3_bound:      db 0
sv_netdrv:      db 0
sv_nvsz:        db 0
sv_nvidx:       db 0
sv_nvval:       db 0

; Scratch RAM immediately after the loaded program.
stbuf:          equ $
tbuf:           equ stbuf + 22
