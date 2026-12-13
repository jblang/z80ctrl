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

; @file z80ctrl.asm: Z80 assembly client library for port 0x07 DMA and
;                    ACIA pairs and the z80ctrl block

; ============================================================================
; Ports, DMA signature & shared mailbox
; ============================================================================
Z8C_CTRL_SEL:   equ     05h
Z8C_CTRL_DAT:   equ     Z8C_CTRL_SEL + 1
Z8C_DMA_PORT:   equ     Z8C_CTRL_SEL + 2
Z8C_DMA_MAGIC:  equ     0a5h
z8c_mb:         equ     0fef0h          ; default 12-byte DMA mailbox

Z8C_ACIA0_CTL:  equ     10h
Z8C_ACIA0_DAT:  equ     11h
Z8C_ACIA1_CTL:  equ     12h
Z8C_ACIA1_DAT:  equ     13h
Z8C_ACIA2_CTL:  equ     14h
Z8C_ACIA2_DAT:  equ     15h
Z8C_ACIA3_CTL:  equ     16h
Z8C_ACIA3_DAT:  equ     17h

; ============================================================================
; Unified port 07h DMA opcodes
; ============================================================================
Z8C_CMD_DKINIT: equ     00h
Z8C_CMD_DKINFO: equ     01h
Z8C_CMD_DKREAD: equ     02h
Z8C_CMD_DKWRITE: equ     03h
Z8C_CMD_FLOPINFO: equ    04h

Z8C_CMD_SYSINFO: equ     10h
Z8C_CMD_CLKDIV: equ     11h
Z8C_CMD_BAUD:   equ     12h
Z8C_CMD_ARGS:   equ     13h
Z8C_CMD_TMRGET: equ     16h
Z8C_CMD_TMRSET: equ     17h
Z8C_CMD_SET_MB: equ     1ah

Z8C_CMD_RTCGET: equ     20h
Z8C_CMD_RTCSET: equ     21h
Z8C_CMD_NVMRD:  equ     22h
Z8C_CMD_NVMWR:  equ     23h

Z8C_CMD_FOPEN:  equ     30h
Z8C_CMD_FCLOSE: equ     31h
Z8C_CMD_FREAD:  equ     32h
Z8C_CMD_FWRITE: equ     33h
Z8C_CMD_FSEEK:  equ     34h
Z8C_CMD_FTRUNC: equ     35h
Z8C_CMD_FSYNC:  equ     36h
Z8C_CMD_FSTAT:  equ     37h
Z8C_CMD_FOPENDIR: equ    38h
Z8C_CMD_FREADDIR: equ    39h
Z8C_CMD_FCLOSDIR: equ    3ah
Z8C_CMD_FMKDIR: equ     3bh
Z8C_CMD_FUNLINK: equ     3ch
Z8C_CMD_FRENAME: equ     3dh
Z8C_CMD_FCHDIR: equ     3eh
Z8C_CMD_FGETCWD: equ     3fh
Z8C_CMD_FCHMOD: equ     40h
Z8C_CMD_FGETFREE: equ    41h

Z8C_CMD_BDOS:   equ     50h             ; shared standalone and exported-drive service

; ============================================================================
; Status, feature, timer, ACIA, CP/NET, IOX, and FatFs constants
; ============================================================================
Z8C_ST_OK:      equ     00h
Z8C_ST_IO:      equ     01h
Z8C_ST_RANGE:   equ     02h
Z8C_ST_RO:      equ     03h
Z8C_ST_NOMEDIA: equ     04h

Z8C_DISK_RO:    equ     01h
Z8C_DISK_AUTO:  equ     02h

Z8C_FEAT_CLKDIV: equ     01h
Z8C_FEAT_UART:  equ     02h
Z8C_FEAT_TIMER: equ     04h
Z8C_FEAT_WBWRTC: equ     08h
Z8C_FEAT_FAT:   equ     10h
Z8C_FEAT_SIMH_FLOPPY: equ    20h             ; 88-DISK controller
Z8C_FEAT_SET_MB: equ    40h
Z8C_FEAT_CTRL:  equ     80h

