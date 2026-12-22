;****************************************************************************
;                               Z S D O S
;   A CP/M 2.2 compatible replacement Basic Disk Operating System (BDOS)
;
;     Copyright (C) 1986,7,8 by:
;
;          Harold F. Bower        and       Cameron W. Cotrill
;
;         7914 Redglobe Ct.                2160 N.W. 159th Place
;         Severn, MD 21144-1048            Beaverton, OR  97006
;         USA.                             USA.
;
;       HalBower@worldnet.att.net         ccotrill@symantec.com
;
;   This program is free software; you can redistribute it and/or modify
;   it under the terms of the GNU General Public License as published by
;   the Free Software Foundation; either version 2 of the License, or
;   (at your option) any later version.
;
;   This program is distributed in the hope that it will be useful,
;   but WITHOUT ANY WARRANTY; without even the implied warranty of
;   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
;   General Public License (file LICENSE.TXT) for more details.
;
;   You should have received a copy of the GNU General Public License
;   along with this program; if not, write to the Free Software
;   Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
;---------------------------------------------------------------------------
; ZSDOS is a CP/M 2.2 compatable BDOS replacement that contains numerous
; enhancements.  It is based on P2DOS 2.1 by HAJ Ten Brugge and revisions
; to P2DOS made by Harold F. Bower, Benjamin Ho, and Cameron W. Cotrill.
; Several good ideas from both CP/M Plus(tm) and ZRDOS(tm) have been added.
; The authors wish to thank Bridger Mitchell of Plu*Perfect Systems for
; suggesting we put our heads together, for reviewing the efforts, and for
; suggesting better methods for coding some sections.  Thanks also to Joe
; Wright of Alpha Systems for his review and suggestions, as well as
; squeezing a few more bytes for us.

; Support for Plu*Perfect'a BackGrounder ii(tm) and ZDS DateStamper(tm) is
; included, as well as support for ZCPR/BGii WHEEL and PATH.
; ZSDOS is compatable with NZCOM by Joe Wright of Alpha Systems.

; ZSDOS is designed for Z80 compatible processors ONLY!!!
; ZSDOS is coded to run in Z280 protected mode and may be ROMmed.

; LEGAL DEPARTMENT:   P2DOS was written by H.A.J. Ten Brugge,  ZSDOS
; modifications were by Cameron W. Cotrill and Harold F. Bower.
; ZDDOS modifications were done by Carson Wilson, Cameron W. Cotrill
; and Harold F. Bower.

; No author assumes responsibility or liability in the use of this
; program or any of its support utilities.

; P2DOS is Copyright (C) 1985 by H.A.J. Ten Brugge  - All Rights Reserved
;       H.A.J. Ten Brugge
;       F. Zernikestraat 207
;       7553 EC Hengelo
;       Netherlands
; Permission to use P2DOS code in ZSDOS granted to Harold F. Bower and
;   Cameron W. Cotrill in letter 28 March 1988

;   Code sections marked (bm) are revisions suggested by Bridger Mitchell.
;   Code sections marked (bh) are from SUPRBDOS mods to P2DOS by Benjamin Ho.
;   Code sections marked (crw) are revisions to support internal datestamper
;      and are Copyright (C) 1988 by Carson Wilson.

; z80ctrl standalone build from RomWBW ZSDOS 1.1, Source/ZSDOS/zsdos.z80.
; RomWBW revision be6c515459f5074bfda0ee293c3d31397cb5db44.
; The console and random-record routines come from that source. Named BEGIN
; and END fences identify the adaptations for z80ctrl's monitor, FAT and BIOS.

; BEGIN z80ctrl: Runtime header and service vectors -----------------------

; The file header is consumed by the monitor before loading the payload.
kernel:         equ     0f100h                  ; Kernel header address used by ZSDOS utilities
                org     kernel-3-7              ; Allow for bootstrap jump and seven-byte file header
                db      'Z8ZS',7                ; Runtime signature and layout revision
                dw      bootstrap               ; First payload byte and execution address
bootstrap:
                jp      cboot
zsdos:          db      'ZSDOS '                ; Keep the six-byte ID ahead of the CALL 5 entry
start:          jp      entry
errors:         dw      disk_error              ; Bad sector
                dw      disk_error              ; Drive select error
                dw      disk_error              ; Drive write-protected
                dw      disk_error              ; File read-only
path:           dw      0                       ; shared FAT directories are configured at the monitor
wheel:          dw      0                       ; No wheel byte in the standalone environment
flags:          db      0                       ; Bit 2 preserves temporary drive protection on reset
gstime:         dw      clock_service           ; Get/set clock vector
; Last-access, create and update stamp hooks
                dw      unavailable,unavailable,unavailable
getstv:         dw      unavailable             ; Get-file-stamps hook
putstv:         dw      put_mtime               ; Set-file-stamps hook
                dw      unavailable,0           ; Disable-stamping and unload hooks

; END z80ctrl: Runtime header and service vectors -------------------------

ramlow:         equ     0
iobyte:         equ     ramlow+0003h
contc:          equ     03h                     ; Key to generate warm boot
conth:          equ     08h                     ; Backspace
tab:            equ     09h                     ; Tab
lf:             equ     0ah                     ; Line feed
cr:             equ     0dh                     ; Carriage return
contp:          equ     10h                     ; Set/reset print flag
contr:          equ     12h                     ; Retype line
conts:          equ     13h                     ; Stop console output
contx:          equ     18h                     ; Delete line (backspaces)
contu:          equ     15h                     ; Same as Control-X
rubout:         equ     7fh                     ; Delete last char

; BEGIN z80ctrl: CALL 5 dispatch and FAT services -------------------------

; CALL 5
;   C = function, DE = operand. Use IX to address the FCB while the handler runs.
;   Preserve the caller's IX and DE as in the non-PICKEY ZSDOS build.
entry:          ld      (arword),de             ; Save the operand where the AVR can read it
                ld      (saved_de),de           ; Restore the caller's DE on exit
                ld      (saved_sp),sp
                ld      sp,stack_top            ; Run BDOS handlers on the kernel stack
                push    ix
                push    de
                pop     ix                      ; IX addresses the caller's FCB for indexed operations
                ld      a,c
                ld      (funct),a               ; Keep the original number for forwarded calls
                ld      hl,0
                ld      (pexit),hl              ; Default return value for a local no-op
                ld      hl,dos_exit
                push    hl                      ; Handlers return through dos_exit
                cp      49                      ; Functions 0 through 48 index the table directly
                jr      c,dispatch
                cp      98                      ; Skip the gap before the extended functions
                ret     c
                cp      104                     ; Last supported function is 103
                ret     nc
                sub     49                      ; Map 98 through 103 to table entries 49 through 54
