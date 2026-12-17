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

; @file z8ctest.asm: Self-checking suite for z80ctrl DMA and byte I/O

        org     0feh
        dw      0100h                   ; .prg load/entry address

start:
        ld      sp, z8c_mb
        jp      main

        include "z80ctrl.asm"

; ============================================================================
; Test runner
; ============================================================================
main:
        call    z8c_dma_probe
        jr      nz, suite_no_dma
        call    get_bench_arg
        jr      nz, suite_no_bench
        push    de
        ld      hl, p_bench
        call    cstr_cmp
        pop     de
        jp      z, run_bench
        ld      hl, p_benchio
        call    cstr_cmp
        jp      z, run_benchio
suite_no_bench:
        call    ret_pass
        jr      suite_start
suite_no_dma:
        call    ret_fail
suite_start:
        push    af
        ld      hl, s_banner
        call    z8c_con_puts
        pop     af

        ld      de, nm_dma_probe
        call    report_test
        ld      a, (n_fail)
        or      a
        jp      nz, test_summary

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

        ld      hl, t_fat_io
        ld      de, nm_fat_io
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

        ld      hl, t_mailbox
        ld      de, nm_mailbox
        call    run_test

test_summary:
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
        halt

; Set Z and return DE pointing at argv[1] if GET_ARGS finds exactly two arguments.
get_bench_arg:
        ld      hl, tbuf
        ld      de, 128
        call    z8c_sys_args
        ret     nz
        ld      a, b
        cp      2
        ret     nz
        jp      z8c_arg_next

run_bench:
        ld      de, 4096
bench_sys_info:
        push    de
        call    t_sys_info
        pop     de
        ld      a, b
        or      a
        jr      nz, bench_failed
        dec     de
        ld      a, d
        or      e
        jr      nz, bench_sys_info
        ld      hl, s_bench_pass
        jr      bench_done
bench_failed:
        ld      hl, s_bench_fail
        jr      bench_done

run_benchio:
        ld      bc, Z8C_CTRL_SEL
        ld      de, 1000h               ; D counts 16 sweeps, E holds the selector
bench_selector:
        out     (c), e
        in      a, (c)
        cp      e
        jr      nz, benchio_failed
        inc     e                       ; Wrap after checking all 256 selectors
        jr      nz, bench_selector
        dec     d
        jr      nz, bench_selector
        ld      hl, s_benchio_pass
        jr      bench_done
benchio_failed:
        ld      hl, s_benchio_fail
bench_done:
        call    z8c_con_puts
        call    z8c_con_crlf
        halt

; Execute test function HL with name string DE
;   Test returns: B = 0 (PASS), B = 1 (FAIL, A = detail), B = 2 (SKIP)
; Call the test at HL and report its name from DE. B gives pass, fail or skip (0, 1, 2).
run_test:
        push    de
        call    call_test
        pop     de
report_test:
        ld      c, a                    ; save failure detail byte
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

; ============================================================================
; Test 2: SYS_INFO fields
; ============================================================================
t_sys_info:
        call    z8c_sys_info
        jr      nz, ret_fail
        ld      a, (z8c_mb + 1)         ; board feature bits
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
        ld      (saved_divider), a
        ; Use two distinct, slow rates, independent of the starting divider.
        ld      a, 64
        call    z8c_sys_clkdiv
        jr      nz, restore_divider_on_failure
        ld      a, (z8c_mb + 2)
        cp      64
        ld      a, 0e1h
        jr      nz, restore_divider_on_failure
        ld      hl, (z8c_mb + 4)
        ld      (sv_khz), hl

        ld      a, 128
        call    z8c_sys_clkdiv
        jr      nz, restore_divider_on_failure
        ld      a, (z8c_mb + 2)
        cp      128
        ld      a, 0e1h
        jr      nz, restore_divider_on_failure
        ld      hl, (z8c_mb + 4)        ; new cpukhz < orig cpukhz
        ld      de, (sv_khz)
        or      a
        sbc     hl, de
        ld      a, 0e2h
        jr      nc, restore_divider_on_failure

        ; Reject clkdiv = 1 with Z8C_ST_RANGE
        ld      a, 1
        call    z8c_sys_clkdiv
        cp      Z8C_ST_RANGE
        jr      nz, restore_divider_on_failure

        ; Restore original clkdiv
        ld      a, (saved_divider)
        call    z8c_sys_clkdiv
        jp      nz, ret_fail
        ld      a, (saved_divider)
        ld      hl, z8c_mb + 2
        cp      (hl)
        ld      a, 0e3h
        jp      nz, ret_fail
        jp      ret_pass