Z8C_TMR_IRQ_EN: equ     01h
Z8C_TMR_IRQPEND: equ     02h
Z8C_TMR_IRQ_ACK: equ     02h
Z8C_TMR_SETTICK: equ     04h
Z8C_TMR_SETSECS: equ     08h
Z8C_TMR_FREQ:   equ     50

Z8C_ACIA_RDRF:  equ     01h
Z8C_ACIA_TDRE:  equ     02h
Z8C_ACIA_RESET: equ     03h

; z80ctrl selectors 00h..0Ah access the RTC in binary. DMA still uses BCD.
; Read SECOND first to latch the calendar. Write SECOND last to commit it.
; Use FFh to skip a field. Invalid values are ignored. Only seconds 0-59 commit.
; Keep reads and writes separate. A calendar read discards pending writes.
Z8C_RTC_SECOND: equ     00h
Z8C_RTC_MINUTE: equ     01h
Z8C_RTC_HOUR:   equ     02h
Z8C_RTC_DAY:    equ     03h
Z8C_RTC_MONTH:  equ     04h
Z8C_RTC_YEAR:   equ     05h
Z8C_RTC_WEEKDAY: equ    06h
Z8C_RTC_SIZE:   equ     08h
Z8C_RTC_INDEX:  equ     09h
Z8C_RTC_DATA:   equ     0ah

; Read TICK0 first to capture all four bytes. Each new TICK0 read refreshes them.
Z8C_TMR_HZ:     equ     10h
Z8C_TMR_TICK0:  equ     11h
Z8C_TMR_TICK1:  equ     12h
Z8C_TMR_TICK2:  equ     13h
Z8C_TMR_TICK3:  equ     14h

; Write GPIOSEL with the strapped address 1-7 for both GPIO and SPI.
Z8C_IOX_GPIOSEL: equ    20h
Z8C_IOX_DDRA:   equ     21h
Z8C_IOX_DDRB:   equ     22h
Z8C_IOX_GPIOA:  equ     23h
Z8C_IOX_GPIOB:  equ     24h
Z8C_IOX_PUEA:   equ     25h
Z8C_IOX_PUEB:   equ     26h

; Only odd addresses support SPI. Each chip keeps its own settings.
Z8C_IOX_SPIEN:  equ     28h
Z8C_IOX_SPICFG: equ     29h
Z8C_IOX_SPI1:   equ     2ah
Z8C_IOX_SPI2:   equ     2bh
Z8C_IOX_SPI3:   equ     2ch
Z8C_IOX_SPI4:   equ     2dh
Z8C_IOX_FAST:   equ     10h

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
; Core DMA transport & shared mailbox helpers
; ============================================================================

; Clear all 12 mailbox bytes. Return HL = z8c_mb and A = B = 0. Preserve DE.
z8c_mb_clear:
        ld      hl, z8c_mb
        push    hl
        ld      b, 12
        xor     a
z8c_clear_byte:
        ld      (hl), a
        inc     hl
        djnz    z8c_clear_byte
        pop     hl
        ret

; Set Z if port 07h replies with A5h.
z8c_dma_probe:
        in      a, (Z8C_DMA_PORT)
        cp      Z8C_DMA_MAGIC
        ret

; Check once before using DMA and halt with a diagnostic if absent.
z8c_dma_require:
        call    z8c_dma_probe
        ret     z
        ld      hl, z8c_dma_missing_msg
        call    z8c_con_puts
        call    z8c_con_crlf
        halt

z8c_dma_missing_msg:
        db      "z80ctrl DMA not available", 0

; Select HL as the active mailbox after checking Z8C_FEAT_SET_MB. Clobbers AF.
; Restore z8c_mb before calling wrappers or returning to a caller that uses it.
z8c_dma_set_mb:
        ld      a, i                    ; Save IFF2 in P/V across the three writes
        di
        ld      a, Z8C_CMD_SET_MB
        out     (Z8C_DMA_PORT), a
        ld      a, l
        out     (Z8C_DMA_PORT), a
        ld      a, h
        out     (Z8C_DMA_PORT), a
        ret     po
        ei
        ret