dispatch:
                ld      c,a
                ld      b,0
                ld      hl,commands
                add     hl,bc                   ; Two bytes per handler address
                add     hl,bc
                ld      a,(hl)                  ; Fetch the handler into HL
                inc     hl
                ld      h,(hl)
                ld      l,a
                ld      a,c
                cp      12                      ; Functions 0 through 11 return their byte in A
                jr      nc,dispatch_arg
                ld      bc,save_a
                push    bc                      ; Save that byte before restoring the caller's stack
dispatch_arg:
                ld      a,e                     ; Console handlers take the byte operand in A or C
                ld      c,e
                jp      (hl)                    ; Dispatch with DE and IX still pointing to the operand

; Function table
;   Entries 0..48 have their BDOS numbers. Entries 49..54 serve functions 98..103.
commands:
                dw      error5                  ;   0  Warm boot (BIOS) with ERMODE clear
                dw      cmnd01                  ;   1  Console input
                dw      wrcon                   ;   2  Console output
                dw      reader                  ;   3  Reader input (BIOS)
                dw      punch                   ;   4  Punch output (BIOS)
                dw      list                    ;   5  List output (BIOS)
                dw      cmnd06                  ;   6  Direct console I/O
                dw      cmnd07                  ;   7  Get I/O byte
                dw      cmnd08                  ;   8  Set I/O byte
                dw      cmnd09                  ;   9  Print string
                dw      cmnd10                  ;  10  Read console buffer
                dw      cmnd11                  ;  11  Get console status
                dw      version                 ;  12  Return version number
                dw      reset_drives            ;  13  Reset disk system
                dw      select_drive            ;  14  Select disk
                dw      file_call               ;  15  Open file
                dw      file_call               ;  16  Close file
                dw      search_dates            ;  17  Search for first
                dw      search_dates            ;  18  Search for next
                dw      file_call               ;  19  Delete file
                dw      file_call               ;  20  Read sequential
                dw      file_call               ;  21  Write sequential
                dw      file_call               ;  22  Make file
                dw      file_call               ;  23  Rename file
                dw      file_call               ;  24  Return login vector
                dw      get_drive               ;  25  Return current disk
                dw      set_dma                 ;  26  Set DMA address
                dw      get_alv                 ;  27  Get address allocation vector
                dw      set_ro                  ;  28  Write protect disk
                dw      file_call               ;  29  Get R/O vector
                dw      file_call               ;  30  Set file attributes
                dw      get_dpb                 ;  31  Get disk parameter block address
                dw      user_number             ;  32  Get/set user code
                dw      file_call               ;  33  Read random
                dw      file_call               ;  34  Write random
                dw      file_call               ;  35  Compute file size
                dw      random_record           ;  36  Set random record
                dw      reset_mask              ;  37  Reset multiple drive
                dw      noop                    ;  38  Unused
                dw      noop                    ;  39  Get fixed disk vector (zero for FAT drives)
                dw      file_call               ;  40  Write random with zero fill
                dw      noop                    ;  41  Unused
                dw      noop                    ;  42  Unused
                dw      noop                    ;  43  Unused
                dw      noop                    ;  44  Unused
                dw      error_mode              ;  45  Set Error Mode
                dw      noop                    ;  46  Unused
                dw      get_dma                 ;  47  Return DMA
                dw      zs_version              ;  48  Return DOS version
                dw      clock_get               ;  98  Get Time
                dw      clock_set               ;  99  Set Time
                dw      get_flags               ; 100  Get Flags
                dw      set_flags               ; 101  Set Flags
                dw      stamp_get               ; 102  Get Stamp
                dw      stamp_set               ; 103  Put Stamp

; Common function returns
;   Console handlers return A. Word functions use HL. Both finish at dos_exit.
save_a:         ld      l,a                     ; Zero-extend a byte result
                ld      h,0
save_hl:
                ld      (pexit),hl              ; Save the result for dos_exit
                ret
dos_exit:
                pop     ix
                ld      sp,(saved_sp)           ; Switch back to the application's stack
                ld      de,(saved_de)
                ld      hl,(pexit)              ; Return the word in HL and its bytes in B and A
                ld      a,l
                ld      b,h
                ret

; Version, disk parameters, current DMA address, drive and user
version:        ld      hl,22h                  ; Report CP/M 2.2 to ordinary applications
                jr      save_hl
zs_version:     ld      hl,5311h                ; Report ZSDOS 1.1 to ZSDOS-aware utilities
                jr      save_hl
get_dpb:        ld      hl,dpb                  ; Address of the fixed disk parameter block
                jr      save_hl
get_dma:        ld      hl,(dma)                ; Return the application's record buffer
                jr      save_hl
set_dma:        ld      hl,(dma)
                or      a
                sbc     hl,de
                ret     z                       ; Repeated function 26 needs no new setting
                ld      (dma),de
                ld      hl,selected_valid
                res     1,(hl)
                ret
get_drive:      ld      a,(drive)
                jr      save_a
user_number:
                ld      hl,user
                inc     a                       ; FFh wraps to zero for a user-number query
                ld      a,(hl)
                jr      z,save_a                ; Return the current user without changing it
                ld      a,e
                and     1fh                     ; ZSDOS accepts users 0 through 31
                ld      (hl),a
                ret
error_mode:     ld      hl,ermode
                cp      (hl)
                ret     z
                ld      (hl),a
                ld      hl,selected_valid
                res     3,(hl)
                ret

; ZSDOS configuration byte
get_flags:      ld      a,(flags)
                jr      save_a
set_flags:
                and     04h                     ; retain temporary R/O on reset
                ld      (flags),a
                jp      save_a

; Clock and file-stamp vectors
;   Programs may install their own handlers in the ZSDOS header.
clock_get:      ld      c,0                     ; C = 0 reads the clock
                jr      clock_jump
clock_set:      ld      c,1                     ; C = 1 sets the clock
clock_jump:
                ld      hl,(gstime)             ; Use the installed ZSDOS clock vector
                call    jump_hl
                jr      save_a
clock_service:
                ld      a,c
                add     a,80h                   ; Shared mailbox calendar read/write
                call    submit
                ld      a,l                     ; Return the service status in A
                ret
stamp_get:      ld      hl,(getstv)             ; Honor the installed get-stamps vector
                jr      stamp_jump
