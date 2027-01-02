/GAMES/CCGAMES/ - Creative Computing BASIC Games
================================================

Collection of 102 classic text-only BASIC games from Creative Computing
magazine, converted to ASCII for Microsoft BASIC.

Quick start
-----------
MBASIC.COM (Rev. 5.21) is on the default search path from /TOOLS. All
102 games share this directory, and MENU.BAS prompts for page 1
(MENU1.BAS, 52 games) or page 2 (MENU2.BAS, 50 games). Games return to
MENU.BAS when finished.

  cd /GAMES/CCGAMES
  mbasic menu.bas

Or launch a game directly from MBASIC:

  cd /GAMES/CCGAMES
  mbasic
  RUN "BAGELS.BAS"

At MENU1 or MENU2, enter MENU to return to the page selector or SYSTEM
to exit to the z80ctrl monitor. Press Ctrl+C to stop a game early.

Files
-----
CCGAMES.TXT   Original collection notes and complete game lists.
MENU.BAS      Page selector (1 = MENU1, 2 = MENU2, Q = SYSTEM).
MENU1.BAS     Page 1 list: 52 games (ACEYDUCY.BAS - HOCKEY.BAS).
MENU2.BAS     Page 2 list: 50 games (23-MATCH.BAS - YAHTZEE.BAS).
*.BAS         102 ASCII BASIC game programs.
README.TXT    This file.

More information
----------------
Walkthrough in the CP/M on FAT guide:
  https://jblang.github.io/z80ctrl/docs/guides/cpm-on-fat.html

Upstream archive:
  http://www.retroarchive.org/cpm/games/ccgames.zip
