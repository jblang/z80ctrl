# Use the z80ctrl monitor

Start by running a native Z80 program from the SD card. Once the board
returns you to the prompt, use the examples below to load programs, manage
files, or debug code.

## First boot on Rev 6

Have the following ready:

- An [assembled classic Rev 6](../hardware/classic-assembly.md#rev-6) with its
  UART0 bootloader, an extended RC2014 backplane, a Z80, and RAM mapped at
  `0000h`. Set `J4` to cover `00h–3Fh`.
- A USB-to-TTL serial adapter and a powered backplane.
- PlatformIO Core and a checkout of this repository.
- A FAT32 SD card with the checked-in [hello.prg](../../guest/hello.prg)
  copied to its root.

1. Connect the adapter to UART0 on the primary serial header. Match ground
   to ground, adapter TX to board RX, and adapter RX to board TX. Use the
   matching DTR connection for automatic reset during upload. Leave the
   `J6` serial power link open with the board in a powered backplane.
   Check the pin labels against the
   [Rev 6 schematic](../../hardware/classic/z80ctrl_schematic_REV6.pdf).

2. Build and upload from the host, in the repository root. Replace `PORT`
   with the device listed for your USB serial adapter.

   ```sh
   pio device list
   pio run -e rev6 -t upload --upload-port PORT
   ```

   PlatformIO should report a successful upload. See the
   [firmware build guide](../development/build-and-test.md#build-rev-6)
   for the build-only command and output path.

3. Insert the prepared SD card. Open the console from the host at 115200 baud.

   ```sh
   pio device monitor -e rev6 --port PORT --baud 115200
   ```

   Reset the board if the console missed startup. The banner should be
   followed by a `z80ctrl:/>` prompt.

4. At the monitor prompt enter `dir`. Check that `HELLO.PRG` is listed.
   Then enable the stop on Z80 `HALT` and run the program with one argument.

   ```text
   z80ctrl:/>haltsig halt
   halt on reset signal is disabled
   halt on halt signal is enabled
   z80ctrl:/>hello world
   Hello from z80ctrl!
   world
   breaking due to halt signal
   z80ctrl:/>
   ```

   The first line from the program is its greeting. The second is the
   argument you supplied. The final prompt shows that the monitor regained
   control. See the [guest tutorial](guest-programming.md)
   to build your own program. The [Rev 6 record](../../firmware/ROMWBW_CPNET.md#verification-record)
   includes a prior run of this example.

### First boot troubleshooting

| Symptom | What to check |
| --- | --- |
| No banner or prompt | Select the adapter's serial port at 115200 baud. Check UART0 TX, RX, ground, board power, and the bootloader. Reset while the terminal is open. |
| Banner, then no prompt | Check the CPU, clock, and extended bus connections. Try a card without `AUTOEXEC.Z8C` to rule out a startup script taking over the console. |
| SD mount error or empty path in prompt | Reinsert the card with the board off and restart. Check FAT32 format, the SD breakout pin row, and solder joints. Try a known-good card. |
| `dir` works but `hello` hangs or prints nothing | Use `haltsig halt` before retrying, check the `J4` range, and verify the RAM board maps RAM from `0000h`. With scratch RAM only, try `base 0`, `poke 100 55 aa`, then `dump 100 101` and check for `55 AA`. |

## Monitor basics

The path in the prompt is the current directory on the SD card. `help`
lists commands available in your build, and most commands show their usage
when required arguments are omitted. The banner includes the firmware
revision when built with `GITVERSION` defined.

[Monitor command reference](../reference/monitor-commands.md) · [Monitor video walkthrough](https://www.youtube.com/watch?v=5hJ0k5ZuQRE)

## Running programs

For `.COM` files and disk images, use the [CP/M and storage guide](cpm-and-storage.md).
Use the monitor directly to load native `.PRG`, Intel HEX, or binary files.

z80ctrl will also automatically load and run files with a .PRG extension. The first two bytes of the .PRG file must contain the address at which the program will be loaded and executed.  Otherwise, it is just a raw binary file.  The format follows the Commodore 64 load-address convention.

Native programs use guest services directly. For SD file I/O, see
[cat.asm](../../guest/cat.asm) and the [guest assembly reference](../../guest/REFERENCE.md).
The historical [filecopy.asm](https://github.com/jblang/z80ctrl/blob/505023d25b728c97674928cbd437b76e4f37acb8/examples/filecopy.asm)
example used a different mailbox and passed FatFs objects by value at port
`0x0B`. Port `0x07` uses firmware-owned handles with a different layout.
Follow the [older SD card upgrade](cpm-and-storage.md#upgrade-an-older-sd-card) to update the guest calls.

You can also load and execute Intel HEX or binary files manually. Use the
[historical hello.hex](https://raw.githubusercontent.com/jblang/z80ctrl/505023d25b728c97674928cbd437b76e4f37acb8/examples/hello.hex)
for the address in this example.

```
z80ctrl>loadhex hello.hex
loading from hello.hex
loaded 45 bytes total from 0100-012c
```

Once the program is loaded, it can be run.

```
z80ctrl>run 100
hello, world
```

## File Management

z80ctrl provides the standard DOS-like commands for managing files. All of them work like you would expect.  The z80ctrl prompt shows the currently active directory.

`dir` and `ls` both show filenames in columns. Directories in the listing end with `/`.

```
z80ctrl:/>dir
MSX/         TMS/         DISKS/       VGM/         HITECH/      BBCBASIC/
ZDE/         MUSIC/       HELLO.PRG    CPM/         VDE/         MISC/
CPM2SRC/     GAMES/       Z80ASM/      BDOS.BIN     WS33/        BASIC/
SIMHFILE/    WALNUT/      ROMWBW/      CV/          TP3/         SCM.HEX
SCM.BIN
25 item(s)
```

The `md` command will make a new directory.

```
z80ctrl:/>md test
z80ctrl:/>dir
MSX/         TEST/        TMS/         DISKS/       VGM/         HITECH/
BBCBASIC/    ZDE/         MUSIC/       HELLO.PRG    CPM/         VDE/
MISC/        CPM2SRC/     GAMES/       Z80ASM/      BDOS.BIN     WS33/
BASIC/       SIMHFILE/    WALNUT/      ROMWBW/      CV/          TP3/
SCM.HEX      SCM.BIN
26 item(s)
```

The `cd` command changes to the new directory. Note that it is now displayed in the prompt.  Running `dir` shows that there are no files in the directory as expected.

```
z80ctrl:/>cd test
z80ctrl:/TEST>dir

file not found
```

We use the `copy` command to copy a file from the root directory, and now it shows up in the `dir` output of the new directory.

```
z80ctrl:/TEST>cd ..
z80ctrl:/>copy hello.prg test
z80ctrl:/>cd test
z80ctrl:/TEST>dir
HELLO.PRG
1 item(s)
z80ctrl:/TEST>copy hello.prg hello2.prg
z80ctrl:/TEST>dir
HELLO.PRG    HELLO2.PRG
2 item(s)

```

The `ren` command changes a file's name.

```
z80ctrl:/TEST>ren hello2.prg hello3.prg
z80ctrl:/TEST>dir
HELLO.PRG    HELLO3.PRG
2 item(s)
```

The `del` command removes a file.

```
z80ctrl:/TEST>del hello3.prg
z80ctrl:/TEST>dir
HELLO.PRG
1 item(s)
z80ctrl:/TEST>del hello.prg
z80ctrl:/TEST>dir

file not found
z80ctrl:/TEST>cd ..
```

The `rd` command will remove an empty directory.

```
z80ctrl:/>rd test
z80ctrl:/>dir
MSX/         TMS/         DISKS/       VGM/         HITECH/      BBCBASIC/
ZDE/         MUSIC/       HELLO.PRG    CPM/         VDE/         MISC/
CPM2SRC/     GAMES/       Z80ASM/      BDOS.BIN     WS33/        BASIC/
SIMHFILE/    WALNUT/      ROMWBW/      CV/          TP3/         SCM.HEX
SCM.BIN
25 item(s)
z80ctrl:/>
```

In most cases aliases are provided for the DOS, Linux, and CP/M name of the command, and any version will work the same. For example, `del` also recognizes `rm` and `era`.

### Transfer a file over serial

1. In the monitor, enter `xmrx NOTE.TXT`. When it prints that it is waiting,
   start an XMODEM upload of your sample text file in the terminal.
2. At the returned monitor prompt, enter `dir NOTE.TXT`. Confirm the file
   is listed. To send it back, enter `xmtx NOTE.TXT` and start an XMODEM
   receive in the terminal.
3. To receive files with their original names and sizes, run `xmrx`
   without a filename and send a YMODEM batch. Ctrl+X twice cancels a
   transfer.

[Serial transfer command reference](../reference/monitor-commands.md#memory-and-file-transfer)

## Debugging

Use the [sample Intel HEX file](https://raw.githubusercontent.com/jblang/z80ctrl/505023d25b728c97674928cbd437b76e4f37acb8/examples/hello.hex)
to try an instruction breakpoint.

1. Copy `HELLO.HEX` to the card. At the monitor, enter `loadhex hello.hex`
   and check that 45 bytes were loaded at `0100h–012Ch`.
2. Enter `haltsig halt`, `break opfetch 100`, and `debug 100`.
   Expect an opcode-fetch break at `0100h`.
3. Enter `break opfetch` and `watch opfetch` to match all instructions,
   then use `step`. The monitor disassembles the matched instruction.
   To finish at full speed, enter `run` and check for the greeting and prompt.

Use `break off` and `watch off` to clear the settings before the next
debugging session. The archived transcript below shows the earlier monitor's
cycle-by-cycle trace. Its `watch bus` output predates the current debugger.

<details>
<summary>Original wiki debugging transcript</summary>

Sometimes before a debugging session, it's helpful to clear out memory. We can do this with the fill command, and then use dump to confirm that it was cleared.

```
z80ctrl>fill 0 ffff 0
z80ctrl>dump 100
0100-01ff
0100   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
0110   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
0120   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
0130   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
0140   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
0150   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
0160   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
0170   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
0180   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
0190   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
01A0   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
01B0   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
01C0   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
01D0   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
01E0   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
01F0   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
```

Now we can reload the hello world program and show another hex dump of the program starting at address 100 and see the bytes that were loaded in. ASCII is shown to the right. The "hello, world" string that the program displays is visible.  Dots are used for non-printable characters.

```
z80ctrl>loadhex hello.hex
loading from hello.hex
loaded 45 bytes total from 0100-012c
z80ctrl>dump 100
0100-01ff
0100   31 FF FF 21  1E 01 CD 0A  01 76 7E A7  C8 CD 13 01   1..!.....v~.....
0110   23 18 F7 F5  DB 10 CB 4F  28 FA F1 D3  11 C9 68 65   #......O(.....he
0120   6C 6C 6F 2C  20 77 6F 72  6C 64 0D 0A  00 00 00 00   llo, world......
0130   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
0140   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
0150   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
0160   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
0170   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
0180   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
0190   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
01A0   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
01B0   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
01C0   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
01D0   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
01E0   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
01F0   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00   ................
```

Now we can disassemble the program from memory. The disassembler output shows the hex address (4 digits), followed by the hex bytes of the instruction (2 digits per byte), then the ASCII representation of those bytes. Again dots are used for non-printable characters.  Starting at address `011e`, the program ends and the string data begins. The disassembler doesn't know this is not code, but the ASCII output helps identify strings.

```
z80ctrl>disasm 100 130
0100  31 ff ff         1..    LD SP,FFFFH
0103  21 1e 01         !..    LD HL,011EH
0106  cd 0a 01         ...    CALL 010AH
0109  76               v      HALT
010a  7e               ~      LD A,(HL)
010b  a7               .      AND A
010c  c8               .      RET Z
010d  cd 13 01         ...    CALL 0113H
0110  23               #      INC HL
0111  18 f7            ..     JR -9
0113  f5               .      PUSH AF
0114  db 10            ..     IN A,(10H)
0116  cb 4f            .O     BIT 1,A
0118  28 fa            (.     JR Z,-6
011a  f1               .      POP AF
011b  d3 11            ..     OUT (11H),A
011d  c9               .      RET
011e  68               h      LD L,B
011f  65               e      LD H,L
0120  6c               l      LD L,H
0121  6c               l      LD L,H
0122  6f               o      LD L,A
0123  2c               ,      INC L
0124  20 77             w     JR NZ,119
0126  6f               o      LD L,A
0127  72               r      LD (HL),D
0128  6c               l      LD L,H
0129  64               d      LD H,H
012a  0d               .      DEC C
012b  0a               .      LD A,(BC)
012c  00               .      NOP
012d  00               .      NOP
012e  00               .      NOP
012f  00               .      NOP
0130  00               .      NOP
```

Now we enable watches on bus activity and opcode fetches and then display the watch status. If no address is specified, the entire address range is used.

```
z80ctrl>watch bus
z80ctrl>watch opfetch
z80ctrl>watch
watch status:
        bus: 0000-ffff
        memrd: disabled
        memwr: disabled
        iord: disabled
        iowr: disabled
        opfetch: 0000-ffff

usage:
        watch <type> [start] [end]
        watch <type> off to disable type
        watch off to disable all
```

We also enable breaks on IO writes and display the status to confirm:

```
z80ctrl>break iowr
z80ctrl>break
break status:
        memrd: disabled
        memwr: disabled
        iord: disabled
        iowr: 0000-00ff
        opfetch: disabled

usage:
        break <type> [start] [end]
        break <type> off to disable type
        break off to disable all
```

Now we will debug the program starting at address 100. The bus watch we enabled shows the bus status for every T cycle. The values of the address and data bus are shown, then the status of the control lines: rd/wr/rfsh (read, write refresh) mem/io (memory or IO request), m1 (start of a machine cycle), and so on.

Because we also enabled watches on opfetch, each instruction is disassembled in real time as it is executed by the Z80.
 The mnemonic and operands are displayed after the full instruction and its operands have been fetched.  In front of the mnemonic, the starting address of the instruction is displayed.

```
z80ctrl>debug 100
        ff17 00      rd   mem
        ff17 01
        0000 01                  m1
        0000 c3      rd   mem    m1
        0000 c3      rfsh
        0000 c3      rfsh mem
        0001 c3
        0001 00      rd   mem
        0001 00      rd   mem
        0002 01
        0002 01      rd   mem
        0002 01      rd   mem
        0100 01                  m1
        0000    JP 0100H
        0100 31 1    rd   mem    m1
        0001 31 1    rfsh
        0001 31 1    rfsh mem
        0101 31 1
        0101 ff      rd   mem
        0101 ff      rd   mem
        0102 ff
        0102 ff      rd   mem
        0102 ff      rd   mem
        0103 ff                  m1
        0100    LD SP,FFFFH
        0103 21 !    rd   mem    m1
        0002 21 !    rfsh
        0002 21 !    rfsh mem
        0104 21 !
        0104 1e      rd   mem
        0104 1e      rd   mem
        0105 1f
        0105 01      rd   mem
        0105 01      rd   mem
        0106 01                  m1
        0103    LD HL,011EH
        0106 cd      rd   mem    m1
        0003 cd      rfsh
        0003 cd      rfsh mem
        0107 cd
        0107 0a      rd   mem
        0107 0a      rd   mem
        0108 0b
        0108 01      rd   mem
        0108 01      rd   mem
        0108 01
        0106    CALL 010AH
        fffe 01
        fffe 01           mem
        fffe 01      wr   mem
        fffd 01
        fffd 09           mem
        fffd 09      wr   mem
        010a 09                  m1
        010a 7e ~    rd   mem    m1
        0004 7f      rfsh
        010a    LD A,(HL)
        0004 7f      rfsh mem
        011e 7f
        011e 68 h    rd   mem
        011e 68 h    rd   mem
        010b 69 i                m1
        010b a7      rd   mem    m1
        0005 a7      rfsh
        010b    AND A
        0005 a7      rfsh mem
        010c a7                  m1
        010c c8      rd   mem    m1
        0006 c9      rfsh
        010c    RET Z
        0006 c9      rfsh mem
        0006 c9
        010d c9                  m1
        010d cd      rd   mem    m1
        0007 cd      rfsh
        0007 cd      rfsh mem
        010e cd
        010e 13      rd   mem
        010e 13      rd   mem
        010f 13
        010f 01      rd   mem
        010f 01      rd   mem
        010f 01
        010d    CALL 0113H
        fffc 01
        fffc 01           mem
        fffc 01      wr   mem
        fffb 01
        fffb 10           mem
        fffb 10      wr   mem
        0113 11                  m1
        0113 f5      rd   mem    m1
        0008 f5      rfsh
        0113    PUSH AF
        0008 f5      rfsh mem
        0008 f5
        fffa f5
        fffa 68 h         mem
        fffa 68 h    wr   mem
        fff9 69 i
        fff9 38 8         mem
        fff9 38 8    wr   mem
        0114 39 9                m1
        0114 db      rd   mem    m1
        0009 db      rfsh
        0009 db      rfsh mem
        0115 db
        0115 10      rd   mem
        0115 10      rd   mem
        6810 11
        0114    IN A,(10H)
        6810 02
        0116 02                  m1
        0116 cb      rd   mem    m1
        000a cb      rfsh
        000a cb      rfsh mem
        0117 cb                  m1
        0117 4f O    rd   mem    m1
        000b 4f O    rfsh
        0116    BIT 1,A
        000b 4f O    rfsh mem
        0118 4f O                m1
        0118 28 (    rd   mem    m1
        000c 2a *    rfsh
        000c 2a *    rfsh mem
        0119 2a *
        0119 fa      rd   mem
        0119 fa      rd   mem
        011a fa                  m1
        0118    JR Z,-6
        011a f1      rd   mem    m1
        000d f3      rfsh
        011a    POP AF
        000d f3      rfsh mem
        fff9 f3
        fff9 38 8    rd   mem
        fff9 38 8    rd   mem
        fffa 3a :
        fffa 68 h    rd   mem
        fffa 68 h    rd   mem
        011b 6a j                m1
        011b d3      rd   mem    m1
        000e d3      rfsh
        000e d3      rfsh mem
        011c d3
        011c 11      rd   mem
        011c 11      rd   mem
        6811 13
        011b    OUT (11H),A
h       6811 68 h
```

Once the first IO write is encountered (outputting the h in hello, world), the breakpoint activates and execution stops.  Now we can single step instructions:

```
z80ctrl>s
        ff2d 00                                            busack
        fffb 00
        fffb 10      rd   mem
        fffb 10      rd   mem
        fffc 10
        fffc 01      rd   mem
        fffc 01      rd   mem
        0110 01                  m1
        0110 23 #    rd   mem    m1
        0010 23 #    rfsh
        0110    INC HL
```

Only enough bus cycles were run to execute a single instruction. We can continue stepping through a few more instructions, one at a time.

```
z80ctrl>s
        0010 00      rfsh mem
        0010 00
        0010 00
        0111 00                  m1
        0111 18      rd   mem    m1
        0011 18      rfsh
        0011 18      rfsh mem
        0112 18
        0112 f7      rd   mem
        0112 f7      rd   mem
        0112 f7
        0111    JR -9
z80ctrl>s
        0112 00
        0112 00
        0112 00
        0112 00
        010a 00                  m1
        010a 7e ~    rd   mem    m1
        0012 7e ~    rfsh
        010a    LD A,(HL)
z80ctrl>s
        0012 00      rfsh mem
        011f 00
        011f 65 e    rd   mem
        011f 65 e    rd   mem
        010b 65 e                m1
        010b a7      rd   mem    m1
        0013 a7      rfsh
        010b    AND A
```

We can now continue, and the program will run until the next breakpoint is encountered.

```
z80ctrl>c
        0013 00      rfsh mem
        010c 00                  m1
        010c c8      rd   mem    m1
        0014 c8      rfsh
        010c    RET Z
        0014 c8      rfsh mem
        0014 c8
        010d c8                  m1
        010d cd      rd   mem    m1
        0015 cd      rfsh
        0015 cd      rfsh mem
        010e cd
        010e 13      rd   mem
        010e 13      rd   mem
        010f 13
        010f 01      rd   mem
        010f 01      rd   mem
        010f 01
        010d    CALL 0113H
        fffc 01
        fffc 01           mem
        fffc 01      wr   mem
        fffb 01
        fffb 10           mem
        fffb 10      wr   mem
        0113 10                  m1
        0113 f5      rd   mem    m1
        0016 f5      rfsh
        0113    PUSH AF
        0016 f5      rfsh mem
        0016 f5
        fffa f5
        fffa 65 e         mem
        fffa 65 e    wr   mem
        fff9 65 e
        fff9 34 4         mem
        fff9 34 4    wr   mem
        0114 34 4                m1
        0114 db      rd   mem    m1
        0017 db      rfsh
        0017 db      rfsh mem
        0115 db
        0115 10      rd   mem
        0115 10      rd   mem
        6510 10
        0114    IN A,(10H)
        6510 02
        0116 02                  m1
        0116 cb      rd   mem    m1
        0018 cb      rfsh
        0018 cb      rfsh mem
        0117 cb                  m1
        0117 4f O    rd   mem    m1
        0019 4f O    rfsh
        0116    BIT 1,A
        0019 4f O    rfsh mem
        0118 4f O                m1
        0118 28 (    rd   mem    m1
        001a 2a *    rfsh
        001a 2a *    rfsh mem
        0119 2a *
        0119 fa      rd   mem
        0119 fa      rd   mem
        011a fa                  m1
        0118    JR Z,-6
        011a f1      rd   mem    m1
        001b f3      rfsh
        011a    POP AF
        001b f3      rfsh mem
        fff9 f3
        fff9 34 4    rd   mem
        fff9 34 4    rd   mem
        fffa 36 6
        fffa 65 e    rd   mem
        fffa 65 e    rd   mem
        011b 67 g                m1
        011b d3      rd   mem    m1
        001c d3      rfsh
        001c d3      rfsh mem
        011c d3
        011c 11      rd   mem
        011c 11      rd   mem
        6511 13
        011b    OUT (11H),A
e       6511 65 e
```

Once again it stops at an IO write (the e in hello world).  We'll single step through a few more instructions, then continue.

```
z80ctrl>s
        ff2d 00                                            busack
        fffb 00
        fffb 10      rd   mem
        fffb 10      rd   mem
        fffc 10
        fffc 01      rd   mem
        fffc 01      rd   mem
        0110 01                  m1
        0110 23 #    rd   mem    m1
        0010 23 #    rfsh
        0110    INC HL
z80ctrl>s
        0010 00      rfsh mem
        0010 00
        0010 00
        0111 00                  m1
        0111 18      rd   mem    m1
        0011 18      rfsh
        0011 18      rfsh mem
        0112 18
        0112 f7      rd   mem
        0112 f7      rd   mem
        0112 f7
        0111    JR -9
z80ctrl>s
        0112 00
        0112 00
        0112 00
        0112 00
        010a 00                  m1
        010a 7e ~    rd   mem    m1
        0012 7e ~    rfsh
        010a    LD A,(HL)
z80ctrl>s
        0012 00      rfsh mem
        011f 00
        011f 65 e    rd   mem
        011f 65 e    rd   mem
        010b 65 e                m1
        010b a7      rd   mem    m1
        0013 a7      rfsh
        010b    AND A
z80ctrl>c
        0013 00      rfsh mem
        010c 00                  m1
        010c c8      rd   mem    m1
        0014 c8      rfsh
        010c    RET Z
        0014 c8      rfsh mem
        0014 c8
        010d c8                  m1
        010d cd      rd   mem    m1
        0015 cd      rfsh
        0015 cd      rfsh mem
        010e cd
        010e 13      rd   mem
        010e 13      rd   mem
        010f 13
        010f 01      rd   mem
        010f 01      rd   mem
        010f 01
        010d    CALL 0113H
        fffc 01
        fffc 01           mem
        fffc 01      wr   mem
        fffb 01
        fffb 10           mem
        fffb 10      wr   mem
        0113 10                  m1
        0113 f5      rd   mem    m1
        0016 f5      rfsh
        0113    PUSH AF
        0016 f5      rfsh mem
        0016 f5
        fffa f5
        fffa 65 e         mem
        fffa 65 e    wr   mem
        fff9 65 e
        fff9 34 4         mem
        fff9 34 4    wr   mem
        0114 34 4                m1
        0114 db      rd   mem    m1
        0017 db      rfsh
        0017 db      rfsh mem
        0115 db
        0115 10      rd   mem
        0115 10      rd   mem
        6510 10
        0114    IN A,(10H)
        6510 02
        0116 02                  m1
        0116 cb      rd   mem    m1
        0018 cb      rfsh
        0018 cb      rfsh mem
        0117 cb                  m1
        0117 4f O    rd   mem    m1
        0019 4f O    rfsh
        0116    BIT 1,A
        0019 4f O    rfsh mem
        0118 4f O                m1
        0118 28 (    rd   mem    m1
        001a 2a *    rfsh
        001a 2a *    rfsh mem
        0119 2a *
        0119 fa      rd   mem
        0119 fa      rd   mem
        011a fa                  m1
        0118    JR Z,-6
        011a f1      rd   mem    m1
        001b f3      rfsh
        011a    POP AF
        001b f3      rfsh mem
        fff9 f3
        fff9 34 4    rd   mem
        fff9 34 4    rd   mem
        fffa 36 6
        fffa 65 e    rd   mem
        fffa 65 e    rd   mem
        011b 67 g                m1
        011b d3      rd   mem    m1
        001c d3      rfsh
        001c d3      rfsh mem
        011c d3
        011c 11      rd   mem
        011c 11      rd   mem
        6511 13
        011b    OUT (11H),A
e       6511 65 e
```

Now we'll disable bus watching, but instruction execution is still being watched.  Now if we single-step, it only outputsthe instruction and the address it started with. The bus cycles used to fetch the instruction are not shown.

```
z80ctrl>watch bus off
z80ctrl>s
        011d    RET
z80ctrl>s
        0110    INC HL
z80ctrl>s
        0111    JR -9
z80ctrl>s
        010a    LD A,(HL)
z80ctrl>s
        010b    AND A
z80ctrl>s
        010c    RET Z
```

Continuing, we can see all the instructions that execute for a single iteration of the loop that outputs each character.

```
z80ctrl>c
        010d    CALL 0113H
        0113    PUSH AF
        0114    IN A,(10H)
        0116    BIT 1,A
        0118    JR Z,-6
        011a    POP AF
        011b    OUT (11H),A
lz80ctrl>c
        011d    RET
        0110    INC HL
        0111    JR -9
        010a    LD A,(HL)
        010b    AND A
        010c    RET Z
        010d    CALL 0113H
        0113    PUSH AF
        0114    IN A,(10H)
        0116    BIT 1,A
        0118    JR Z,-6
        011a    POP AF
        011b    OUT (11H),A
```
The debugger stopped again on an IO write, which is outputting the second l in hello world.  When finished debugging, just `run` the program, and it will continue running at full speed from the location where execution was stopped.  Breakpoints and watches are ignored while running at full speed. The program finishes printing out "o, world". Once the program finishes, it executes a HALT instruction, which stops the Z80 and automatically returns control to the monitor.

```
lz80ctrl>run
o, world
z80ctrl>
```

</details>