stamp_set:      ld      hl,(putstv)             ; Honor the installed put-stamps vector
stamp_jump:
                call    jump_hl
                jp      save_a
jump_hl:        jp      (hl)
unavailable:
                ld      a,0ffh                  ; Standard failure result for an unavailable hook
                ret

; FAT file operations
;   HL = AVR reply. On a disk error, H is the error class and L is FFh.
file_call:
                ld      a,(funct)               ; Pass the original function number to the AVR
                call    submit
                ld      a,l
                cp      0ffh                    ; FFh in L can mean a miss or a disk error
                ret     nz
                ld      a,h
                or      a
                ret     z                       ; ordinary filename miss
                cp      5
                jr      c,error_class_valid
                ld      h,1                     ; Invalid reason is a sector error
                ld      (pexit),hl
                ld      a,h
error_class_valid:
                ld      b,a                     ; error class 1..4
                                                ; Public vector order is sector, select, drive R/O, file R/O.
                cp      1                       ; Class 1 uses the first vector (sector error)
                jr      z,vector_index
                inc     a                       ; Classes 2 and 3 select drive and file protection
                cp      5
                jr      nz,vector_index
                ld      a,2                     ; Class 4 uses the second vector (select error)
vector_index:
                dec     a
                add     a,a                     ; Two-byte index for both the vector and message
                ld      e,a
                ld      d,0
                ld      hl,errors
                add     hl,de
                ld      a,(hl)
                inc     hl
                ld      h,(hl)
                ld      l,a
                push    hl                      ; Save the handler while looking up its message
                ld      hl,error_messages
                add     hl,de
                ld      e,(hl)                  ; Pass the matching dollar-terminated string in DE
                inc     hl
                ld      d,(hl)
                pop     hl
                jp      (hl)                    ; Enter the installed error handler with B = class

; Submit through CTRL/DATA with live FCB and record addresses.
submit:         push    bc
                push    af
                cp      15
                jr      c,select_dma_check
                cp      24
                jr      c,select_fcb_check
                cp      30
                jr      z,select_fcb_check
                cp      33
                jr      c,select_dma_check
                cp      37
                jr      c,select_fcb_check
                cp      40
                jr      z,select_fcb_check
                cp      103
                jr      nz,select_dma_check
select_fcb_check:
                cp      18
                jr      z,select_dma_check
                ld      hl,(arword)
                ld      de,(selected_fcb)
                ld      a,(selected_valid)
                bit     0,a
                jr      z,select_fcb
                or      a
                sbc     hl,de
                jr      z,select_dma_check
select_fcb:     ld      hl,(arword)
                ld      (selected_fcb),hl
                ld      a,51h
                out     (05h),a
                ld      a,l
                out     (06h),a
                ld      a,h
                out     (06h),a
                ld      hl,selected_valid
                set     0,(hl)
select_dma_check:
                ld      a,(selected_valid)
                cp      0fh
                jr      z,select_state_done     ; All settings are already current
                bit     1,a
                jr      nz,select_complete
                ld      a,52h
                out     (05h),a
                ld      hl,(dma)
                ld      a,l
                out     (06h),a
                ld      a,h
                out     (06h),a
                ld      hl,selected_valid
                set     1,(hl)
select_complete:
                ld      hl,selected_valid
                bit     2,(hl)
                jr      nz,select_mode_check
                ld      a,50h
                out     (05h),a
                ld      a,28
                out     (06h),a
                ld      a,(rodsk)
                out     (06h),a
                call    check_setting
                jp      nz,submit_setup_failed
                set     2,(hl)
select_mode_check:
                bit     3,(hl)
                jr      nz,select_state_done
                ld      a,50h
                out     (05h),a
                ld      a,45
                out     (06h),a
                ld      a,(ermode)
                out     (06h),a
                call    check_setting
                jp      nz,submit_setup_failed
                set     3,(hl)
select_state_done:
                pop     af
                ld      b,a
                sub     20
                cp      2
                jr      c,submit_sequential
                sub     13
                cp      2
                jr      c,submit_random
                ld      a,b
                ld      a,50h
                out     (05h),a
                ld      a,b
                out     (06h),a
                cp      15
                jr      z,submit_user
                cp      22
                jr      z,submit_user
                cp      17
                jr      z,submit_user
                cp      14
                jr      z,submit_byte
                cp      37
                jr      z,submit_word
                cp      39
                jr      z,submit_word
                cp      80h
                jr      z,submit_word
                cp      81h
                jr      z,submit_word
                cp      103
                jr      nz,submit_reply
                ld      hl,packed_stamp
                jr      submit_send_word
submit_word:    ld      hl,(arword)
submit_send_word:
                ld      a,l
                out     (06h),a
                ld      a,h
                out     (06h),a
                jr      submit_reply
submit_byte:    ld      a,(arword)
                out     (06h),a
                jr      submit_reply
submit_user:    ld      a,(user)
                out     (06h),a
                jr      submit_reply
submit_random:  add     a,2
submit_sequential:
                add     a,54h
submit_record:  out     (05h),a
                in      a,(06h)                 ; Ordinary records need only the low status
                ld      l,a
                ld      h,0
                cp      0ffh
                jr      nz,submit_record_done
                in      a,(06h)                 ; Extended failures retain their reason
                ld      h,a
submit_record_done:
                ld      (pexit),hl
                pop     bc
                ret
submit_reply:   in      a,(06h)
                ld      l,a
                in      a,(06h)
                ld      h,a
                ld      (pexit),hl
                pop     bc
                ret

; Verify both status bytes before marking a setting current.
; Preserves HL, returns NZ on failure.
check_setting:  in      a,(06h)
                ld      c,a
                in      a,(06h)
                or      c
                ret

submit_setup_failed:
                pop     af
                ld      hl,01ffh
                jr      submit_record_done

; Default disk-error handler
;   B = error class, DE = message. Function 45 controls printing and return.
disk_error:
                ld      a,(ermode)
                rrca                            ; Bit 0 suppresses the diagnostic
                push    bc
                call    nc,cmnd09
                pop     bc
                ld      a,(ermode)
                bit     1,a                     ; Bit 1 returns the error directly to the caller
                ret     nz
                dec     b                       ; a bad sector permits operator acknowledgment
                jr      nz,error5
error_key:
                call    dcio1                   ; Drain typeahead before waiting for acknowledgment
                or      a
                jr      nz,error_key
                call    getch
                cp      contc
                ret     nz                      ; Ctrl-C requests a warm boot
