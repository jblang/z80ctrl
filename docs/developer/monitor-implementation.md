# Monitor implementation

Monitor commands run on the AVR. They share helpers for parsing operands,
accessing files, and reading or writing Z80 memory. The [firmware
architecture guide](firmware-architecture.md#bus-ownership-during-loadbin-and-run)
shows when the monitor owns the bus.

## Command dispatch

Each row in [cli_commands.h](../../firmware/src/cli_commands.h) supplies the
strings, handler and operand counts for one command. The dispatcher generates
three tables in the same order in AVR flash. Keep a feature guard around the
whole row. An empty help string hides an alias even in compact help builds.
Check argument limits and aliases in the [dispatch mock](../../firmware/test/cli_mock_test.c)
with the feature enabled and disabled.

Use [parse_uint](../../firmware/lib/util/strutil.h) for a bounded number
and its `_err` variant when the monitor should print the diagnostic.
`filename_with_suffix` checks the destination size before writing.

After a built-in miss, [the dispatcher](../../firmware/src/cli.c) tries
programs and scripts in [lookup order](../reference/monitor-commands.md#command-lines-and-paths).
[searchpath.c](../../firmware/lib/util/searchpath.c) validates and stores
the directories. The monitor passes the resolved filename to the loader
and keeps the original command tokens for the guest. Standalone BDOS also
uses those directories for read-only support files. CP/NET uses only
the mapped export for each drive.

## File and memory helpers

- [ffw_write_exact](../../firmware/lib/util/ffwrap.h) reports a short write
  as `FR_DENIED` even when FatFs returns success. Use `ffw_write` to print
  the error as well. A partial write can leave bytes in the file.
- Hold the bus for the whole [memory transfer](../../firmware/lib/bus/memory.h).
  `mem_read16` and `mem_write16` use the current mapping and wrap through
  address zero. Check a service's buffer limits before calling them.
  The banked routines add `base_addr` and leave the last 64 KiB window
  selected. Use a `_P` writer for data in AVR program memory.

## AltairZ80 floppy boot

With `FEAT_SIMH_FLOPPY` enabled, [`cli_boot`][boot handler] mounts the
requested image in slot 0 or uses the image already there. The [disk image
layer] identifies the format. The [floppy controller] accepts original
Altair and SIMH AltairZ80 images. The [RomWBW loader] discovers numbered
hard disks when `FEAT_BLOCK_DISK` or `FEAT_SIMH_HDSK` is enabled. HDSK transfers 512-byte blocks
for RomWBW.

Both floppy formats store 32 sectors of 137 bytes per track.
`simh_floppy_bootload` skips the three-byte header of each sector and copies
the 128-byte CP/M record into successive addresses from `0000h` through
`5BFFh`. It reads even sectors first, then odd sectors on each track.

Original Altair disks start at sector 0. SIMH skips four records on track 0,
so the first read is sector 8. The SIMH BIOS also expects a 256-byte
bootstrap at `FF00h`. If loading `/SIMHBOOT.BIN` fails, the monitor returns
before copying any records. Only after a successful load does `cli_boot`
reset the Z80 to address zero and start execution.

After changing the controller or image layer, [check disk writes across a
reboot].

## Z80 disassembler

The [opcode map] defines the instruction families and their spellings.
The [decoder] turns them into tables in AVR flash. Both the monitor's
`disasm` command and its opcode watch use the same decoder.

To decode one instruction, pass a `DISASM_TEXT_SIZE` buffer and a byte
callback to `disasm`. Use `disasm_ctx` when the callback needs a context.
The return value counts output characters. Count callback reads for the
instruction length. The [C interface] documents both calls.

The [decoder tests] check the text and byte consumption. The [assembler
comparison] checks complete monitor listings. For the size of the code
and tables, see the [Rev 6 measurements].

## ZMODEM transfers

The [ZMODEM implementation](../../firmware/lib/util/zmodem.c) transfers
files between UART0 and the SD card. The sender reuses one 1 KiB stack
buffer for metadata and file data. It waits for an acknowledgment after
each block and honors smaller receiver windows.

The receiver advertises a 1 KiB window and full duplex so `sz` honors
`-w`. It uses two 1 KiB buffers on the stack. Before acknowledging a
full window, it directs UART 0 input into the spare buffer. During the
write the interrupt handler decodes escapes and checks CRCs. Foreground
code takes back the decoder when FatFs returns. Only verified data
goes to the file. If a write fails after an acknowledgment, the receiver
cancels the batch and tries to remove the incomplete file.

The [serial transfer checks](hardware-validation.md#serial-file-transfers) exercise
receive windows, file contents and return to the monitor on a Rev 6 board.

[boot handler]: ../../firmware/src/cpm.c
[disk image layer]: ../../firmware/lib/emulation/simh/image.c
[floppy controller]: ../../firmware/lib/emulation/simh/floppy.c
[RomWBW loader]: romwbw-port.md
[check disk writes across a reboot]: hardware-validation.md#simh-floppy-disks
[opcode map]: ../../firmware/lib/util/disasm_opcodes.h
[decoder]: ../../firmware/lib/util/disasm.c
[C interface]: ../../firmware/lib/util/disasm.h
[decoder tests]: ../../firmware/test/disasm_mock_test.c
[assembler comparison]: host-integration.md#check-the-assembler-listing
[Rev 6 measurements]: plans/complete/firmware/disassembler-size.md
