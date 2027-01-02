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
20 OUT 5,19: ST=INP(6)
30 FOR I=1 TO 6: T(I)=INP(6): NEXT I
40 IF ST<>0 THEN PRINT "Cannot read the clock.": SYSTEM
50 PRINT "20";FNT$(T(1));"-";FNT$(T(2));"-";FNT$(T(3));" ";
60 PRINT FNT$(T(4));":";FNT$(T(5));":";FNT$(T(6)): SYSTEM
```

Ports 5 (`CTRL`) and 6 (`DATA`) expose the [control interface]. Command `19`
(`13h`, `GET_RTC`) returns a status byte (`0` for success) followed by six
packed BCD bytes (`YY MM DD HH MM SS`). Printing each byte as two hexadecimal
digits preserves leading zeros.

## Read the clock in Turbo Pascal

The prepared card includes `Z80CTRL.INC` and `CLOCK.PAS` in `/DEV/TPASCAL`.
`Z8cGetDateTime` probes `SYSINFO` (`01h`) and reads the RTC with native
command `13h` (`GET_RTC`), filling a `TZ8cDateTime` record (`Year`, `Month`,
`Day`, `Hour`, `Minute`, `Second`). Start `turbo` from `/DEV/TPASCAL`, answer
`N` to including error messages, press `W` and enter `CLOCK.PAS`, then press
`R` to run it.

```pascal
program Clock;
{$I Z80CTRL.INC}
var
  dt: TZ8cDateTime;

procedure Write2(n: Byte);
begin
  Write(n div 10, n mod 10);
end;

begin
  if not Z8cGetDateTime(dt) then
    WriteLn('Cannot read the clock.')
  else
    with dt do
    begin
      Write(Year:4, '-'); Write2(Month); Write('-'); Write2(Day);
      Write(' ');
      Write2(Hour); Write(':'); Write2(Minute); Write(':'); Write2(Second);
      WriteLn;
    end;
end.
```

## Wait one second in MBASIC

`OUT 5,18` asks the [control interface] for its millisecond [timer]. Read the
low two bytes of the count with `INP(6)`. Combine them into an unsigned 16-bit
value, repeat the request and subtract the first value modulo 65536. Wait until
the difference reaches 1000.

[MBASIC or another CP/M program]: cpm-on-fat.md
[native programming]: native-programming.md
[control interface]: ../reference/control-interface.md
[timer]: ../reference/control-interface.md#timer-and-rtc-commands-10h17h