error5:         xor     a
                ld      (ermode),a              ; Clear error mode before returning to the monitor
                rst     0
error_messages: dw      bad_sector,no_drive,drive_ro,file_ro
bad_sector:     db      13,10,'ZSDOS bad sector',13,10,'$'
no_drive:       db      13,10,'ZSDOS no drive',13,10,'$'
drive_ro:       db      13,10,'ZSDOS drive W/P',13,10,'$'
file_ro:        db      13,10,'ZSDOS file W/P',13,10,'$'

; Select the default drive
select_drive:
                call    file_call
                ld      a,(pexit+1)             ; Check the high-byte error class before changing drive
                or      a
                ret     nz
                ld      a,(arword)
                ld      (drive),a               ; Commit the drive selected by the AVR
                ret

; Reset drives
;   Function 13 resets drive and DMA. Function 37 enters at reset_mask with DE = mask.
reset_drives:
                call    file_call
                ld      a,(pexit+1)
                or      a
                ret     nz
                ld      (drive),a               ; Commit defaults only after a successful reset
                ld      (selected_valid),a
                ld      hl,80h
                ld      (dma),hl
                ld      de,0ffffh
                jr      reset_protection
reset_mask:
                call    file_call
                ld      a,(pexit+1)
                or      a
                ret     nz
                ld      de,(arword)
reset_protection:
                ld      a,(flags)
                bit     2,a                     ; Keep temporary write protection when bit 2 is set
                ret     nz
                ld      a,e
                cpl
                ld      hl,rodsk
                and     (hl)
                ld      (hl),a
                ld      hl,selected_valid
                res     2,(hl)
                ret

; Get allocation vector for the selected drive
get_alv:
                call    file_call               ; Ask the AVR to validate the drive
                ld      hl,(pexit)
                ld      a,h
                or      l
                ret     nz                      ; Keep any error returned by the AVR
                ld      hl,alvec                ; Return a guest address for the allocation vector
                jp      save_hl

; Write-protect the selected drive
set_ro:         ld      a,(drive)
                ld      b,a
                inc     b
                xor     a
                scf                             ; Rotate a single bit into the current drive position
set_ro_bit:
                rla
                djnz    set_ro_bit
                ld      hl,rodsk
                or      (hl)
                ld      (hl),a                  ; Add this drive to the temporary R/O mask
                ld      hl,selected_valid
                res     2,(hl)
                ret

; END z80ctrl: CALL 5 dispatch and FAT services ---------------------------

; ZSDOS function 36: Set random record from the sequential position
random_record:
                ld      hl,32                   ; Use the current record at FCB offset 32
                call    calrrc                  ; Return the random record in B, C and D (high to low)
                ld      (ix+33),d               ; Store the three-byte record number low byte first
                ld      (ix+34),c
                ld      (ix+35),b
                ret
maxext:         equ     1fh

; Calculate Random Record
;   DE = FCB, HL = offset of the record byte. Return the 24-bit record in B:C:D.
calrrc:         add     hl,de                   ; Pointer to FCB+15 or FCB+32
                ld      a,(hl)                  ; Get record number
                ld      hl,12                   ; Offset to extent number
                add     hl,de                   ; Get pointer to extent byte
                ld      d,a                     ; Save record number
                ld      a,(hl)                  ; Get extent byte
                and     maxext                  ; Mask it 000eeeee
                rl      d                       ; Shift MSB in Carry Cy=R, d=rrrrrrr0
                adc     a,0                     ; Add Carry 00xeeeex
                rra                             ; Shift 1 time (16 bits) 000xeeee
                rr      d                       ; D=xrrrrrrr
                ld      c,a                     ; Save ISB
                inc     hl                      ; Increment to data module number
                inc     hl
                ld      a,(hl)                  ; Get data module number 00mmmmmm
                rrca                            ; Divide module by 16
                rrca
                rrca
                rrca
                push    af                      ; Save it mmmm00mm
                and     03h                     ; Mask for maximum module
                ld      b,a                     ; Save it 000000mm
                pop     af                      ; Get LSB
                and     0f0h                    ; Mask it mmmm0000
                add     a,c                     ; Add with ISB mmmxeeee
                ld      c,a                     ; Save ISB
                ret     nc                      ; No carry then return
                inc     b                       ; Increment MSB 000000mm
                ret                             ; And return to caller
                                                ; 000000mm mmmxeeee xrrrrrrr

; ZSDOS console routines, assembled with the upstream Ctrl-R retype option enabled.
; The optional BGPTCH0 patch label is omitted.
cmnd01:         call    getch                   ; Get character (and test it  jww)
                ret     c                       ; Less than space, exit
putch:          push    hl                      ; Save regs for other calls
                call    wrcon                   ; Echo character
                pop     hl
                ret

; Direct Console Input/Output
;  Call with Char in C and E - Enhanced to CP/M-3 Spec
;  Checks ZSDOS typeahead for reliable console I/O under all conditions
;  as per a suggestion by Bridger Mitchell.

cmnd06:         inc     e                       ; Test if get char if avail
                jr      z,dcio1                 ; Yes do input
                inc     e                       ; Test for 0FEH
                jr      z,dcio2                 ; Yes, get status
                inc     e                       ; Test for 0FDH
                jr      z,getch                 ; Yes, wait for input char
                jp      conout                  ; Else print char

; Return the selected console's typeahead slot in HL. Read 0003h each
; time because programs can change IOBYTE without calling function 8.
console_slot:   ld      a,(iobyte)
                and     3
                push    de
                ld      e,a
                ld      d,0
                ld      hl,lastch
                add     hl,de
                pop     de
                ld      a,(hl)
                ret

dcio2:          call    console_slot
                or      a
                ld      a,0001b                 ; ..preset ready
                call    z,const                 ; Get console status
                and     a                       ; Test it
                ret                             ; And return it to caller

dcio1:          call    dcio2                   ; Get console status
                ret     z                       ; Exit if no character present
                                                ; Else fall thru
; Get Character from Console

getch:          call    console_slot
                ld      (hl),0                  ; Reset last character
                or      a                       ; ..set flags
                call    z,conin                 ; Preserves HL for gcons2
                and     7fh                     ; Remove buffered flag

