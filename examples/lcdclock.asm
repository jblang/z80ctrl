; z80ctrl (https://github.com/jblang/z80ctrl)
; Copyright 2018 J.B. Langston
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

; @file lcdclock.asm: LCD clock example for IO expander card

; z80ctrl channel 2 (IOX chip 1) and unified DMA port
ioxctrl:        equ $04
ioxdata:        equ $05
dmaport:        equ $07
dmamagic:       equ $5a
cmdrtcget:      equ $20

; io expander registers
iodira:         equ $00
gpioa:          equ $12

; lcd control lines
lcden:	        equ 6
lcdrw:	        equ 5
lcdrs:	        equ 4

; lcd registers
lcdinstreg:	equ $00
lcddatareg:	equ $10

; lcd commands
lcdclear:       equ $01
lcdhome:        equ $02
lcdentrymode:   equ $04
lcdenable:      equ $08
lcdshiftcursor: equ $10
lcdshiftdispl:  equ $18
lcdfunction:    equ $20
lcdsetcgaddr:   equ $40
lcdsetddaddr:   equ $80

; lcd entry mode bits
lcdentryinc:    equ $02
lcdentrydec:    equ $00
lcdentdisplay:  equ $01
lcdentcursor:   equ $00

; lcd display enable bits
lcddisplay:     equ $04
lcdcursor:      equ $02
lcdblink:       equ $01

; lcd shift bits
lcdright:       equ $04
lcdleft:        equ $00

; lcd function bits
lcd8bit:        equ $10
lcd4bit:        equ $00
lcd1line:       equ $00
lcd2line:       equ $08
lcd5x8font:     equ $00
lcd5x10font:    equ $04

; lcd reset sequence
lcdreset1:      equ $33
lcdreset2:      equ $32

; lcd busy bit position
lcdbusy:	equ 7

; top of ram for stack pointer
ramtop: equ $ffff

        org $100

        ld	sp, ramtop              ; set up stack pointer
        ld      hl, lcdconfig           ; configure LCD
        call	lcdinit
mainloop:
        call	lcdtime                 ; print the time
        ld      a, ' '
        call    lcdchrout
        call    lcddate                 ; and the date
        ld      a, lcdhome              ; send the cursor home
        call    lcdsendcmd
        jp      mainloop                ; again

; LCD configuration table
lcdconfig:
        defb lcdreset1                    ; reset sequence from datasheet
        defb lcdreset2
        defb lcdfunction | lcd4bit | lcd2line | lcd5x8font
        defb lcdenable | lcddisplay
        defb lcdclear
lcdconfiglen: equ $ - lcdconfig

; print the time on the LCD (24-hour BCD via port 0x07 RTC DMA)
lcdtime:
        call    rtcread
        ld      a, (rtchour)
        call    lcdhexbyte              ; output hours
        ld      a, ':'
        call    lcdchrout
        ld      a, (rtcminute)
        call    lcdhexbyte              ; output minutes
        ld      a, ':'
        call    lcdchrout
        ld      a, (rtcsecond)
        call    lcdhexbyte              ; output seconds
        ret

; print the date on the LCD
lcddate:
        ld      a, (rtcmonth)
        call    lcdhexbyte              ; output month
        ld      a, '/'
        call    lcdchrout
        ld      a, (rtcday)
        call    lcdhexbyte              ; output day
        ld      a, '/'
        call    lcdchrout
        ld      a, (rtcyear)
        call    lcdhexbyte              ; output year
        ret

; initialize LCD from configuration table
;       HL = configuration table address
lcdinit:
        ld      b, lcdconfiglen
lcdinit2:
        ld      a, (hl)                 ; get configuration command from table
        call    lcdsendcmd              ; send it to the LCD
        inc	hl
        djnz    lcdinit2                ; next...
        ret

; Display hex value in A on LCD
;       A = number to display
lcdhexbyte:
        push    af                      ; shift down the top nybble
        rra
        rra
        rra
        rra
        call    lcdhexnibble            ; print it
        pop     af                      ; restore the full byte
lcdhexnibble:
        and     $0f                     ; mask off the top nybble
        add     a, $90                  ; convert number to ASCII
        daa
        adc     a, $40
        daa
        call    lcdchrout               ; print it
        ret

; send a null-terminated string to the LCD
;       HL = address of string
lcdstrout:
        ld 	a, (hl)                 ; get char from string
        and	a                       ; check if it's null
        ret	z                       ; if so, we're done
        call	lcdchrout               ; otherwise, print it
        inc	hl                      ; next...
        jr	lcdstrout

; send a character to the LCD
;       A = character to send
lcdchrout: 
        push    bc
        ld	c, lcddatareg           ; write to lcd data register
        call    lcdwrite
        pop     bc
        ret

; send a command to the LCD
;       A = command to send
lcdsendcmd:
        push    bc
        ld      c, lcdinstreg           ; write to lcd instruction register
        call    lcdwrite
        pop     bc
        ret

; write byte to LCD
;       C = register to write (instruction/data)
;       A = value to write
lcdwrite:
        push    de
        push    bc
        push    af
        ld      e, iodira               ; Make GPIO A bits output
        xor     a
        call    ioxwrite
        ld      e, gpioa
        pop     af                      ; restore value to send
        push    af
        rrca                            ; shift upper nybble into lower
        rrca
        rrca
        rrca
        and     $f                      ; mask off the upper nybble
        or	c                       ; add in the register select bit
        call    lcdclockout             ; clock out to LCD
        pop     af                      ; restore value to send
        push    af
        and     $f                    	; mask off the upper nybble
        or	c                       ; add in the register select
        call    lcdclockout             ; clock out to LCD
lcdwait:
        ld      c, lcdinstreg           ; wait for write to finish
        call	lcdread
        bit	lcdbusy, a
        jp	nz, lcdwait
        pop     af
        pop     bc
        pop     de
        ret

lcdclockout:
        call	ioxwrite                ; set up value
        set     lcden, a                ; set enable high
        call    ioxwrite
        res     lcden, a                ; set enable low; value is now latched
        call    ioxwrite
        ret

; read from LCD
;       C = register to read (instruction/data)
;       value returned in A
lcdread:
        push    bc
        push    de
        ld      e, iodira               ; make upper nybble input, lower nybble output
        ld      a, $0f
        call    ioxwrite
        ld      e, gpioa
        ld      a, c
        call    lcdclockin              ; clock in upper nybble
        add     a, a                    ; move it to the upper nybble
        add     a, a
        add     a, a
        add     a, a
        ld      b, a                    ; save for later
        ld      a, c
        call    lcdclockin              ; clock in lower nybble                                        
        and     $0f                     ; clear upper nybble
        or      b                       ; combine with upper nybble
        pop     de
        pop     bc
        ret

lcdclockin:
        set     lcdrw, a                ; R/W high to indicate read
        call	ioxwrite
        set     lcden, a                ; set enable high
        call    ioxwrite
        call    ioxread                 ; value is now available to read
        res     lcden, a                ; set enable low
        call    ioxwrite
        ret

; read current date/time via unified port 0x07 DMA (Z8C_CMD_RTC_GET_TIME)
rtcread:
        push    hl
        push    bc
        in      a, (dmaport)
        cp      dmamagic
        jr      nz, rtcfail
        ld      hl, rtcmb
        ld      a, l
        out     (dmaport), a
        ld      a, h
        out     (dmaport), a
        ld      a, cmdrtcget
        out     (dmaport), a
rtcfail:
        pop     bc
        pop     hl
        ret

; write to IO expander via channel 2 (chip 1)
;       E = register address
;       A = register value
ioxwrite:
        push    bc
        ld      c, ioxctrl              ; select register address
        out     (c), e
        ld      c, ioxdata              ; write to register
        out     (c), a
        pop     bc
        ret

; read from IO expander via channel 2 (chip 1)
;       E = register address
;       register value returned in A
ioxread:
        push    bc
        ld      c, ioxctrl              ; select register address
        out     (c), e
        ld      c, ioxdata              ; read from register
        in      a, (c)
        pop     bc
        ret

rtcmb:
rtcstat:        defb 0
rtcyear:        defb 0
rtcmonth:       defb 0
rtcday:         defb 0
rtchour:        defb 0
rtcminute:      defb 0
rtcsecond:      defb 0
rtcwday:        defb 0
rtcnvram:       defb 0