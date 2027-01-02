; Read z80ctrl's RTC via native GET_RTC (13h) and print
; YYYY-MM-DD HH:MM:SS via CP/M BDOS function 9.
; Build: macmake clock   or   rmacmake clock

        ORG     0100H

        MACLIB  Z80CTRL

START:
        MVI     A,Z8C$CMD$SYSINFO
        OUT     Z8C$CTRL$SEL
        IN      Z8C$CTRL$SEL
        CPI     16
        JNZ     CANCEL
        IN      Z8C$CTRL$DAT
        CPI     5AH             ; 'Z'
        JNZ     CANCEL
        IN      Z8C$CTRL$DAT
        CPI     38H             ; '8'
        JNZ     CANCEL
        IN      Z8C$CTRL$DAT
        CPI     2               ; control interface rev 2
        JNZ     CANCEL
        IN      Z8C$CTRL$DAT    ; feature byte low
        MOV     C,A
        MVI     B,12            ; drain remaining 12 SYSINFO bytes
DRAIN:
        IN      Z8C$CTRL$DAT
        DCR     B
        JNZ     DRAIN

        MOV     A,C
        ANI     Z8C$FEAT$RTC
        JZ      FAIL

        MVI     A,Z8C$CMD$GETRTC
        OUT     Z8C$CTRL$SEL
        IN      Z8C$CTRL$DAT
        ORA     A
        JNZ     FAIL
        LXI     H,RTCBUF
        MVI     B,6
RDNTV:
        IN      Z8C$CTRL$DAT
        MOV     M,A
        INX     H
        DCR     B
        JNZ     RDNTV

FMT:
        LXI     H,RTCBUF
        LXI     D,TIMBUF+2
        MVI     B,6
FMTLP:
        MOV     A,M
        RRC
        RRC
        RRC
        RRC
        ANI     0FH
        ADI     '0'
        STAX    D
        INX     D
        MOV     A,M
        ANI     0FH
        ADI     '0'
        STAX    D
        INX     D
        INX     D
        INX     H
        DCR     B
        JNZ     FMTLP

        LXI     D,TIMBUF
        MVI     C,9
        CALL    0005H
        RET

CANCEL:
        MVI     A,Z8C$CMD$CANCEL
        OUT     Z8C$CTRL$SEL
FAIL:
        LXI     D,ERRMSG
        MVI     C,9
        CALL    0005H
        RET

RTCBUF: DS      6
TIMBUF: DB      '2000-00-00 00:00:00',0DH,0AH,'$'
ERRMSG: DB      'Cannot read the clock.',0DH,0AH,'$'

        END