; Test Character
;  Exit Carry=0: CR,LF,TAB,CONTH or >= Space
;       Carry=1: All other Characters

                cp      cr                      ; Is it a carriage return?
                ret     z                       ; ..return if so
                cp      lf                      ; Is it a line feed?
                ret     z                       ; ..return if so
                cp      tab                     ; Is it a tab?
                ret     z                       ; ..return if so
                cp      conth                   ; Is it a backspace?
                ret     z                       ; ..return if so
                cp      ' '                     ; Test >=space
                ret                             ; ..and return to caller

; Set I/O Status Byte

cmnd08:         ld      (iobyte),a        ; And save it in RAM and fall through

; Get I/O Status Byte

cmnd07:         ld      a,(iobyte)        ; Get I/O byte from RAM
                ret

; Buffered Console Read

cmnd10:         ld      a,(tabcnt)
                ld      (tabcx1),a              ; Save start tab position
                inc     de
                xor     a
                ld      (de),a                  ; Set char count to zero
                inc     de                      ; Point to actual buffer start

rdbuf1:         push    de                      ; Save buffer pointer
                call    getch                   ; Get next byte from user
                pop     de
                ld      hl,rdbuf1
                push    hl                      ; Return address to stack
                ld      hl,(arword)
                ld      c,(hl)                  ; Put buffer length in C
                inc     hl                      ; And point to current length

                cp      cr

                jr      z,jzrbx                 ; Exit if CR

                cp      lf

jzrbx:          jp      z,rdbufx                ; ..or LF

                                                ; ..Not CR or LF, so fall thru to next test

; Delete Character from Buffer
;  RUB, Backspace, CR, LF are NEVER in the Buffer

rdbuf2:         cp      rubout                  ; Delete char?
                jr      z,doback                ; ..jump if so
                cp      conth                   ; Control-H also deletes
                jr      nz,rdbuf3               ; Skip to next test if no delete

doback:         ld      a,(hl)
                and     a                       ; Test if attempting del from empty line
                ret     z                       ; ..Exit if so
dobak0:         dec     de                      ; Back up to last character
                dec     (hl)                    ; Erase from buffer
                push    de                      ; Save buffer pointer
                ld      b,(hl)                  ; Get new char count
                inc     hl                      ; Point to first char
                ex      de,hl
                ld      hl,tabcnt
                ld      c,(hl)                  ; Save current Tab count
                inc     hl
                ld      a,(hl)                  ; Get starting Tab position
                dec     hl
                ld      (hl),a                  ; Init the counter
                inc     b                       ; Insure non-zero
                jr      dobak2                  ; Jump to done test

dobak1:         ld      a,(de)                  ; Get char from buffer
                call    wrcon2                  ; Counts chars
                inc     de
dobak2:         djnz    dobak1                  ; Continue count until done
                ld      a,c                     ; Get prior tab count
                sub     (hl)                    ; Get diff between new and old
                ld      b,a                     ; Set up as count
                ld      (hl),c                  ; Restore prior count
                pop     de                      ; Restore buffer pointer

; Delete B Characters from Console

                push    de                      ; Save pointer
dobak5:         ld      c,conth
                push    bc                      ; Save counter from destruction
                call    conout
                ld      c,' '
                call    conout                  ; Output backspace,space to CON: only
                ld      a,conth
                call    wrcon                   ; Now backspace CON:, counter, and printer
                pop     bc                      ; Restore counter
                djnz    dobak5                  ; Loop until all done
                pop     de                      ; Restore pointer
                ret

; Erase Buffer

rdbuf3:         cp      contu                   ; Test erase line
                jr      z,eralin                ; Do it if so
                cp      contx
                jr      nz,rdbuf4               ; Skip to next test if no erase line

eralin:         xor     a
                or      (hl)                    ; Line empty?
                ret     z                       ; Exit if so
                push    hl
                call    dobak0                  ; Else delete another (skip empty check)
                pop     hl
                jr      eralin

rdbuf4:                                         ; If CTL-R=True, do following code, else bypass

                cp      contr                   ; If ^R, type clean buffer version on console
                jr      nz,rdbuf5
                push    hl                      ; Save pointer to buffer length
                call    crout                   ; Do CR/LF
                ld      hl,tabcnt
                ld      (hl),0                  ; Init Tab count
                inc     hl
                ld      b,(hl)                  ; And get Tab offset count
                ld      a,' '
                inc     b                       ; [1.1] insure nz value
                jr      rety1a                  ; [1.1] so case of lh side of screen ok
retyp1:         call    wrcon                   ; Space off start of line
rety1a:         djnz    retyp1
                pop     hl                      ; Point to buffer length
                ld      b,(hl)                  ; Get how many chars to print
                inc     hl                      ; Restore buffer pointer
                ex      de,hl                   ; Put buffer pointer in DE
                inc     b                       ; Comp for first DJNZ
                jr      retyp3                  ; Skip to done test
retyp2:         ld      a,(de)                  ; Get char from buffer
                call    wrctl                   ; Output it
                inc     de                      ; Bump pointer
retyp3:         djnz    retyp2                  ; Loop until done
                ret

; Toggle Line Printer Echo

rdbuf5:         cp      contp                   ; Toggle printer?
                jr      nz,rdbuf6               ; Next test if not
                ld      hl,fcontp
                ld      a,(hl)                  ; Get printer echo flag
                cpl                             ; Toggle it
                ld      (hl),a                  ; Put back
                ret

; Check if Control-C is First char in BUFF and Exit if so

rdbuf6:         ld      (de),a                  ; Put character in buffer
                push    hl
                call    wrctl                   ; Echo the character
                pop     hl
                inc     (hl)                    ; Increment the character count

                ld      a,(hl)                  ; Get current length
                cp      c                       ; Test against buffer size
                jr      z,rdbufx
                dec     a                       ; Set Z flag for first character
                ld      a,(de)                  ; Get the character back
                inc     de                      ; ..and bump the pointer
                ret     nz                      ; Return if not the first character
                cp      contc                   ; Possible user abort?
                ret     nz                      ; ..return if not
                jp      error5                  ; Else jump to error reset exit

; Done with Read Console Buffer Function

rdbufx:         pop     hl                      ; Clear RDBUF1 return address
                ld      a,cr
                jr      wrcon                   ; ..and echo a CR

; Print Control Character as '^X'

wrctl:          cp      ' '                     ; Test if control char
                jr      nc,wrcon                ; Not, send it out
                cp      tab                     ; Test if Tab
                jr      z,wrcon0                ; It is, so expand with spaces
                push    af                      ; Save char
                ld      a,'^'                   ; Output a karet
                call    wrcon1                  ; No need for Tab test here
                pop     af
                add     a,40h                   ; Convert to printable
                                                ; And fall thru to WRCON