; Execute raw port 07h DMA command
;   IN:  A = command, parameters in the active mailbox
;   Preserves registers and flags.
z8c_dma_raw:
        out     (Z8C_DMA_PORT), a       ; The reply is in guest RAM when OUT completes
        ret

; Execute DMA command with status byte at mailbox +0
;   IN:  A = command, parameters in z8c_mb
;   OUT: A = status, Z set iff 0, HL = z8c_mb. Preserves DE.
z8c_dma_exec:
        out     (Z8C_DMA_PORT), a
        ld      hl, z8c_mb
        ld      a, (hl)
        or      a
        ret

; Execute DMA disk command with status byte at mailbox +1
;   IN:  A = command, parameters in z8c_mb
;   OUT: A = status, Z set iff 0, HL = z8c_mb. Preserves DE.
z8c_disk_exec:
        out     (Z8C_DMA_PORT), a
        ld      hl, z8c_mb
        ld      a, (z8c_mb + 1)         ; Disk commands keep the unit at +0 and return status at +1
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
        out     (c), a                  ; Select an RTC, timer, GPIO or SPI function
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

; Exchange B bytes in place. Set SPIEN and SPICFG first, with matching length.
;   IN: C = selector port, A = SPI1-4 selector, B = 1..16, HL = buffer
;   OUT: B = 0, HL advanced by length, C preserved, AF and D clobbered.
; Invalid lengths cause no I/O.
z8c_iox_spi:
        ld      d, a
        ld      a, b
        dec     a
        cp      16
        ret     nc
        out     (c), d                  ; Reselecting before INIR would discard the reply
        inc     c
        push    bc
        push    hl
        otir
        pop     hl
        pop     bc
        inir
        dec     c
        ret

; ============================================================================
; System and timer DMA wrappers (results in z8c_mb, HL = z8c_mb)
; ============================================================================

; Query system info (Z8C_CMD_SYSINFO -> z8c_mb+0..9)
z8c_sys_info:
        call    z8c_mb_clear
        ld      a, Z8C_CMD_SYSINFO
        jp      z8c_dma_exec

; Set Z80 clock divider (IN: A = clkdiv >= 2)
z8c_sys_clkdiv:
        push    af
        call    z8c_mb_clear
        pop     af
        ld      (z8c_mb + 2), a
        ld      a, Z8C_CMD_CLKDIV
        jp      z8c_dma_exec

; Set UART baud rate (IN: B = uart 0..1, A = SER_BAUD* 5-bit code)
z8c_sys_baud:
        push    af
        push    bc
        call    z8c_mb_clear
        pop     bc
        pop     af
        ld      (z8c_mb + 2), a
        ld      a, b
        ld      (z8c_mb + 1), a
        ld      a, Z8C_CMD_BAUD
        jp      z8c_dma_exec

; Fetch .PRG CLI args (IN: HL = buf, DE = maxlen -> A = status, B = argc, DE = buf)
z8c_sys_args:
        push    hl
        push    de
        call    z8c_mb_clear
        pop     de
        pop     bc
        ld      (z8c_mb + 2), bc        ; Address of the packed argument strings
        ld      (z8c_mb + 4), de        ; Capacity includes the trailing NUL of each string
        ld      a, Z8C_CMD_ARGS
        call    z8c_dma_exec
        ld      de, (z8c_mb + 2)
        push    af                      ; Keep DMA status in AF while returning the argument count
        ld      a, (z8c_mb + 1)
        ld      b, a
        pop     af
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

; Query 50 Hz timer (Z8C_CMD_TMRGET -> z8c_mb+0..11)
z8c_tmr_get:
        call    z8c_mb_clear
        ld      a, Z8C_CMD_TMRGET
        jp      z8c_dma_exec

; Set 50 Hz timer (caller populates z8c_mb+1 flags, +4..7 ticks, +8..11 secs)
z8c_tmr_set:
        ld      a, Z8C_CMD_TMRSET
        jp      z8c_dma_exec

; ============================================================================
; RTC & NVRAM DMA wrappers
; ============================================================================

