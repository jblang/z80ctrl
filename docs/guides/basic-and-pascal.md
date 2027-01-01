# Use the clock and timer from BASIC and Pascal

A CP/M program can read z80ctrl's real-time clock and millisecond timer with
the `IN` and `OUT` features of its own language, so you don't need any
assembly. The clock examples run on stock firmware with an RTC fitted.
Start with [MBASIC or another CP/M program] on the SD card. If you'd rather
write in assembly, see [native programming].

## Read the clock in MBASIC

The prepared card includes `CLOCK.BAS` in `/DEV/BASCOM` (and `MBASIC.COM` in
`/TOOLS`). From `/DEV/BASCOM` at the monitor, run `mbasic clock.bas`.

```basic
10 DEF FNT$(X)=RIGHT$("0"+HEX$(X),2)
20 OUT 254,7
30 FOR I=1 TO 6: T(I)=INP(254): NEXT I
40 IF T(2)=0 THEN PRINT "Cannot read the clock.": SYSTEM
50 PRINT FNT$(T(4));":";FNT$(T(5));":";FNT$(T(6))
60 SYSTEM
```

Port 254 is FEh, the [SIMH pseudo-device]. Command 7 captures the whole
calendar. Read all six bytes in order, even if you only want the time. A zero
month means the clock is unavailable. Each BCD byte holds two decimal digits,
so printing it as two hexadecimal digits gives the correct time, including
leading zeros.

## Read the clock in Turbo Pascal

The prepared card includes `CLOCK.PAS` in `/DEV/TPASCAL`. Start `turbo`
from that directory, answer `N` to including error messages, press `W` and
enter `CLOCK.PAS`, then press `R` to run it.

```pascal
program Clock;
var t: array[1..6] of byte;
    i: integer;
begin
  Port[$FE] := 7;
  for i := 1 to 6 do t[i] := Port[$FE];
  if t[2] = 0 then WriteLn('Cannot read the clock.')
  else begin
    for i := 4 to 6 do begin
      if i > 4 then Write(':');
      Write(t[i] div 16, t[i] mod 16)
    end;
    WriteLn
  end
end.
```

## Wait one second in MBASIC

`OUT 5,19` asks the [control interface] for its millisecond [timer]. Read the
low two bytes of the count with `INP(6)`. Combine them into an unsigned 16-bit
value, repeat the request and subtract the first value modulo 65536. Wait until
the difference reaches 1000.

[MBASIC or another CP/M program]: cpm-on-fat.md
[native programming]: native-programming.md
[SIMH pseudo-device]: ../reference/io-ports.md#simh-pseudo-device-feh
[control interface]: ../reference/control-interface.md
[timer]: ../reference/control-interface.md#timer-and-rtc-commands-10h17h