; Output char with List Echo, Tab Expansion (Function 2)

wrcon:          cp      tab                     ; Is it a Tab?
                jr      nz,wrcon1               ; ..jump if not
wrcon0:         ld      a,' '                   ; Expand Tab with spaces
                call    wrcon1                  ; Write space
                ld      a,(tabcnt)              ; Get Tab count
                and     7                       ; Test if done
                jr      nz,wrcon0               ; No then repeat
                ld      a,tab                   ; Return Tab
                ret                             ; Return to caller

wrcon1:         push    bc
                push    de                      ; Save pointers
                ld      c,a
                push    bc                      ; Save character

                call    cmnd11                  ; Test status and CONTS/CONTC
                pop     bc                      ; Get character back
                push    bc                      ; Save it again
                call    conout                  ; Output it
                pop     bc                      ; Get character back
                push    bc                      ; Save it again
                ld      a,(fcontp)              ; Get printer echo flag
                or      a                       ; Test it
                call    nz,list                 ; Non zero => output char to printer
                pop     bc                      ; Restore character
                ld      a,c                     ; Fall through to count routine
                pop     de
                pop     bc                      ; Restore pointers

; Count Characters in line as shown by f10

                ld      hl,tabcnt               ; Get pointer to Tab counter
wrcon2:         inc     (hl)                    ; Increment Tab counter
                cp      rubout                  ; Test if character = Rubout
                jr      z,wrcon3                ; Treat like Backspace
                cp      ' '
                ret     nc                      ; Ok if not Control
                cp      tab                     ; Only DOBACK ever gets Tabs through here
                jr      z,wrcon4                ; Handle differently if Tab
                cp      conth
                jr      z,wrcon3                ; Or Backspace
                inc     (hl)                    ; Must have been echoed as two chars
                cp      lf
                jr      z,wrcon3                ; ..unless it's LF
                cp      cr                      ; ..or CR
                ret     nz
                ld      (hl),2                  ; Reset Tab count
wrcon3:         dec     (hl)                    ; Decrement Tab counter
                dec     (hl)
                ret                             ; And exit

wrcon4:         ld      a,7                     ; Bumped by one already
                add     a,(hl)                  ; Tabs are every 8 spaces
                and     0f8h                    ; ...mod 8
                ld      (hl),a                  ; Save updated Tab count
                ret                             ; ..and continue

; Get Console Status - BGII uses this routine

bgconst:
cmnd11:         call    dcio2                   ; Get character present status
                ret     z                       ; ..exit if none
                call    getch                   ; Get next console char
                cp      conts                   ; Is it stop char?
                jr      nz,gcons2               ; ..jump if Not
                call    conin                   ; Get next character
                cp      contc                   ; Does the user want to exit (^C)?
                jr      nz,cmnd11               ; ..check for another character if not
                jp      error5                  ; Else jump to warm boot & clear ERMODE

gcons2:         set     7,a                     ; NUL is also a valid input byte
                ld      (hl),a                  ; Save for this console only
                ld      a,1                     ; Character present code
                ret                             ; Return to caller

; Echo CR,LF

crout:          ld      de,mcrlf                ; Fall through to output routine

; Output Message

cmnd09:         ld      a,(de)                  ; Get byte from buffer
                cp      '$'                     ; Test last byte
                ret     z                       ; Yes, then return to caller
                inc     de                      ; Point to next byte
                call    wrcon                   ; Output character
                jr      cmnd09                  ; And test again

; BEGIN z80ctrl: Kernel workspace and FAT drive geometry ------------------

mcrlf:          db      cr,lf,'$'               ; String for the console's CR/LF routine
tabcnt:         db      0                       ; Current output column for tab expansion
tabcx1:         db      0                       ; Starting column for buffered line editing
fcontp:         db      0                       ; Ctrl-P printer echo flag
lastch:         db      0,0,0,0                 ; One typeahead byte per ACIA, bit 7 = full
saved_de:       dw      0                       ; Caller's DE and SP, saved at CALL 5 entry
saved_sp:       dw      0
funct:          db      0                       ; BDOS function number before table translation
pexit:          dw      0                       ; Word returned to the application
dpb:            dw      64                      ; 64 records of 128 bytes per track
                db      6,3fh,3                 ; 8 KiB blocks and four logical extents per entry
                dw      03ffh,03ffh             ; Last allocation block and directory slot (both 1023)
                db      0f0h,0                  ; Reserve the first four blocks for the directory
                dw      0,0                     ; No checksum area or reserved tracks
alvec:          db      0f0h                    ; Four directory blocks, matching the DPB
                ds      127                     ; Remainder of the 128-byte allocation vector
                ds      96                      ; Private CALL 5 stack grows down from stack_top
stack_top:

; END z80ctrl: Kernel workspace and FAT drive geometry --------------------

; BEGIN z80ctrl: Console BIOS for four ACIAs -----------------------------

; The four IOBYTE fields select ACIA0..3 for CON, RDR, PUN and LST.
; Rotate the requested field into bits 0..1 before calling acia_port.
acia_port:      and     3
                add     a,a
                add     a,10h                   ; Even status port, data at port + 1
                ld      c,a
                ret

const:          push    bc
                ld      a,(iobyte)
                call    acia_port
                in      a,(c)
                rrca                            ; RDRF to carry
                sbc     a,a                     ; FFh ready, 00h empty
                pop     bc
                ret

conin:
bconin:         ld      a,(iobyte)
                call    acia_input
                and     7fh                     ; Strip parity only on the console
                ret

reader:         ld      a,(iobyte)
                rrca
                rrca
acia_input:     push    bc
                call    acia_port
wait_input:     in      a,(c)
                bit     0,a
                jr      z,wait_input
                inc     c
                in      a,(c)
                pop     bc
                ret

conout:
bconout:        ld      a,(iobyte)
                jr      acia_output

punch:          ld      a,(iobyte)
                rrca
                rrca
                rrca
                rrca
                jr      acia_output

list:           call    list_unit
acia_output:    push    bc
                ld      b,c                     ; Save the character while C holds the port
                call    acia_port
wait_output:    in      a,(c)
                bit     1,a
                jr      z,wait_output
                inc     c
                out     (c),b
                pop     bc
                ret

list_unit:      ld      a,(iobyte)
                rlca
                rlca
                ret

prstat:         push    bc
                call    list_unit
                call    acia_port
                in      a,(c)
                rrca
                rrca                            ; TDRE to carry
                sbc     a,a
                pop     bc
                ret

