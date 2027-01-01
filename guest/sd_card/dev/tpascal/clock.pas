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
