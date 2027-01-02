/GAMES/ - Classic CP/M games
===============================

Text-based games that run directly from the SD card under z80ctrl.

Quick start
-----------
Start the Creative Computing BASIC games collection with MBASIC (already
on the default search path from /TOOLS):

  cat /GAMES/CCGAMES/README.TXT
  cd /GAMES/CCGAMES
  mbasic menu.bas

Or launch an Infocom text adventure:

  cat /GAMES/INFOCOM/README.TXT
  cd /GAMES/INFOCOM
  zork1

Directories and files
---------------------
CCGAMES/      Creative Computing BASIC Games (102 games + MENU.BAS).
INFOCOM/      5 classic Infocom games (Zork I-III, Planetfall,
              Hitchhiker's Guide).
README.TXT    This file.

More information
----------------
Run CP/M programs on FAT:
  https://jblang.github.io/z80ctrl/docs/guides/cpm-on-fat.html

SD card guide and compatibility table:
  https://jblang.github.io/z80ctrl/docs/guides/sd-card.html