; Preserve the failing check's code while restoring the monitor's clock divider.
restore_divider_on_failure:
        push    af
        ld      a, (saved_divider)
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
        ld      (start_tick_low), hl
        ld      de, 65535               ; Bound the poll count in case the timer stops
poll_timer:
        push    de
        call    z8c_tmr_get
        pop     de
        jp      nz, ret_fail
        ld      hl, (z8c_mb + 4)
        ld      bc, (start_tick_low)
        or      a
        sbc     hl, bc                  ; elapsed ticks mod 65536
        ld      a, h
        or      a
        jr      nz, test_timer_set
        ld      a, l
        cp      3
        jr      nc, test_timer_set
        dec     de
        ld      a, d
        or      e
        jr      nz, poll_timer
        ld      a, 0e2h                 ; timeout waiting for 3 ticks
        jp      ret_fail

test_timer_set:
        ; Save original 32-bit ticks
        ld      hl, z8c_mb + 4
        ld      de, saved_ticks
        ld      bc, 4
        ldir

        ; Use distinct bytes to check the full 32-bit counter.
        call    z8c_mb_clear
        ld      a, Z8C_TMR_SETTICK
        ld      (z8c_mb + 1), a
        ld      hl, 5678h
        ld      (z8c_mb + 4), hl
        ld      hl, 1234h
        ld      (z8c_mb + 6), hl
        call    z8c_tmr_set
        jr      nz, restore_ticks_on_failure

        call    z8c_tmr_get
        jr      nz, restore_ticks_on_failure
        ld      hl, (z8c_mb + 6)
        ld      de, 1234h
        or      a
        sbc     hl, de
        ld      a, 0e3h
        jr      nz, restore_ticks_on_failure
        ld      hl, (z8c_mb + 4)
        ld      de, 5678h
        or      a
        sbc     hl, de
        ld      a, 0e4h
        jr      c, restore_ticks_on_failure ; The timer may have advanced since SET

        ld      a, (sv_feat)
        and     Z8C_FEAT_CTRL
        jr      z, timer_restore
        ; The port snapshot must reflect the DMA write, even without an RTC.
        ld      c, Z8C_CTRL_SEL
        in      b, (c)
        ld      a, Z8C_TMR_TICK0
        call    z8c_ctrl_rd
        ld      a, Z8C_TMR_TICK3
        call    z8c_ctrl_rd
        cp      12h
        jr      nz, restore_selector
        ld      a, Z8C_TMR_TICK2
        call    z8c_ctrl_rd
        cp      34h
restore_selector:
        out     (c), b
        jr      nz, restore_ticks_on_failure

timer_restore:
        call    restore_ticks
        jp      nz, ret_fail
        jp      ret_pass

restore_ticks_on_failure:
        push    af
        call    restore_ticks
        pop     af
        jp      ret_fail

restore_ticks:
        call    z8c_mb_clear
        ld      a, Z8C_TMR_SETTICK
        ld      (z8c_mb + 1), a
        ld      hl, saved_ticks
        ld      de, z8c_mb + 4
        ld      bc, 4
        ldir
        jp      z8c_tmr_set

