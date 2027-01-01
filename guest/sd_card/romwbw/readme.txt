/ROMWBW/ - RomWBW ROM and combo disk image
==========================================

Both RomWBW builds require the 512 KiB CPU/RAM/RTC companion board.
Keep the ROMs and HD0.IMG from the same release package or build.

Quick start
-----------
At the z80ctrl monitor prompt, choose one of the two ROMs.

Start the native z80ctrl ROM (ROMWBW.ROM)
  romwbw

Start the ROM with SIMH drivers
  romwbw /ROMWBW/SIMH.ROM

The monitor mounts HD0.IMG automatically. At "Boot [H=Help]:" enter
1.0 for CP/M 2.2 or 1.3 for CP/M 3.

At A> enter DIR to list programs. Press Return if the listing pauses.
To leave CP/M, wait for A>, press Ctrl+] and enter "reset" at the
z80ctrl prompt.

Files
-----
GPL3.TXT      GNU GPL v3 license text for bundled RomWBW components.
HD0.IMG       Multi-slice RomWBW combo disk image (keep your own on upgrade).
LICENSE.TXT   RomWBW license notice.
README.TXT    This file.
ROMWBW.ROM    Native z80ctrl HBIOS ROM image (RCZ80_z80ctrl_ram).
SIMH.ROM      SIMH-driver HBIOS ROM image (SBC_simh_z80ctrl).
SOURCE.TXT    URL and commit hash for the matching RomWBW source checkout.

Note: ROMWBW.ROM, SIMH.ROM, HD0.IMG, LICENSE.TXT, GPL3.TXT, and SOURCE.TXT
are supplied by the release package or built with "pio run -e host -t romwbw".

More information
----------------
z80ctrl RomWBW guide:
  https://jblang.github.io/z80ctrl/docs/guides/romwbw.html

z80ctrl RomWBW fork:
  https://github.com/jblang/RomWBW

Upstream RomWBW repository:
  https://github.com/wwarthen/RomWBW