; END z80ctrl: Console BIOS for four ACIAs -------------------------------

; BEGIN z80ctrl: Standalone boot and raw disk BIOS returns ----------------

cboot:          ld      sp,0ffffh               ; Start the program stack at the top of guest RAM
                xor     a                       ; Cold boots begin at user zero
                ld      (user),a
                ld      a,54h                   ; ACIA0 console, ACIA1 reader/punch/list
                ld      (iobyte),a
                ld      a,0c3h                  ; Install JP opcodes in CP/M page zero
                ld      (0),a
                ld      (5),a
                ld      hl,wbootf               ; 0000h enters the BIOS warm-boot vector
                ld      (1),hl
                ld      hl,start                ; 0005h enters ZSDOS
                ld      (6),hl
                ld      a,1
                out     (05h),a
                in      a,(05h)
                cp      53
                jr      nz,wboot
                in      a,(06h)
                cp      5ah
                jr      nz,wboot
                in      a,(06h)
                cp      38h
                jr      nz,wboot
                in      a,(06h)
                cp      1
                jr      nz,wboot
                in      a,(06h)
                and     2
                jr      z,wboot
                ld      a,50h
                out     (05h),a
                ld      a,0ffh
                out     (06h),a
                in      a,(06h)
                cp      1
                jr      nz,wboot
                in      a,(06h)
                or      a
                jr      nz,wboot
                ld      c,13                    ; Reset the disk system before entering the COM
                call    start
                call    100h                    ; A return from the COM falls through to warm boot
wboot:          halt                            ; HALT returns control to the monitor for FAT cleanup
                jr      wboot
; The FAT bridge has no raw BIOS disk or sectors.
nodisk:
                ld      hl,0                    ; Select disk returns a null DPH
                ret
nosector:
                ld      a,1                     ; Raw reads and writes return BIOS error 1
                ret

; BIOS functions without a backing operation
noop:
                ret

; END z80ctrl: Standalone boot and raw disk BIOS returns ------------------

; BEGIN z80ctrl: FAT modification timestamps ------------------------------

; AVR supplies packed FAT write dates in the three modification stamp slots.
search_dates:
                call    file_call
                ld      a,(pexit)               ; Only slots 0, 1 and 2 identify file entries
                cp      3
                ret     nc
                ld      ix,(dma)                ; IX addresses the directory sector returned at DMA
                ld      de,3*32+5               ; slot 3 tag, then four unused stamp bytes
                add     ix,de
                ld      b,3                     ; Convert all three stamps before exposing the sector
stamp_next:
                push    bc
                call    decode_fat
                ld      de,10                   ; Modification fields are ten bytes apart
                add     ix,de
                pop     bc
                djnz    stamp_next
                ret

; Convert FAT date/time at IX to a little-endian CP/M day and BCD hour/minute.
; Day 1 is 1978-01-01. A missing or invalid date produces four zero bytes.
decode_fat:
                ld      a,(ix+1)
                srl     a                       ; Save date bit 8 in carry for the month below
                ld      b,a                     ; years since 1980
                ld      a,(ix+0)
                rra                             ; Bring the high month bit into the low date byte
                rrca
                rrca
                rrca
                rrca
                and     15                      ; FAT month from date bits 5..8
                jp      z,empty_stamp           ; Reject month zero and months past December
                cp      13
                jp      nc,empty_stamp
                ld      e,a
                ld      a,(ix+0)
                and     31                      ; Isolate the five-bit day of the month
                jp      z,empty_stamp
                ld      d,a                     ; day of month
                ld      c,0                     ; C counts the extra day in this year's February
                ld      a,b
                and     3                       ; FAT year zero (1980) starts a four-year cycle
                jr      nz,stamp_year
                ld      a,b
                cp      120                     ; 2100 is a common year
                jr      z,stamp_year
                inc     c
stamp_year:
                ld      hl,730                  ; days before 1980-01-01
                push    de
                ld      de,365
                ld      a,b
                or      a
                jr      z,stamp_leaps           ; In 1980 there are no whole years to add
stamp_add_year:
                add     hl,de                   ; Add the common-year length for each elapsed year
                dec     a
                jr      nz,stamp_add_year
stamp_leaps:
                ld      a,b
                add     a,3                     ; Count preceding leap years as (years + 3) / 4
                srl     a
                srl     a
                ld      e,a
                ld      d,0
                ld      a,b
                cp      121                     ; Omit the leap day after February 2100
                jr      c,stamp_months
                dec     e
stamp_months:
                add     hl,de                   ; days before January of the requested year
                pop     de                      ; D = day, E = month
                push    hl                      ; Save the day count while validating the month length
                ld      hl,month_lengths
                ld      a,e
                dec     a
                ld      b,0                     ; Index the month-length table from zero
                push    bc                      ; C = leap flag
                ld      c,a
                add     hl,bc
                ld      a,(hl)
                pop     bc
                cp      28
                jr      nz,stamp_check_day
                add     a,c                     ; leap February
stamp_check_day:
                cp      d                       ; Reject days beyond the end of the selected month
                pop     hl
                jp      c,empty_stamp
                ld      a,e
                cp      3                       ; January and February precede this year's leap day
                jr      c,stamp_day
                ld      a,d
                add     a,c                     ; leap day precedes March through December
                ld      d,a
stamp_day:
                ld      a,e
                dec     a
                add     a,a                     ; Two bytes per cumulative month offset
                ld      c,a
                ld      b,0
                ld      a,d
                ld      de,month_offsets
                ex      de,hl                   ; Keep the year total in DE during the table lookup
                add     hl,bc
                ld      c,(hl)
                inc     hl
                ld      b,(hl)
                ex      de,hl
                add     hl,bc                   ; days in earlier months of a common year
                ld      e,a
                ld      d,0
                add     hl,de                   ; Add the one-based day to obtain the CP/M day count
                ld      (ix+0),l                ; Replace the FAT date in place, low byte first
                ld      (ix+1),h
                ld      a,(ix+3)                ; FAT hour occupies bits 15 through 11
                rrca
                rrca
                rrca
                and     31
                cp      24                      ; Reject hours past 23
                jp      nc,empty_stamp
                call    packed_bcd
                ld      b,a                     ; Save the BCD hour while unpacking the minute
                ld      a,(ix+3)
                and     7                       ; High three bits of the six-bit minute field
                rlca
                rlca
                rlca
                ld      c,a
                ld      a,(ix+2)
                rlca
                rlca
                rlca
                and     7                       ; Low three bits come from bits 7 through 5
                or      c
                cp      60                      ; Reject minutes past 59
                jp      nc,empty_stamp
                call    packed_bcd
                ld      (ix+3),a                ; Store the CP/M minute after the hour
                ld      (ix+2),b
                ret