; ============================================================================
; Test 6: Native FatFs directory, file, seek, stat, rename, getcwd, getfree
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
        ld      (file_handle), a

        ld      a, (file_handle)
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
        ld      (file_handle), a

        ld      a, (file_handle)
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
        ld      a, (file_handle)
        ld      de, 0
        ld      hl, 6
        call    z8c_fat_seek
        jp      nz, fat_fail_clean
        ld      a, (file_handle)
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
        ld      (dir_handle), a
        ld      a, (dir_handle)
        ld      hl, stbuf
        call    z8c_fat_readdir
        jp      nz, fat_fail_clean
        ld      hl, stbuf + 9
        ld      de, p_rendat
        call    cstr_cmp
        ld      a, 0e8h
        jp      nz, fat_fail_clean
        ; REN.DAT is the only entry. A repeated or extra entry is a failure.
        ld      a, (dir_handle)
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
        call    fat_cleanup
        jp      nz, ret_fail
        jp      ret_pass

fat_fail_clean:
        push    af
        call    fat_cleanup
        pop     af
        jp      ret_fail

; FFh marks an unused file slot. Mark it free only after close succeeds.
fat_close_file:
        ld      a, (file_handle)
        inc     a
        ret     z
        dec     a
        call    z8c_fat_close
        ret     nz
        ld      a, 0ffh
        ld      (file_handle), a
        xor     a
        ret

; Directory handles have their own slot and the same FFh sentinel.
fat_close_dir:
        ld      a, (dir_handle)
        inc     a
        ret     z
        dec     a
        call    z8c_fat_closdir
        ret     nz
        ld      a, 0ffh
        ld      (dir_handle), a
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
; Test 7: RTC GET_TIME + NVRAM read/write/restore + range check
; ============================================================================
t_rtc_nvram:
        ld      a, (sv_feat)
        and     Z8C_FEAT_WBWRTC + Z8C_FEAT_CTRL
        cp      Z8C_FEAT_WBWRTC + Z8C_FEAT_CTRL
        jp      nz, ret_skip

        call    z8c_rtc_get
        jp      nz, ret_fail
        ld      a, (z8c_mb + 8)         ; nvram_size > 0
        ld      (sv_nvsz), a
        or      a
        ld      a, 0e1h
        jp      z, ret_fail

        ld      c, Z8C_CTRL_SEL
        ld      a, Z8C_RTC_SIZE
        call    z8c_ctrl_rd
        ld      hl, sv_nvsz
        cp      (hl)                    ; Same capacity through ports and DMA
        jp      nz, ret_fail
        dec     a                       ; test last NVRAM byte
        ld      (sv_nvidx), a
        call    z8c_nvram_rd
        jp      nz, ret_fail
        ld      a, b
        ld      (sv_nvval), a

        ld      c, Z8C_CTRL_SEL
        ld      e, Z8C_RTC_INDEX
        ld      a, (sv_nvidx)
        call    z8c_ctrl_wr
        ld      a, (sv_nvval)
        xor     0a5h                    ; Change the saved NVRAM byte so a dropped write is detectable
        ld      e, a
        ld      a, (sv_nvidx)
        call    z8c_nvram_wr
        jr      nz, restore_nvram_on_failure

        ld      a, (sv_nvidx)
        call    z8c_nvram_rd
        jr      nz, restore_nvram_on_failure
        ld      a, (sv_nvval)
        xor     0a5h
        cp      b
        ld      a, 0e2h
        jr      nz, restore_nvram_on_failure

        ld      c, Z8C_CTRL_SEL
        ld      a, Z8C_RTC_DATA
        call    z8c_ctrl_rd
        cp      b                       ; DMA wrote the byte, ports must see it
        jr      nz, restore_nvram_on_failure

        ; Restore original byte
        call    restore_nvram
        jp      nz, ret_fail

        ; Reject index == nvram_size
        ld      a, (sv_nvsz)
        call    z8c_nvram_rd
        cp      Z8C_ST_RANGE
        jp      nz, ret_fail
        jp      ret_pass

restore_nvram_on_failure:
        push    af
        call    restore_nvram
        jr      nz, restore_nvram_mismatch
        pop     af
        jp      ret_fail
; Report a failed restore in preference to the original mismatch.
restore_nvram_mismatch:
        pop     bc
        jp      ret_fail

