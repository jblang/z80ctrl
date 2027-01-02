10 DEF FNT$(X)=RIGHT$("0"+HEX$(X),2)
20 OUT 5,19: ST=INP(6)
30 FOR I=1 TO 6: T(I)=INP(6): NEXT I
40 IF ST<>0 THEN PRINT "Cannot read the clock.": SYSTEM
50 PRINT "20";FNT$(T(1));"-";FNT$(T(2));"-";FNT$(T(3));" ";
60 PRINT FNT$(T(4));":";FNT$(T(5));":";FNT$(T(6)): SYSTEM