; Read RTC BCD clock (Z8C_CMD_RTCGET -> z8c_mb+1..7 BCD, +8 nvram_size)
z8c_rtc_get:
        call    z8c_mb_clear
        ld      a, Z8C_CMD_RTCGET
        jp      z8c_dma_exec

; Set RTC BCD clock (caller populates z8c_mb+1..7 BCD)
z8c_rtc_set:
        ld      a, Z8C_CMD_RTCSET
        jp      z8c_dma_exec

; Read RTC NVRAM byte (IN: A = index -> A = status, B = value, C = size)
z8c_nvram_rd:
        push    af
        call    z8c_mb_clear
        pop     af
        ld      (z8c_mb + 1), a
        ld      a, Z8C_CMD_NVMRD
        call    z8c_dma_exec
        push    af                      ; Load the extra return registers without disturbing status in AF
        ld      a, (z8c_mb + 2)
        ld      b, a
        ld      a, (z8c_mb + 3)
        ld      c, a
        pop     af
        ret

; Write RTC NVRAM byte (IN: A = index, E = value -> A = status)
z8c_nvram_wr:
        push    af
        push    de
        call    z8c_mb_clear
        pop     de
        pop     af
        ld      (z8c_mb + 1), a
        ld      a, e
        ld      (z8c_mb + 2), a
        ld      a, Z8C_CMD_NVMWR
        jp      z8c_dma_exec

; ============================================================================
; Disk & CP/NET DMA wrappers
; ============================================================================

; Refresh numbered disk images (OUT: A = status, B = mounted-unit mask)
z8c_disk_init:
        call    z8c_mb_clear
        ld      a, Z8C_CMD_DKINIT
        call    z8c_disk_exec
        push    af
        ld      a, (z8c_mb + 11)
        ld      b, a
        pop     af
        ret

; Query disk unit info (IN: A = unit 0..7 -> A = status, z8c_mb+0..11)
z8c_disk_info:
        ld      c, Z8C_CMD_DKINFO
        jr      z8c_unit_info

; Query a 137-byte sector image (IN: A = unit -> +4..7 file bytes, +11 flags)
z8c_floppy_info:
        ld      c, Z8C_CMD_FLOPINFO
; A = unit, C = info opcode. Returns status in A and metadata in z8c_mb.
z8c_unit_info:
        push    af
        call    z8c_mb_clear
        pop     af
        ld      (z8c_mb + 0), a
        ld      a, c
        jp      z8c_disk_exec

; For a 512-byte transfer, set unit at +0, buffer at +2..3 and LBA at +4..7.
z8c_disk_read:
        ld      a, Z8C_CMD_DKREAD
        jp      z8c_disk_exec

z8c_disk_write:
        ld      a, Z8C_CMD_DKWRITE
        jp      z8c_disk_exec

; ============================================================================
; Native FatFs DMA wrappers
; ============================================================================

; Execute pre-populated FatFs command (IN: A = Z8C_CMD_F*)
z8c_fat_exec:
        jp      z8c_dma_exec

; Shared path-only helper (IN: C = cmd, HL = path)
z8c_fat_path1:
        push    bc
        push    hl
        call    z8c_mb_clear
        pop     de
        ld      (z8c_mb + 4), de
        pop     bc
        ld      a, c
        jp      z8c_dma_exec

; Shared read/write helper (IN: C = cmd, A = handle, HL = buf, DE = len -> BC = actual)
z8c_fat_rw:
        push    bc
        push    af
        push    hl
        push    de
        call    z8c_mb_clear
        pop     de
        pop     hl
        ld      (z8c_mb + 4), hl
        ld      (z8c_mb + 6), de
        pop     af
        ld      (z8c_mb + 1), a
        pop     bc
        ld      a, c
        call    z8c_dma_exec
        ld      bc, (z8c_mb + 6)        ; On return the length field holds the bytes actually transferred
        ret

; Open file (IN: HL = path, A = FA_* -> A = status, B = handle)
z8c_fat_open:
        push    af
        push    hl
        call    z8c_mb_clear
        pop     de
        ld      (z8c_mb + 4), de
        pop     af
        ld      (z8c_mb + 2), a
        ld      a, Z8C_CMD_FOPEN
        call    z8c_dma_exec
        push    af                      ; Keep status and Z while returning the handle in B
        ld      a, (z8c_mb + 1)
        ld      b, a
        pop     af
        ret