restore_nvram:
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
; Test 8: GPIO selectors and SPI DMA. Only "z8ctest spi-mock" clocks a header.
; ============================================================================
t_iox:
        ld      a, (sv_feat)
        and     Z8C_FEAT_CTRL
        jp      z, ret_skip
        ld      c, Z8C_CTRL_SEL
        ld      e, Z8C_IOX_GPIOSEL
        xor     a                       ; chip zero is private
        call    z8c_ctrl_wr
        ld      a, Z8C_IOX_GPIOA
        call    check_invalid_iox
        jp      nz, ret_fail
        ld      a, 2ah                  ; retired SPI1 selector
        call    check_invalid_iox
        jp      nz, ret_fail

        ld      e, Z8C_IOX_GPIOSEL
        ld      a, 1
        call    z8c_ctrl_wr

        ; Even addresses are GPIO only. Reject before touching the buffer.
        ld      a, 2
        ld      c, 1
        ld      d, Z8C_SPI_SLOW
        ld      b, 3
        ld      hl, spi_sample
        call    z8c_spi_xfer
        cp      Z8C_ST_RANGE
        jp      nz, ret_fail
        ld      a, (spi_sample)
        cp      1
        jp      nz, ret_fail
        in      a, (Z8C_CTRL_DAT)
        cp      1
        jp      nz, ret_fail

        ld      c, Z8C_CTRL_SEL
        ld      a, Z8C_TMR_HZ
        call    z8c_ctrl_rd
        cp      Z8C_TMR_FREQ
        jp      nz, ret_fail
        ld      a, 27h                  ; reserved selector
        call    check_invalid_iox
        jp      nz, ret_fail
        ld      a, 48h                  ; former packed GPIO selector
        call    check_invalid_iox
        jp      nz, ret_fail
        ld      hl, tbuf
        ld      de, 128
        call    z8c_sys_args
        jp      nz, ret_fail
        ld      a, b
        cp      2
        jp      nz, ret_pass
        call    z8c_arg_next
        ld      hl, p_spi_mock
        call    cstr_cmp
        jp      nz, ret_pass

        ; Host fixture only. One select must cover all three ADC bytes.
        ld      a, 1
        ld      c, 1
        ld      d, Z8C_SPI_SLOW
        ld      b, 3
        ld      hl, spi_sample
        call    z8c_spi_xfer
        jp      nz, ret_fail
        in      a, (Z8C_CTRL_SEL)
        cp      48h                     ; DMA leaves the byte selector alone
        jp      nz, ret_fail
        ld      hl, (spi_sample)
        ld      de, 02ffh
        or      a
        sbc     hl, de
        jp      nz, ret_fail
        ld      a, (spi_sample + 2)
        cp      0a5h
        jp      nz, ret_fail

        ; The mock returns 00..FF under a second select. B=0 clocks 256 bytes.
        ld      hl, tbuf
        ld      b, Z8C_SPI_LEN_256
spi_fill:
        ld      (hl), 0ffh
        inc     hl
        djnz    spi_fill
        ld      hl, tbuf
        ld      a, 1
        ld      c, 1
        ld      d, Z8C_SPI_FAST
        call    z8c_spi_xfer
        jp      nz, ret_fail
        ld      hl, tbuf
        xor     a
spi_check:
        cp      (hl)
        jp      nz, ret_fail
        inc     hl
        inc     a
        jr      nz, spi_check
        jp      ret_pass

check_invalid_iox:
        ld      e, a
        call    z8c_ctrl_rd
        cp      0ffh
        ret     nz
        in      a, (c)
        cp      e
        ret

; ============================================================================
; Test 9: DISK_INFO validation (unit 8 invalid, units 0..7 mounted or no media)
; ============================================================================
t_disk_info:
        ld      a, 8
        call    z8c_disk_info
        cp      Z8C_ST_NOMEDIA
        jp      nz, ret_fail

        ld      d, 0
