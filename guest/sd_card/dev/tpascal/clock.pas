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
