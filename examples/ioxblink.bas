10 OUT 4, 0: REM select register IODIRA0 (0x00) on channel 2 (IOX chip 1)
20 OUT 5, 0: REM set register value to 0 (all pins outputs)
30 OUT 4, &H12: REM select register GPIOA0 (0x12)
40 FOR I = 1 TO 10
50 OUT 5, 0: REM turn all pins on GPIOA off
60 FOR J = 1 TO 1000:NEXT
70 OUT 5, &HFF: REM turn all pins on GPIOA on
80 FOR J = 1 TO 1000:NEXT
90 NEXT