check_disk_unit:
        ld      a, d
        call    z8c_disk_info
        or      a
        jr      nz, check_no_media
        ld      hl, (z8c_mb + 4)        ; capacity must be nonzero
        ld      bc, (z8c_mb + 6)
        ld      a, h
        or      l
        or      b
        or      c
        ld      a, 0e1h
        jp      z, ret_fail
        jr      next_disk_unit
check_no_media:
        cp      Z8C_ST_NOMEDIA
        jp      nz, ret_fail
next_disk_unit:
        inc     d
        ld      a, d
        cp      8
        jr      c, check_disk_unit
        jp      ret_pass

; ============================================================================
; Test 10: Read a known 512-byte image block with "z8ctest block <unit>".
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
        inc     a                       ; Wrapping from FFh to zero ends the ascending half of block 1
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
; Test 11: Move the mailbox to scratch RAM, probe, then restore the default.
; ============================================================================
t_mailbox:
        ld      a, (sv_feat)
        and     Z8C_FEAT_SET_MB
        jp      z, ret_skip             ; Older firmware would decode the address as commands
        ld      a, 0ffh
        ld      (stbuf), a
        ld      (z8c_mb), a
        ld      hl, stbuf
        call    z8c_dma_set_mb
        call    z8c_dma_probe
        push    af
        ld      a, Z8C_CMD_SYSINFO
        call    z8c_dma_raw
        ld      hl, z8c_mb
        call    z8c_dma_set_mb
        pop     af
        jp      nz, ret_fail
        ld      a, (z8c_mb)
        cp      0ffh
        jp      nz, ret_fail
        ld      a, (stbuf)
        or      a
        jp      nz, ret_fail
        ld      a, (stbuf + 1)
        ld      hl, sv_feat
        cp      (hl)
        jp      nz, ret_fail
        call    z8c_sys_info            ; Confirm wrappers work again at z8c_mb
        jp      nz, ret_fail
        ld      a, (z8c_mb + 1)
        and     Z8C_FEAT_SET_MB
        jp      z, ret_fail
        jp      ret_pass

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

; Print unsigned byte in A in decimal (0..255)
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
s_bench_pass:   db "PASS: SYS_INFO 4096", 0
s_bench_fail:   db "FAIL: SYS_INFO", 0
s_benchio_pass: db "PASS: SELECTOR 4096", 0
s_benchio_fail: db "FAIL: SELECTOR", 0

nm_dma_probe:   db "dma_probe", 0
nm_sys_info:    db "sys_info", 0
nm_clkdiv:      db "clkdiv_roundtrip", 0
nm_prg_args:    db "prg_args", 0
nm_timer_50hz:  db "timer_50hz", 0
nm_fat_io:      db "fat_file_io", 0
nm_rtc_nvram:   db "rtc_nvram", 0
nm_iox:         db "iox_selectors", 0
nm_disk_info:   db "disk_info_probe", 0
nm_block_read:  db "disk_block_read", 0
nm_mailbox:     db "mailbox_move", 0
p_block:        db "block", 0
p_bench:        db "bench", 0
p_benchio:      db "benchio", 0
p_spi_mock:     db "spi-mock", 0
spi_sample:     db 1, 80h, 0
s_block_usage:  db "Usage: z8ctest block <unit 0-7>", 0dh, 0ah, 0

p_dir:          db "/_Z8CTST", 0
p_file1:        db "/_Z8CTST/TEST.DAT", 0
p_file2:        db "/_Z8CTST/REN.DAT", 0
p_rendat:       db "REN.DAT", 0
p_payload:      db "Hello z80ctrl DMA!"
p_substr:       db "z80ctrl"

n_pass:         db 0
n_fail:         db 0
n_skip:         db 0

sv_feat:        db 0
saved_divider:  db 0
sv_khz:         dw 0
start_tick_low: dw 0
saved_ticks:    ds 4
file_handle:    db 0ffh
dir_handle:     db 0ffh
sv_nvsz:        db 0
sv_nvidx:       db 0
sv_nvval:       db 0

; Scratch RAM immediately after the loaded program.
stbuf:          equ $
tbuf:           equ stbuf + 22