empty_stamp:
                xor     a                       ; Clear the complete stamp on a missing or invalid date
                ld      (ix+0),a
                ld      (ix+1),a
                ld      (ix+2),a
                ld      (ix+3),a
                ret

; Convert a binary hour or minute in A to packed BCD
packed_bcd:
                ld      c,0                     ; C counts tens; A holds the remainder
bcd_tens:
                cp      10
                jr      c,bcd_units
                sub     10
                inc     c
                jr      bcd_tens
bcd_units:
                ld      e,a                     ; Pack the tens in the high nibble and units in the low
                ld      a,c
                rlca
                rlca
                rlca
                rlca
                or      e
                ret

; Function 103 takes three five-byte BCD stamps at DMA. FAT uses the third
; (modified) stamp. Check the full source range before reading any bytes.
put_mtime:
                ld      hl,(dma)                ; DMA points to the first of three five-byte stamps
                ld      de,14
                add     hl,de                   ; Check the last input byte for address wrap
                jp      c,unavailable
                ld      de,-4
                add     hl,de                   ; Back up to the year of the modification stamp
                ld      de,stamp_parts
                ld      b,5
stamp_convert:
                ld      a,(hl)                  ; Validate both decimal digits before converting
                and     0fh
                cp      10
                jp      nc,unavailable
                ld      c,a                     ; Save the units digit
                ld      a,(hl)
                rrca
                rrca
                rrca
                rrca
                and     0fh
                cp      10
                jp      nc,unavailable
                add     a,a                     ; decimal = tens * 2 + units + tens * 8
                add     a,c
                ld      c,a
                ld      a,(hl)
                and     0f0h
                rrca                            ; High nibble shifted right once gives eight times tens
                add     a,c
                ld      (de),a                  ; Save binary year, month, day, hour and minute in order
                inc     hl
                inc     de
                djnz    stamp_convert
                ld      a,(stamp_parts)         ; Convert the two-digit year to FAT's 1980 epoch
                cp      78                      ; 1978 and 1979 predate FAT
                jr      c,stamp_this_century
                sub     80                      ; 80 through 99 mean 1980 through 1999
                jp      c,unavailable
                jr      stamp_year_ok
stamp_this_century:
                add     a,20                    ; 00 through 77 mean 2000 through 2077
stamp_year_ok:
                ld      h,0
                ld      l,a
                call    stamp_shift4            ; Make room for the four-bit month
                ld      a,(stamp_parts+1)
                dec     a
                cp      12                      ; Validate month using the zero-based table index
                jp      nc,unavailable
                ld      e,a
                inc     a
                or      l
                ld      l,a
                call    stamp_shift5            ; Leave five bits for the day of the month
                push    hl
                ld      d,0
                ld      hl,month_lengths
                add     hl,de
                ld      b,(hl)                  ; B = largest legal day in this month
                ld      a,e
                cp      1
                jr      nz,putstamp_day         ; Only February needs a leap-year adjustment
                ld      a,(stamp_parts)
                and     3                       ; leap-year rule for 1980 through 2077
                jr      nz,putstamp_day
                inc     b
putstamp_day:
                pop     hl
                ld      a,(stamp_parts+2)
                dec     a
                cp      b                       ; Reject day zero and days beyond the month
                jp      nc,unavailable
                inc     a
                or      l
                ld      l,a
                ld      (packed_stamp),hl       ; FAT date: years since 1980, month, day
                ld      a,(stamp_parts+3)
                cp      24
                jp      nc,unavailable          ; Reject hours past 23
                ld      h,0
                ld      l,a
                add     hl,hl
                call    stamp_shift5            ; Leave six bits for the minute
                ld      a,(stamp_parts+4)
                cp      60
                jp      nc,unavailable          ; Reject minutes past 59
                or      l
                ld      l,a
                call    stamp_shift5            ; Leave the five FAT seconds bits clear
                ld      (packed_stamp+2),hl     ; FAT time: hour, minute, zero seconds
                ld      a,103
                call    submit                  ; Apply the packed date and time to the caller's FCB
                ld      a,l
                ret

; Shift the date or time word left to insert the next field
stamp_shift5:                                   ; Enter here for five shifts, or below for four
                add     hl,hl
stamp_shift4:
                add     hl,hl
                add     hl,hl
                add     hl,hl
                add     hl,hl
                ret
packed_stamp:   ds      4                       ; FAT date and time for function 103
stamp_parts:    ds      5                       ; Binary fields of the caller's modification stamp

; Days before each month in a common year
month_offsets:  dw      0,31,59,90,120,151,181,212,243,273,304,334
; Days in each month before leap-year adjustment
month_lengths:  db      31,28,31,30,31,30,31,31,30,31,30,31

; END z80ctrl: FAT modification timestamps --------------------------------

; BEGIN z80ctrl: Fixed DMA context and BIOS jump table --------------------

; Private runtime state for CTRL/DATA submission.
selected_fcb:   dw      0
selected_valid: db      0                       ; Bits 0..3 mark FCB, DMA, R/O mask and mode current
rodsk:          db      0                       ; Temporary read-only drive mask (bit 0 = A)
arword:         dw      0                       ; Caller's DE, usually an FCB or clock buffer
dma:            dw      80h                     ; Application DMA address, initially 0080h
drive:          db      0                       ; Default drive, zero for A
user:           db      0                       ; Current CP/M user number
ermode:         db      0                       ; Function 45 error-mode and FCB interpretation bits

                ds      kernel+0e00h-$          ; BIOS at FF00h
bios:
bootf:          jp      cboot
wbootf:         jp      wboot
constf:         jp      const
coninf:         jp      bconin
conoutf:        jp      bconout
listf:          jp      list
punchf:         jp      punch
readerf:        jp      reader
homef:          jp      noop                    ; home
seldskf:        jp      nodisk                  ; select raw disk
settrkf:        jp      noop                    ; set track
setsecf:        jp      noop                    ; set sector
setdmaf:        jp      noop                    ; set DMA address
readf:          jp      nosector                ; read raw sector
writef:         jp      nosector                ; write raw sector
liststf:        jp      prstat
sectran:        jp      noop

; END z80ctrl: Fixed DMA context and BIOS jump table ----------------------