; Close file handle (IN: A = handle or 0ffh for all)
z8c_fat_close:
        push    af
        call    z8c_mb_clear
        pop     af
        ld      (z8c_mb + 1), a
        ld      a, Z8C_CMD_FCLOSE
        jp      z8c_dma_exec

; Read file bytes (IN: A = handle, HL = buf, DE = len -> A = status, BC = read)
z8c_fat_read:
        ld      c, Z8C_CMD_FREAD
        jr      z8c_fat_rw

; Write file bytes (IN: A = handle, HL = buf, DE = len -> A = status, BC = written)
z8c_fat_write:
        ld      c, Z8C_CMD_FWRITE
        jr      z8c_fat_rw

; Seek to the 32-bit byte offset in DE:HL. A is the file handle.
z8c_fat_seek:
        push    af
        push    de
        push    hl
        call    z8c_mb_clear
        pop     de                      ; low word of the byte offset
        ld      (z8c_mb + 8), de
        pop     de                      ; high word of the byte offset
        ld      (z8c_mb + 10), de
        pop     af
        ld      (z8c_mb + 1), a
        ld      a, Z8C_CMD_FSEEK
        jp      z8c_dma_exec

; Stat path at HL. DE is a 22-byte result buffer or zero to omit it.
z8c_fat_stat:
        push    hl
        push    de
        call    z8c_mb_clear
        pop     de
        pop     bc
        ld      (z8c_mb + 4), bc
        ld      (z8c_mb + 6), de
        ld      a, Z8C_CMD_FSTAT
        jp      z8c_dma_exec

; Open directory (IN: HL = path -> A = status, B = dir handle)
z8c_fat_opendir:
        ld      c, Z8C_CMD_FOPENDIR
        call    z8c_fat_path1
        push    af
        ld      a, (z8c_mb + 1)
        ld      b, a
        pop     af
        ret

; Read next directory entry (IN: A = dir handle, HL = 22-byte statbuf)
; On success, a NUL at statbuf + 9 (first name byte) marks end of directory.
z8c_fat_readdir:
        push    af
        push    hl
        call    z8c_mb_clear
        pop     de
        ld      (z8c_mb + 4), de
        pop     af
        ld      (z8c_mb + 1), a
        ld      a, Z8C_CMD_FREADDIR
        jp      z8c_dma_exec

; Close directory handle (IN: A = dir handle)
z8c_fat_closdir:
        push    af
        call    z8c_mb_clear
        pop     af
        ld      (z8c_mb + 1), a
        ld      a, Z8C_CMD_FCLOSDIR
        jp      z8c_dma_exec

; Create directory (IN: HL = path)
z8c_fat_mkdir:
        ld      c, Z8C_CMD_FMKDIR
        jp      z8c_fat_path1

; Unlink file or empty directory (IN: HL = path)
z8c_fat_unlink:
        ld      c, Z8C_CMD_FUNLINK
        jp      z8c_fat_path1

; Rename path (IN: HL = old path, DE = new path)
z8c_fat_rename:
        push    hl
        push    de
        call    z8c_mb_clear
        pop     de
        pop     bc
        ld      (z8c_mb + 4), bc
        ld      (z8c_mb + 6), de
        ld      a, Z8C_CMD_FRENAME
        jp      z8c_dma_exec

; Get current working directory (IN: HL = buf, DE = maxlen)
z8c_fat_getcwd:
        push    hl
        push    de
        call    z8c_mb_clear
        pop     de
        pop     bc
        ld      (z8c_mb + 4), bc
        ld      (z8c_mb + 6), de
        ld      a, Z8C_CMD_FGETCWD
        jp      z8c_dma_exec

; Query free space (IN: HL = path or 0 -> z8c_mb+6 csize, +8..11 free KiB)
z8c_fat_getfree:
        ld      c, Z8C_CMD_FGETFREE
        jp      z8c_fat_path1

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
