{ z80ctrl control interface (CTRL/DATA ports 05h/06h) for Turbo Pascal 3.01A }

const
  Z8C_CTRL       = $05;
  Z8C_DATA       = $06;

  Z8C_SYSINFO    = $01;
  Z8C_SPI_XFER   = $03;
  Z8C_GET_SPEED  = $04;
  Z8C_SET_SPEED  = $05;
  Z8C_GET_TICKS  = $10;
  Z8C_GET_SECS   = $11;
  Z8C_UPTIME_MS  = $12;
  Z8C_GET_RTC    = $13;
  Z8C_SET_RTC    = $17;

  Z8C_FEAT_FAT    = $01;
  Z8C_FEAT_BDOS   = $02;
  Z8C_FEAT_CPNET  = $04;
  Z8C_FEAT_DISK   = $08;
  Z8C_FEAT_FLOPPY = $10;
  Z8C_FEAT_SIMH   = $20;
  Z8C_FEAT_SPI    = $40;
  Z8C_FEAT_RTC    = $80;

type
  TZ8cSysInfo  = array[0..15] of Byte;
  TZ8cRtc      = array[1..6] of Byte;
  TZ8cDateTime = record
    Year:   2000..2099;
    Month:  1..12;
    Day:    1..31;
    Hour:   0..23;
    Minute: 0..59;
    Second: 0..59;
  end;

function Z8cProbe(var info: TZ8cSysInfo): Boolean;
var
  i: Byte;
begin
  Port[Z8C_CTRL] := Z8C_SYSINFO;
  if Port[Z8C_CTRL] <> 16 then
  begin
    Z8cProbe := False;
    Exit;
  end;
  for i := 0 to 15 do
    info[i] := Port[Z8C_DATA];
  Z8cProbe := (info[0] = $5A) and (info[1] = $38) and (info[2] = 2);
end;

function Z8cFeatures: Byte;
var
  info: TZ8cSysInfo;
begin
  if Z8cProbe(info) then
    Z8cFeatures := info[3]
  else
    Z8cFeatures := 0;
end;

function Z8cRtcGet(var rtc: TZ8cRtc): Boolean;
var
  status, i: Byte;
begin
  Port[Z8C_CTRL] := Z8C_GET_RTC;
  status := Port[Z8C_DATA];
  for i := 1 to 6 do
    rtc[i] := Port[Z8C_DATA];
  Z8cRtcGet := status = 0;
end;

function Z8cRtcSet(var rtc: TZ8cRtc): Boolean;
var
  i: Byte;
begin
  Port[Z8C_CTRL] := Z8C_SET_RTC;
  for i := 1 to 6 do
    Port[Z8C_DATA] := rtc[i];
  Z8cRtcSet := Port[Z8C_DATA] = 0;
end;

function Z8cGetSpeed: Integer;
var
  l, h: Byte;
begin
  Port[Z8C_CTRL] := Z8C_GET_SPEED;
  l := Port[Z8C_DATA];
  h := Port[Z8C_DATA];
  Z8cGetSpeed := l + (h shl 8);
end;

procedure Z8cSetSpeed(khz: Integer);
begin
  Port[Z8C_CTRL] := Z8C_SET_SPEED;
  Port[Z8C_DATA] := Lo(khz);
  Port[Z8C_DATA] := Hi(khz);
end;

function Z8cUptimeMsLo: Integer;
var
  b0, b1, b2, b3: Byte;
begin
  Port[Z8C_CTRL] := Z8C_UPTIME_MS;
  b0 := Port[Z8C_DATA];
  b1 := Port[Z8C_DATA];
  b2 := Port[Z8C_DATA];
  b3 := Port[Z8C_DATA];
  Z8cUptimeMsLo := b0 + (b1 shl 8);
end;

procedure Z8cDelayMs(ms: Integer);
var
  start: Integer;
begin
  start := Z8cUptimeMsLo;
  while ((Z8cUptimeMsLo - start) and $7FFF) < ms do
    ;
end;

function Z8cIoxRead(chip, bank, reg: Byte): Byte;
begin
  Port[Z8C_CTRL] := $80 or ((chip and 7) shl 3) or ((bank and 1) shl 2) or (reg and 3);
  Z8cIoxRead := Port[Z8C_DATA];
end;

procedure Z8cIoxWrite(chip, bank, reg, val: Byte);
begin
  Port[Z8C_CTRL] := $80 or ((chip and 7) shl 3) or ((bank and 1) shl 2) or (reg and 3);
  Port[Z8C_DATA] := val;
end;

function Z8cBcdToDec(b: Byte): Byte;
begin
  Z8cBcdToDec := (b shr 4) * 10 + (b and $0F);
end;

function Z8cDecToBcd(d: Byte): Byte;
begin
  Z8cDecToBcd := ((d div 10) shl 4) or (d mod 10);
end;

function Z8cGetDateTime(var dt: TZ8cDateTime): Boolean;
var
  info: TZ8cSysInfo;
  t: TZ8cRtc;
  ok: Boolean;
begin
  ok := False;
  if Z8cProbe(info) then
    if (info[3] and Z8C_FEAT_RTC) <> 0 then
      ok := Z8cRtcGet(t);
  if ok then
  begin
    dt.Year   := 2000 + Z8cBcdToDec(t[1]);
    dt.Month  := Z8cBcdToDec(t[2]);
    dt.Day    := Z8cBcdToDec(t[3]);
    dt.Hour   := Z8cBcdToDec(t[4]);
    dt.Minute := Z8cBcdToDec(t[5]);
    dt.Second := Z8cBcdToDec(t[6]);
  end;
  Z8cGetDateTime := ok;
end;

function Z8cSetDateTime(var dt: TZ8cDateTime): Boolean;
var
  t: TZ8cRtc;
begin
  t[1] := Z8cDecToBcd(dt.Year - 2000);
  t[2] := Z8cDecToBcd(dt.Month);
  t[3] := Z8cDecToBcd(dt.Day);
  t[4] := Z8cDecToBcd(dt.Hour);
  t[5] := Z8cDecToBcd(dt.Minute);
  t[6] := Z8cDecToBcd(dt.Second);
  Z8cSetDateTime := Z8cRtcSet(t);
end;
