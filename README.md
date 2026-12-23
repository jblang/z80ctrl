# z80ctrl

z80ctrl is an AVR-based bootloader, debugger, and I/O device for a Z80
retrocomputer.

- [Two boards and a backplane] form a complete [RCBus] system with SD card,
  RTC, and 2 serial ports
- Boots [AltairZ80 disk images] and [RomWBW] operating systems like CP/M
  2.2 and 3 or ZSDOS
- Runs CP/M programs [directly from a FAT32 SD card] and shares FAT directories
  with [CP/NET]
- [Serial monitor] with [file management], [ZMODEM file transfers], and
  [debugging features]
- Provides [MIT-licensed firmware] for your own single-board or breadboard
  computer

![Assembled classic z80ctrl Rev 6 board]

## Get started

- [Browse the documentation site]
- [What you can do with z80ctrl]
- [Choose documentation by task and board revision]
- [Hardware selection]
- [Firmware installation]
- [Run a program from the monitor]
- [Test the monitor and guest software without a board]
- [Set up a developer checkout]
- [Command cheat sheet for builds and tests]
- [Project blog]

## Latest development build

Get the Rev 6 firmware, guest programs, and RomWBW in a single ZIP. Extract it
on your computer. For a new FAT32 card, copy the contents of `sd_card/` to
the root. For an existing card, [back up and upgrade your disk images]
first. Then [upload the packaged firmware].

New packages include `manifest.json`, which identifies the source revisions
and records the build details and file hashes. Keep it with your download
for reference when reporting problems.

- [Download the latest Rev 6 package]
- [Boot RomWBW on the 512 KiB CPU/RAM/RTC companion board]

## Off-site resources

- [Hackaday project page]
- [YouTube project playlist]
- [retro-comp] — the primary discussion group for z80ctrl
- [RC2014 discussion group] — for questions about RC2014 hardware

## Contribute and report problems

Ask setup and hardware questions in [retro-comp]. Report reproducible
software problems in [GitHub issues] and submit changes through
[pull requests]. See the [contribution guide] for what to include in a
report and which checks to run before submitting a change.

## License

See the [license and third-party attribution].

[Two boards and a backplane]: docs/hardware/getting-started.md
[RCBus]: https://smallcomputercentral.com/rcbus/
[AltairZ80 disk images]: docs/guides/altairz80-disk-images.md
[RomWBW]: docs/guides/romwbw.md
[directly from a FAT32 SD card]: docs/guides/cpm-on-fat.md
[CP/NET]: docs/guides/romwbw.md#share-sd-card-files-with-cpnet
[Serial monitor]: docs/guides/monitor.md
[file management]: docs/guides/monitor.md#file-management
[ZMODEM file transfers]: docs/guides/monitor.md#transfer-a-file-over-serial
[debugging features]: docs/guides/monitor.md#debugging
[MIT-licensed firmware]: LICENSE.md
[Assembled classic z80ctrl Rev 6 board]: board.jpg
[Browse the documentation site]: https://jblang.github.io/z80ctrl/
[What you can do with z80ctrl]: docs/overview.md
[Choose documentation by task and board revision]: docs/guides/task-index.md
[Hardware selection]: docs/hardware/getting-started.md
[Firmware installation]: docs/guides/firmware-installation.md
[Run a program from the monitor]: docs/guides/monitor.md#run-your-first-program
[Test the monitor and guest software without a board]:
  docs/developer/host-integration.md
[Set up a developer checkout]: docs/developer/README.md
[Command cheat sheet for builds and tests]: docs/developer/cheat-sheet.md
[Project blog]: docs/blog/README.md
[Download the latest Rev 6 package]:
  https://jblang.github.io/z80ctrl/downloads/z80ctrl-rev6.zip
[back up and upgrade your disk images]:
  docs/guides/firmware-installation.md#prepare-the-sd-card
[Upload the packaged firmware]:
  docs/guides/firmware-installation.md#upload-the-downloaded-hex
[Boot RomWBW on the 512 KiB CPU/RAM/RTC companion board]: docs/guides/romwbw.md
[Hackaday project page]: https://hackaday.io/project/158338-z80ctrl
[YouTube project playlist]:
https://www.youtube.com/watch?v=M8EIAxMpA-o&list=PLwP_dSEH4Oi_jAljWQ1H-TBiBL34LqYYm
[retro-comp]: https://groups.google.com/g/retro-comp
[RC2014 discussion group]: https://groups.google.com/forum/#!forum/rc2014-z80
[GitHub issues]: https://github.com/jblang/z80ctrl/issues
[pull requests]: https://github.com/jblang/z80ctrl/pulls
[contribution guide]: docs/developer/README.md#contribute-changes
[license and third-party attribution]: LICENSE.md
