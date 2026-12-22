# Blog article plan

[Back from the Dead](../blog/2026-12-15-back-from-the-dead.md) covers the
`platformio` branch from January 2024 through December 14, 2026.

Reviewed on 2026-12-14 against the [17 archived posts](../blog/README.md),
the history of `platformio` through `29e2a10`, the default branch
`origin/master` through `d1d8e71` and the RomWBW fork through `c58179c`.
The review goes back to January 2018. It includes all 76 commits on
`master` since the last technical article, the [Rev 6 announcement](../blog/2020-10-03-z80ctrl-rev-6-and-cpuramrtc-board.md)
on 2020-10-03. Of those, 50 came after the last Hackaday post on 2021-06-17.

Announce the new site when the archive is live. Lead the feature series
with RomWBW, standalone ZSDOS and the disassembler. The roundup can run
between longer articles. The projects below are ideas to write and try.
Capture the demo on the equipment it names before publishing results.

Dates are Git committer dates in the recorded time zone. An earlier
author date is noted separately. Use the actual publication date for each
post. The [RomWBW commits](#matching-changes-in-the-romwbw-fork) are
in the fork. All other commit links point to z80ctrl.

| Subject | Article ideas |
| --- | --- |
| Project news and personal posts | [New documentation site](#a-new-home-for-the-z80ctrl-documentation-and-blog) · [Writing a post on a Z80](#can-i-write-this-blog-post-on-a-z80) · [Retrocomputing with AI](#if-im-programming-a-z80-for-fun-why-use-ai) · [Monitor roundup](#roundup--whats-new-at-the-monitor) |
| CP/M | [RomWBW and CP/NET](#1-booting-romwbw-on-z80ctrl) · [Standalone ZSDOS](#2-what-zsdos-adds-to-standalone-cpm-programs) · [An AltairZ80 image on two machines](#13-passing-a-floppy-between-a-simulator-and-a-real-z80) |
| Inside the machine | [Disassembler](#3-how-the-z80-disassembler-got-1722-bytes-smaller) · [Debugging the first program](#4-why-did-the-first-z80ctrl-program-get-10--5-wrong) · [ROMless boot](#11-how-does-a-z80-start-without-a-rom) · [Next-generation board](#10-inside-the-avr128db64-board-design) |
| Hands-on projects | [Data logger](#6-building-a-z80-data-logger-with-the-io-expander) · [Reaction timer](#7-a-reaction-timer-that-remembers-your-best-score) · [TMS9918A night sky](#12-drawing-a-night-sky-from-the-monitor) · [ColecoVision, fortunes and the BASIC clock](#shorter-articles) |
| Tools | [ZMODEM](#5-transferring-files-without-removing-the-sd-card) · [PlatformIO migration](#8-building-for-the-avr-the-z80-and-the-pc-with-platformio) · [Emulated Z80 tests](#9-testing-the-sd-card-package-with-an-emulated-z80) |

## A new home for the z80ctrl documentation and blog

Start with the question a returning reader might ask after finding the
old Rev 6 article. Where do I get the firmware, and what do I put on the
SD card? Give a short tour of the [project site](https://jblang.github.io/z80ctrl/)
by [downloading the Rev 6 package](../../README.md#latest-development-build),
finding the right [jumpers](../reference/classic-jumpers.md) and
[running GREET.PRG](../guides/monitor.md#run-your-first-program).
Show that greeting on the board.

Then follow one line of output back through [greet.asm](../../guest/greet.asm),
the [console calls](../reference/guest-assembly.md#console-and-byte-io)
and the ACIA handler in the [generated firmware reference](../developer/build-docs.md#generate-the-firmware-reference).
Show search and the source links for the revision that built the site.
Explain how moving the [wiki into the repository](../developer/plans/complete/builds-tests-and-documentation/documentation-overhaul.md)
lets a firmware change and its instructions ship together.
Close with the [blog archive](../blog/README.md) and an older post
whose hardware photos or video still help today. Point readers to the
guides for current instructions.

- **2018-05-16** — Moved the longer README sections into the wiki. [`2f1fa11`](https://github.com/jblang/z80ctrl/commit/2f1fa111037f6eb446aa2cfff306206b00198d23)
- **2026-12-08** — Imported the wiki into Git and added the task index and first-boot guide. [`91ea263`](https://github.com/jblang/z80ctrl/commit/91ea2637a5454c77a201048594d8d41e8be6b9d8) [`ec8478d`](https://github.com/jblang/z80ctrl/commit/ec8478d54f070d591fd71f4f25923e26c3a91b91)
- **2026-12-09** — Completed the firmware API reference and configuration audits. [`ef775d0`](https://github.com/jblang/z80ctrl/commit/ef775d044be4cd2ad90a3e333c82da0be25ca4a2)
- **2026-12-10** — Added GitHub Pages publishing and development downloads, then bundled the firmware and card files. [`2b4030c`](https://github.com/jblang/z80ctrl/commit/2b4030c1b9ac2ad141e1f89c9fcf7cab00a24bdd) [`9b3236a`](https://github.com/jblang/z80ctrl/commit/9b3236a58f6fb88d00ce72ee57e9f91895012eed) [`51a08e5`](https://github.com/jblang/z80ctrl/commit/51a08e5abef0cb8a2d3162448c9b3cf874c5b13f)
- **2026-12-12** — Added MkDocs search and navigation, then switched to MkDocs NG with Sumi. [`5f1f498`](https://github.com/jblang/z80ctrl/commit/5f1f49898878e4bec7c725b177156873d179a9ec) [`4ccded3`](https://github.com/jblang/z80ctrl/commit/4ccded38a989ef3234ebdc6734521270892c2125)
- **Pending commit** — Add the revision for the developer section, restored blog archive and automatic blog sidebar once committed.

## Can I write this blog post on a Z80?

In [December 2019](../blog/2019-12-22-new-features.md#seamless-cpm-integration)
you listed all the CP/M programs you'd gotten running from the monitor.
The one holdout was the ZDE editor. Seven years later, try writing the
article about fixing ZDE in ZDE itself.

Start with a copy of that 2019 paragraph in `POST.MD`. Open it with
ZDE 1.7 [directly from the monitor](../guides/cpm-on-fat.md#run-a-standalone-com-program)
on Rev 6. Show the bytes at `0080h` that tell the editor which file to
open. The [2019 launcher](https://github.com/jblang/z80ctrl/blob/4451aaaabf5a29fa2a7615b1dddad272c95316fb/bdosemu.c)
padded the command line with spaces. The fix put a zero byte after the
filename where ZDE expected one.

The [earlier board test](../developer/plans/complete/firmware/firmware-code-review.md#compatibility-and-hardware-coverage)
confirmed command-line loading. Try saving, reopening and revising a
short draft with today's ZSDOS runtime before committing to the whole
post. Send the finished Markdown to the PC with
[`sz POST.MD`](../guides/monitor.md#send-to-minicom-with-zmodem).
Check for trailing CP/M padding and show any cleanup needed. End with
the same paragraph on the serial terminal and the published site.

- **2019-12-02** — Added the first standalone BDOS implementation. [`60cae82`](https://github.com/jblang/z80ctrl/commit/60cae821c7b05f5ed8e32a32f53c89691f1323fd)
- **2026-11-22** — Fixed the command tail and recorded the ZDE simulator and Rev 6 checks. [`1dc380a`](https://github.com/jblang/z80ctrl/commit/1dc380abcbbe4a85415f41c505083e0cc62a3699) [`16b4de9`](https://github.com/jblang/z80ctrl/commit/16b4de9f31e594d1d1b2bd2d13ca7160bd137cc8)
- **2026-12-11 and 2026-12-13** — Switched standalone programs to ZSDOS and added ZMODEM sending. [`c856134`](https://github.com/jblang/z80ctrl/commit/c85613464de575eaa5f49e24ad3b0eb4752d1b76) [`036ba28`](https://github.com/jblang/z80ctrl/commit/036ba282ca88fdaf4ba174e15bbf02ba5563ced3)

## 1. Booting RomWBW on z80ctrl

In [June 2018](../blog/2018-06-28-transparent-paging.md), z80ctrl
could flash a RomWBW image, but running it meant pulling z80ctrl out
and fitting separate clock and serial boards. Open with that setup next
to a Rev 6 and the ROMless 512 KiB companion board. Today the monitor
loads the ROM into RAM and z80ctrl stays in the machine.

Show the boot menu, how HBIOS gets storage, serial I/O and time from
z80ctrl, and how one combo disk boots CP/M 2.2 and banked CP/M 3.
Use CP/NET to give the same FAT directory a drive letter on both systems.
Map it with `NETWORK`, copy a file to the local image with PIP and read
it back. Draw the two paths taken by that one copy. K: goes through
NDOS and the resident SNIOS to the AVR's shared BDOS service. A: goes
through the block driver to the disk image.
[RomWBW guide](../guides/romwbw.md) · [CP/NET setup](../guides/romwbw.md#start-cpnet-and-map-the-drive).

### z80ctrl firmware and tests

- **2026-12-07** — Initial RomWBW launcher and AVR services for HBIOS, plus the original CP/NET server. Authored on 2026-12-05. [`34e8b94`](https://github.com/jblang/z80ctrl/commit/34e8b945f0ffffada3badf98ac6fa2658e4d5a9a) [`1b67be5`](https://github.com/jblang/z80ctrl/commit/1b67be5ced48bca3732c822bb775a6d89f661ec4) [`9c88687`](https://github.com/jblang/z80ctrl/commit/9c88687cd725ed810c09dd8a5f4a7096d314a283)
- **2026-12-11** — Added `share`, switched to numbered disk images, moved mapped file I/O to the shared BDOS request, and adopted stock drive mapping on both slices. [`1c37662`](https://github.com/jblang/z80ctrl/commit/1c37662aa1dc6fbcbd22190f1d2239088c109aa0) [`bd1eddf`](https://github.com/jblang/z80ctrl/commit/bd1eddf9e104a3cea7ba85a149105c5a2fc71a80) [`15b8a08`](https://github.com/jblang/z80ctrl/commit/15b8a08be5edb24719696434716437e6e43c6e5e) [`f23d9d8`](https://github.com/jblang/z80ctrl/commit/f23d9d837c5c2b4669a496ebb37de759f3fdbef1)
- **2026-12-11** — Both slices completed a 16,640-byte round trip on the replacement disk. Identify the disk and mapper if quoting timings. [`8189c77`](https://github.com/jblang/z80ctrl/commit/8189c7784f17dae64f40f2d326c29f64b6fa6d63) [Rev 6 results](../developer/plans/complete/builds-tests-and-documentation/guest-service-board-tests.md#hardware-run-on-2026-12-11).
- **2026-12-12** — The host harness read a shared file through both packaged clients. [`4c64845`](https://github.com/jblang/z80ctrl/commit/4c6484562cc221ccaea4207f5eed320c28b697e4)
- **2026-12-12** — Fixed intermittent RomWBW relaunches on Rev 6 by setting the starting bank before the first fetch. [`b73f36d`](https://github.com/jblang/z80ctrl/commit/b73f36da924872ef9562a52b1a0f301db59e7dbc)

### Matching changes in the RomWBW fork

- **2026-12-07** — Added the ROMless memory manager and disk driver, followed by system, clock and serial support. Authored on 2026-12-05. [`2ebcbf8`](https://github.com/jblang/RomWBW/commit/2ebcbf8095b0f63b90bc91f52b1c00ec4dba2ea3) [`20d93a8`](https://github.com/jblang/RomWBW/commit/20d93a8dec160ffb3e600ca4388d7939079805ac)
- **2026-12-07** — Added DMA requesters for CP/NET 1.2 and 3.0. Authored on 2026-12-05. [`6f942d6`](https://github.com/jblang/RomWBW/commit/6f942d6c0c46720d5a5bd8ea5c6c9abebee412b5) [`897d847`](https://github.com/jblang/RomWBW/commit/897d847cd8233014c6dcc3654d2aa510bc879f1f)
- **2026-12-11** — Routed exported drives through the shared BDOS mailbox and packaged the stock loaders and `NETWORK`. [`0775ea5`](https://github.com/jblang/RomWBW/commit/0775ea58e4fc74122c4289bc01474ce94871a9b6) [`63e655c`](https://github.com/jblang/RomWBW/commit/63e655c268066c95edfd38fc4c713f67d316aa43)
- **2026-12-12** — Added discovery of up to four ACIAs. [`c58179c`](https://github.com/jblang/RomWBW/commit/c58179c357aa2ac28471c0d1de763cabd63b2d17)

## 2. What ZSDOS adds to standalone CP/M programs

In [2019](../blog/2019-12-22-new-features.md#seamless-cpm-integration),
COM programs could see one FAT directory and more drives were on the
wish list. Set `path /TOOLS` and `share B /WORK` at the monitor.
Start MBASIC from a games directory on A: and save a modified copy
of [Bagels](../guides/cpm-on-fat.md#basic-games-from-the-sd-card)
on B:. Find the copy in `/WORK` at the monitor. Explain where the
matching `zsdos.bin` replaces the old `bdos.bin`.

Follow with the board-tested 130-record copy between directories. Run
`COPY.COM` explicitly so the monitor's `copy` command doesn't take over.
Check the preserved modification date with ZXD. Show how two open files
let alternating reads and writes cross a 16 KiB extent boundary. Leave
the booted CP/NET session to the RomWBW article.
[Drive letters](../guides/cpm-on-fat.md#drive-letters-and-fat-directories) · [File dates](../guides/cpm-on-fat.md#file-dates) · [Copy test](../developer/firmware-build.md#cpm-record-io-regression).

- **2019-12-02** — First AVR BDOS implementation for standalone CP/M programs. [`60cae82`](https://github.com/jblang/z80ctrl/commit/60cae821c7b05f5ed8e32a32f53c89691f1323fd)
- **2019-12-05** — Revised the first implementation, including directory and record behavior. Authored on 2019-12-03. [`cabc1bc`](https://github.com/jblang/z80ctrl/commit/cabc1bc0853d6d86b4ea66fda9239b1d9332f41c)
- **2026-12-10** — Fixed FatFs flush retries and timestamp handling. [`b178968`](https://github.com/jblang/z80ctrl/commit/b178968230aa14886607e5a5ede156d139e2021c)
- **2026-12-11** — Replaced the standalone runtime with ZSDOS and then moved its record I/O onto the shared handler. A board run verified preserved dates and the 130-record copy. [`c856134`](https://github.com/jblang/z80ctrl/commit/c85613464de575eaa5f49e24ad3b0eb4752d1b76) [`15b8a08`](https://github.com/jblang/z80ctrl/commit/15b8a08be5edb24719696434716437e6e43c6e5e) [Board results](../developer/plans/complete/builds-tests-and-documentation/guest-service-board-tests.md#hardware-run-on-2026-12-11).

## 3. How the Z80 disassembler got 1,722 bytes smaller

The [draft](disassembler.md) and [outline](disassembler-outline.md) follow one
instruction from the monitor listing into the opcode map, then show where
the Rev 6 firmware saved 1,722 bytes.

- **2020-07-22** — Earlier decoder rewrite for background. [`99e537b`](https://github.com/jblang/z80ctrl/commit/99e537b15f97654121939e53f8f24069b6bfed64)
- **2026-12-13** — Corrected signed displacements, indexed CB decoding and debugger instruction boundaries. Authored on 2026-12-12. [`9ace449`](https://github.com/jblang/z80ctrl/commit/9ace4496c32c5033858f760ff8954f3c6431910f)
- **2026-12-13** — Reduced the linked Rev 6 build and added a listing comparison with 694 assembled instructions. [`81563a2`](https://github.com/jblang/z80ctrl/commit/81563a25bb782473d3cd2e8e4736bb2512abb5bd) [`b7f2179`](https://github.com/jblang/z80ctrl/commit/b7f21799f29fae462b0f2ed54bc1d6df59708137)

## If I'm programming a Z80 for fun, why use AI?

Follow the [disassembler article](#3-how-the-z80-disassembler-got-1722-bytes-smaller)
with a personal essay about getting back into z80ctrl. Open with the
[original breadboard](../hardware/breadboard.md) and the day you
[first booted CP/M](../blog/2019-01-04-one-year-of-z80ctrl.md).

> Half the fun of z80ctrl has always been mashing up old and new.
> The whole project started with me wiring an AVR to a Z80. (OK,
> I guess the AVR is getting pretty retro itself these days.) I got
> the AVR to impersonate an Altair floppy controller and booted CP/M
> on the Z80. My eight-inch floppy was a file on a microSD card.
>
> Since I picked z80ctrl back up this year, I've had AI help with every
> new feature. I just don't have enough free time to have figured all
> that out on my own. A lot of it would never have gotten done.
>
> So what did I do with some of the time I saved? I took a Z80
> disassembler I'd already spent entirely too much time optimizing
> and tried to make it even smaller.

Frame this as a friendly counterpoint to [RC2014's AI policy](https://rc2014.co.uk/ai-policy/).
RC2014 aims to keep its kits AI-free and leaves hobbyists to choose
what they enjoy. Take its concern about learning seriously. When you
ask AI for an answer, what do you miss out on learning for yourself?

Show what made you proud of the [2020 design](https://github.com/jblang/z80ctrl/blob/99e537b15f97654121939e53f8f24069b6bfed64/firmware/disasm.c).
Grouping words by length let a single byte encode both length and
position. You even saved the terminating zero on each word. Talk about
the appeal of tiny demoscene programs. Once the code fits, finding a
way to shave off one more byte is still a perfectly good reason to
spend an evening on it.

Let readers play along. How many Z80 mnemonics can they find in
`nopopush`? Starting at offsets 0, 2 and 4 gives `nop`, `pop` and
`push`. [Overlapping words](../developer/plans/complete/firmware/disassembler-size.md#literal-tables)
saved 96 bytes in one prototype. How far would you go to save another two?

Make the turning point the moment you realized how much tunnel vision
you had about your own design. Describe how working with AI got you
to ask a question you doubt you'd have thought of on your own.

> I'd spent all this time figuring out how to store each word in as
> few bytes as possible. How many copies of the code to read those
> words was I paying for?

Give readers two experiments starting from the same 86,830-byte Rev 6
image. [Rearranging the opcode table](../developer/plans/complete/firmware/disassembler-size.md#named-lookup-tables)
from columns into rows added 20 bytes. Leaving the data alone and
[forcing GCC to inline `append_literal`](../developer/plans/complete/firmware/disassembler-size.md#disassembler-inlining)
added 122. Show the calls and the code that GCC put in their place.

Then explain why you were happy to let AI automate the prototypes,
builds and measurements. In one experiment six functions could each
have `noinline` on or off. Would you have tried all 64 combinations
on three different table layouts? What did you want to try once you
could get an answer to a question like that?

Come back to that question with the [six bytes you chose to keep](../developer/plans/complete/firmware/disassembler-size.md#named-lookup-tables).
Sharing the two directions of `LD` worked, but keeping them separate
gave every wide table the same indexing rule. Explain how you weighed
that tradeoff and what you'd look for in the compiler output next time.
Bring it back to the two chips on the breadboard. You started out using
the AVR to see what the Z80 was doing. Now, with a little help from AI,
you found yourself looking at AVR instructions to see what the compiler
was doing. That's an extra puzzle you got to solve in the time you had
for the hobby.

If you want a closing joke, take RC2014 up on its invitation to use
ELIZA. Imagine it asking, “How long have you felt this way about
those six bytes?”

- **2018-01-06 and 2018-01-15** — Traced the Z80 bus with the AVR, then added Altair disk emulation and the boot command. [`0d55851`](https://github.com/jblang/z80ctrl/commit/0d5585153c2775da8ade068d30196cad52e94d8b) [`1d7fe35`](https://github.com/jblang/z80ctrl/commit/1d7fe356954c9d6161cb91b0932360fc709d1a2e) [`1d6990f`](https://github.com/jblang/z80ctrl/commit/1d6990f777e74f268ac12502a0130ffc626181d1)
- **2020-07-22** — Rewrote the disassembler with length-coded tokens. [`99e537b`](https://github.com/jblang/z80ctrl/commit/99e537b15f97654121939e53f8f24069b6bfed64)
- **2026-12-08 and 2026-12-11** — Added repository instructions for coding agents, then the size and compatibility review criteria. [`ec8478d`](https://github.com/jblang/z80ctrl/commit/ec8478d54f070d591fd71f4f25923e26c3a91b91) [`40d521e`](https://github.com/jblang/z80ctrl/commit/40d521e48013b48389748070b6e4b201d467b60e)
- **2026-12-13** — Reduced the decoder's footprint and recorded the experiments, including alternatives that didn't make it into the firmware. [`81563a2`](https://github.com/jblang/z80ctrl/commit/81563a25bb782473d3cd2e8e4736bb2512abb5bd) [`5048d1f`](https://github.com/jblang/z80ctrl/commit/5048d1fc4d08a2743fd34910e67917991828c3b5)

## 4. Why did the first z80ctrl program get 10 + 5 wrong?

Open with how the program resurfaced. You asked an AI assistant to look
through Git for blog ideas and got a bug report on the 16 bytes from
the [first commit](https://github.com/jblang/z80ctrl/blob/0d5585153c2775da8ade068d30196cad52e94d8b/test.asm)
mentioned in [One Year of z80ctrl](../blog/2019-01-04-one-year-of-z80ctrl.md).
Let readers predict the result before showing the write to `000Fh`.
Use today's debugger on scratch RAM at base zero. Load the original
at `0000h`, set both a write breakpoint and a write watch on `000Fh`,
and start with `debug 0`. The breakpoint catches the result before the
infinite loop. Trace the reads to see where the second number came from.

The assembled source matches the [firmware byte array](https://github.com/jblang/z80ctrl/blob/0d5585153c2775da8ade068d30196cad52e94d8b/z80ctrl.c).
A replay using the [chips Z80 emulator] gave these results, starting
with the original data each time.

| Opcode at `0003h` | HL after the load | Byte read by `ADD A,(HL)` | Result at `000Fh` |
| --- | --- | --- | --- |
| `2Ah` — `LD HL,(ADR2)` | `0005h` | `00h` at `0005h` in the instruction itself | 10 |
| `21h` — `LD HL,ADR2` | `000Eh` | `05h` from `ADR2` | 15 |

Show how the parentheses turn the two bytes at `ADR2` and `ADR3`
into a pointer. Change just the opcode with `poke` and try again.
Capture both runs on Rev 6. Keep the host replay separate from any
account of what happened on the original breadboard.
[Monitor debugging](../guides/monitor.md#debugging) · [Watch conditions](../reference/monitor-commands.md#execution-and-debugging).

- **2018-01-06** — Committed the program, memory loader and bus trace. [`0d55851`](https://github.com/jblang/z80ctrl/commit/0d5585153c2775da8ade068d30196cad52e94d8b)
- **2018-01-18 and 2018-01-20** — Added tracing, then memory, I/O and opcode breakpoints and watches. [`8cfda0d`](https://github.com/jblang/z80ctrl/commit/8cfda0df660080360385ef4c556e1480ab3a091e) [`55d606b`](https://github.com/jblang/z80ctrl/commit/55d606bba488cdc252e1349c7105f22441de0b2d)
- **2018-05-22 and 2020-06-14** — Added `poke` and later sped up the debugger loop. [`a1bfe13`](https://github.com/jblang/z80ctrl/commit/a1bfe13db6db2ed3078eddd87ae23652c895bb0e) [`d51458c`](https://github.com/jblang/z80ctrl/commit/d51458c2ac871c637ecf701d1993d7650e6f4aee)
- **2026-12-12** — Separated stop conditions from reporting in `break` and `watch`. [`66737c1`](https://github.com/jblang/z80ctrl/commit/66737c1d14c6c552fc43459ad07ff624e01a8a1a)

## 5. Transferring files without removing the SD card

Send a ZMODEM batch from Minicom at the empty monitor prompt, run a
program from the upload, then use `sz` on the board to send the files back.
Compare an empty file and a binary that spans many buffers. Repeat the
upload to show how the monitor handles duplicate names. On the trip
back the host decides what to do with duplicates.

Diagram why `sz -vv -b -w 1024` matters on the host. The board advertises
one 1 KiB window and alternates two buffers so the UART interrupt can
fill one while FatFs writes the other. Show how this works without
hardware flow control. Quote the measured board speed and peak stack
figures from the completed stack review, and separate compiler and
feature flag changes from any savings attributed to the transfer code.
[Minicom setup](../guides/monitor.md#send-from-minicom-with-zmodem) · [Transfer checklist](../developer/hardware-validation.md#serial-file-transfers) · [Stack measurement results](../developer/plans/complete/firmware/zmodem-stack-use.md).

- **2018-06-30** — Added the monitor's XMODEM send and receive commands. [`9a49870`](https://github.com/jblang/z80ctrl/commit/9a4987066c8d169f951071805e22ad36924b6945)
- **2020-11-24** — Added YMODEM receive. This and the archived XMODEM discussion establish the earlier workflow. [`cfd0b77`](https://github.com/jblang/z80ctrl/commit/cfd0b77ddb5cb2ef8eb5d371c0673b9228468312) [New and Improved!](../blog/2018-05-22-new-and-improved.md).
- **2026-12-13** — Added automatic ZMODEM receive and batch send, then optimized the transfer routines and made X/YMODEM opt-in. [`036ba28`](https://github.com/jblang/z80ctrl/commit/036ba282ca88fdaf4ba174e15bbf02ba5563ced3) [`4e01bf1`](https://github.com/jblang/z80ctrl/commit/4e01bf179c42b57fd42712a6b979fe9eca54bba6)

## 6. Building a Z80 data logger with the I/O expander

Turn a potentiometer, then show its motion on a graph made from the
SD card's CSV file. Write a native program that samples an MCP3008 once
a second, timestamps the readings with the RTC and writes them to a
new file. Have the reader draw a staircase or a triangle by hand and
see how close the trace comes.

Start with the [GPIO loopback](../guides/native-programming.md#accessing-the-io-expander)
to show what's changed since the [MBASIC examples](../blog/2018-12-15-io-expander-from-mbasic.md).
[Reserve SPI1](../hardware/io-expander.md#reserve-populated-spi-headers)
in the firmware build before connecting the ADC. Show how the
[three-byte exchange](../reference/guest-assembly.md#iox-spi) under
one chip select leaves GPIO selection alone. Check status before using
the reply and reload the command bytes for each sample.
[Close the file](../reference/guest-assembly.md#native-sd-files) and
show it with `type`. The host mock can illustrate the exchange while
the expander awaits [hardware checks](../developer/plans/loose-ends/iox-hardware-validation.md).
Capture a real trace before publishing the project.

- **2018-12-15 and 2018-12-30** — First Z80 access to the expander and the LCD clock example. [`543053a`](https://github.com/jblang/z80ctrl/commit/543053adc2433f524ec2b8f5b852e17668c18d8b) [`ecdf761`](https://github.com/jblang/z80ctrl/commit/ecdf7611c8bff4d624d0c1850f6d1ca5b47a6b15)
- **2026-12-12** — Introduced packed selectors for GPIO, RTC and timer access, then moved whole SPI transactions to DMA. [`f1463b5`](https://github.com/jblang/z80ctrl/commit/f1463b5dca348ce7d1023a26aa891014cd76fcd1) [`828a0df`](https://github.com/jblang/z80ctrl/commit/828a0dff4ac102f12bf12418f658b66f0c7c3d2b) [`b2945fe`](https://github.com/jblang/z80ctrl/commit/b2945feb9c53950fa4523423a586236ad020de5f)

## 7. A reaction timer that remembers your best score

Write a small `.PRG` that waits an unpredictable interval, prints GO
and times the next keypress. Catch false starts. Poll the AVR's 50 Hz
counter and show scores in 20 ms steps. Play at two Z80 clock speeds
to show the difference between counting instructions and measuring time.
Allow for terminal latency. For a second version, use a button and LED
on the expander.

The basic game works without an RTC. With a battery-backed clock fitted,
reserve a few unused NVRAM bytes for initials and the best time. Check
capacity first, preserve any existing data and demonstrate the score
surviving a power cycle. The earlier clock articles used the calendar.
The stopwatch and persistent score use two independent services.
[Timer example](../../guest/ticks.asm) · [Console polling](../reference/guest-assembly.md#console-and-byte-io) · [NVRAM calls](../reference/guest-assembly.md#rtc-and-nvram).

- **2018-05-21** — Added run-time clock selection. [`3c08d9a`](https://github.com/jblang/z80ctrl/commit/3c08d9a26c8978dbf1e240b4bfa26d14159a214f)
- **2026-12-07** — Exposed RTC RAM to guests and added a 50 Hz timer, then moved the timer to the shared DMA port. Authored on 2026-12-05 and 2026-12-06 respectively. [`1b67be5`](https://github.com/jblang/z80ctrl/commit/1b67be5ced48bca3732c822bb775a6d89f661ec4) [`adc68f6`](https://github.com/jblang/z80ctrl/commit/adc68f6444079546d2d73c51fc42e0358428028c)
- **2026-12-12** — Added byte access to the timer and RTC RAM and grouped their selectors. [`f1463b5`](https://github.com/jblang/z80ctrl/commit/f1463b5dca348ce7d1023a26aa891014cd76fcd1) [`828a0df`](https://github.com/jblang/z80ctrl/commit/828a0dff4ac102f12bf12418f658b66f0c7c3d2b)

## 8. Building for the AVR, the Z80 and the PC with PlatformIO

Put the [old firmware Makefile](https://github.com/jblang/z80ctrl/blob/d1d8e71f24e81b93069692574dc5920f924b91c3/firmware/Makefile)
beside [the Rev 6 settings](../../firmware/avr.ini). Pick a familiar
option, such as which RTC to use, and show where it moved. Build the
[firmware HEX](../developer/firmware-build.md#build-rev-6) from the repository root.

Then personalize the greeting in [greet.asm](../../guest/greet.asm)
in a scratch checkout. Follow the change through the [`guest` and
`sd-card` targets](../../guest/README.md#build-the-guest-software)
to the serial console on Rev 6. Show which outputs changed, check that
the AVR image stayed the same and repeat the build without edits.

Use the [migration record](../developer/plans/complete/builds-tests-and-documentation/platformio-build.md) to explain
how `host` and `host-win` build the pinned assembler, how `guest-compare`
checks all 13 binaries against SjASMPlus and why the separate
[`romwbw` target](../developer/romwbw-port.md#build-the-rom-and-disk-image)
still calls the upstream build scripts. Leave the emulated boot to the
next article.

- **2024-01-28 and 2024-02-01** — First ATmega1284P PlatformIO build, followed by the library layout. [`98723dd`](https://github.com/jblang/z80ctrl/commit/98723dd7ecfed2f261fc6942183d959b0afec3b5) [`f5725d9`](https://github.com/jblang/z80ctrl/commit/f5725d99b0849eb9510c29972a75b47656005d38)
- **2026-12-07 and 2026-12-09** — Enabled builds from the repository root and added the classic bootloader environment. [`cfe1f62`](https://github.com/jblang/z80ctrl/commit/cfe1f6200a3ac559b73d731aaf2a859dcf44e8fa) [`e38e076`](https://github.com/jblang/z80ctrl/commit/e38e0767894b4b72462aac686536fdab11481da4)
- **2026-12-12** — Moved the host tests, Z80 assembler, guest builds and RomWBW staging into PlatformIO. Retired the guest Makefile and old host build scripts. [`5d850d2`](https://github.com/jblang/z80ctrl/commit/5d850d29b2b303b234b0a8e4a0abb98e6012a329) [`d6a9726`](https://github.com/jblang/z80ctrl/commit/d6a9726a41e55425f75980e134b0462ad74babf2) [`377d88f`](https://github.com/jblang/z80ctrl/commit/377d88fe5baf1dca9ec3d5d1729dfe8a18f68212)
- **2026-12-13** — Separated AVR and host settings so firmware flag changes can reuse guest and RomWBW artifacts. [`e808bfa`](https://github.com/jblang/z80ctrl/commit/e808bfac6d93a7a922fdf323b8ab7158796c52b7)

## 9. Testing the SD card package with an emulated Z80

Show what the test actually uses from the downloadable ZIP. The host
build runs production monitor and service code, executes the assembled
guest on a banked Z80 model, and works against a disposable FAT image.
Show the `share3` log from booting banked CP/M 3 and reading `HELLO.TXT`
through the CP/NET client installed on the packaged disk. Pair it with
the same exchange from the RomWBW article and ask readers to spot
which transcript came from the board.

Use the [interactive host monitor] to try the same boot by hand. Include
the `/SHARE/HELLO.TXT` file that the [scripted boot] adds to the image
and export `/SHARE` as drive C. Explain how a replay seed and retained
logs help investigate a failure in the scripted run.

The emulation results cover the packaged software path. Physical clock
and bus timing need the board checks. See the [package check].

- **2026-12-07** — Added native guest programs and test suites that can run on a board or under a harness. [`06dc9d2`](https://github.com/jblang/z80ctrl/commit/06dc9d22488bd233c5fc495c2d4a80b027a60e79)
- **2026-12-10** — Published development downloads and pinned the RomWBW build input in CI. [`9b3236a`](https://github.com/jblang/z80ctrl/commit/9b3236a58f6fb88d00ce72ee57e9f91895012eed) [`32574ac`](https://github.com/jblang/z80ctrl/commit/32574aca0ee0ef468880648fa6fba2702861d406)
- **2026-12-12** — Added the host harness, authored 2026-12-11. Exercised the packaged CP/NET clients and booted the ZIP contents in CI. [`9493b85`](https://github.com/jblang/z80ctrl/commit/9493b85cfe18e5deafb96101b051d00c9fbf78ed) [`4c64845`](https://github.com/jblang/z80ctrl/commit/4c6484562cc221ccaea4207f5eed320c28b697e4) [`0425886`](https://github.com/jblang/z80ctrl/commit/04258868394c421120330a376004465adaa4d776)

## 10. Inside the AVR128DB64 board design

Use the KiCad render to show what's different from the Classic Rev 6
and its companion board. Pick two changes for diagrams, such as I/O
wait-state generation in the AVR's configurable logic and direct access
to the Z80 bus. Explain the choice to put banked RAM and the RTC on the
new board and keep the CPU separate. Frame this as a design preview and
include the hardware validation status at publication. Identify the branch
and revision shown in each render. The current `platformio` design notes
describe the earlier banking switch and serial links. The later
`master` schematic uses software-controlled banking.
[NG design and render](../developer/plans/hardware-designs/nextgen-design.md) · [Wait logic tables](../developer/plans/hardware-designs/nextgen-design.md#wait-logic).

- **2023-11-28** — First AVR128DB64 board design. [`062773d`](https://github.com/jblang/z80ctrl/commit/062773db04269946513f2fdd50db1ad0bc552757)
- **2024-01-05 and 2024-01-17** — Switched to RCBus-80 footprints and added onboard serial UPDI programming. [`c2273bf`](https://github.com/jblang/z80ctrl/commit/c2273bfefbc6141c00546771cdd3824a8f2e6473) [`00beebd`](https://github.com/jblang/z80ctrl/commit/00beebd1ddbe873ee7d8cfb39abd45438d0018b1)
- **2024-02-07** — Removed the serial bus links and gave the AVR control of banking in the NG design on `master`. This CAD change is on the other side of the branch split. [`d1d8e71`](https://github.com/jblang/z80ctrl/commit/d1d8e71f24e81b93069692574dc5920f924b91c3)
- **2024-02-01 and 2024-02-14** — Began sharing GPIO, SPI, UART and timer interfaces across AVR families on `platformio`. [`6673e4b`](https://github.com/jblang/z80ctrl/commit/6673e4b20356c7a82570d90989f1a36ee9c19e9d) [`4f10b23`](https://github.com/jblang/z80ctrl/commit/4f10b2394ab402de2c41c2ad0afbe575e2eb1f37) [`abc8356`](https://github.com/jblang/z80ctrl/commit/abc8356fd0a7ea945d9802d6aaa8cf10b427716f) [`9a02a7b`](https://github.com/jblang/z80ctrl/commit/9a02a7b351e977559511fb5eead5711b034dfcfe)
- **2026-11-21** — Unified the AVR interfaces and moved chip-select policy into the peripheral layer. [`b712f96`](https://github.com/jblang/z80ctrl/commit/b712f9646052c78e9c254c6f4ded2f42a7149aa8)

## 11. How does a Z80 start without a ROM?

The [original paging post](../blog/2018-06-04-paging-support.md)
mentioned the idea of eliminating the ROM. Show who puts the first
instruction in RAM. Follow a native program from its two-byte load
address through the AVR's bus request and RAM writes to the Z80's first
fetch. Use `GREET.PRG` at `1000h` and look for the jump `C3 00 10` at
`0000h`. Diagram the bus handoff and compare it with starting a program
already assembled for zero.

For the finale, make two tiny programs print different ASCII animals and
halt. Load both at `1000h` in separate 64 KiB windows on the 512 KiB
board. Alternate `base 0` and `base 10000` and use `run 1000` each time.
Show the two RAM dumps side by side. The CPU resets on each launch,
but both programs stay in RAM.
[Bus interface](../hardware/classic-design.md#z80-bus-interface) · [Native header](../guides/native-programming.md#write-a-first-program) · [Reset code](../../firmware/lib/bus/z80.c).

- **2018-01-06 and 2018-01-09** — Loaded the first program into RAM, then installed a jump to the Altair Turnkey Monitor at reset. [`0d55851`](https://github.com/jblang/z80ctrl/commit/0d5585153c2775da8ade068d30196cad52e94d8b) [`ab16f5e`](https://github.com/jblang/z80ctrl/commit/ab16f5e803606424f7d09d077724d29c6b2fc883)
- **2018-01-10 and 2018-06-26** — Added the interactive `run` command and later automatic paging. [`9f85a86`](https://github.com/jblang/z80ctrl/commit/9f85a86b44b2b23eb408e799acc338125a0be6f3) [`8fd3e7d`](https://github.com/jblang/z80ctrl/commit/8fd3e7d4d816969da00238256113253f3ee1e639)
- **2019-12-22 and 2020-09-19** — Added `.PRG` launching and then support for the companion board's two 32 KiB windows. [`4451aaa`](https://github.com/jblang/z80ctrl/commit/4451aaaabf5a29fa2a7615b1dddad272c95316fb) [`ee17de8`](https://github.com/jblang/z80ctrl/commit/ee17de8eb263034115153dba71b0817a9570f208)

## 12. Drawing a night sky from the monitor

The [video card announcement](../blog/2018-06-15-companion-project.md)
listed VRAM commands. Put them to work with the Z80 stopped. Use a
TMS9918A and a monitor script to draw constellations in text mode.
Show how the name table places stars and the pattern table decides
what each star looks like. Load a second eight-byte star pattern and
watch every occurrence change at once. Give readers two patterns to
edit and a small sky map to make their own.

Use `tmsreg` to find the tables, `tmslbin` to load the map and patterns
and `tmsdump` to inspect one glyph. Compare a temporary VRAM edit with
a custom 2,048-byte `FONT.BIN` on a spare card at startup. The font
can now change without rebuilding the firmware. Photograph the result
on a fitted board.
[Video commands](../reference/monitor-commands.md#optional-video-and-flash) · [Text initialization](../../firmware/lib/peripherals/tms9918.c) · [Stock font](../../guest/assets/FONT.BIN).

- **2018-06-10, 2018-06-13 and 2018-06-16** — Added TMS support, VRAM fill and dump, then loading from a file. [`ebeeab3`](https://github.com/jblang/z80ctrl/commit/ebeeab3f2eb2e0bed0227f69bf36e41bc00c4caa) [`d83f883`](https://github.com/jblang/z80ctrl/commit/d83f88352b27d2df1a617df45294535d62713d80) [`f352132`](https://github.com/jblang/z80ctrl/commit/f35213290f4dd1108d6373a64a9ed6aa744e1698)
- **2020-02-12, 2020-06-13 and 2020-07-18** — Restored text mode, detected video ports and added register reporting. [`fd861d3`](https://github.com/jblang/z80ctrl/commit/fd861d334631ed26cdc55ad12c05552b8b763e8b) [`c3903a4`](https://github.com/jblang/z80ctrl/commit/c3903a4aeb391f6ba7f03fffcd794ab367763c9d) [`97410ed`](https://github.com/jblang/z80ctrl/commit/97410ed7541f03103c8500ab07d5535b25a881b8)
- **2026-12-11** — Moved the startup font to the SD card. [`2eeb9f1`](https://github.com/jblang/z80ctrl/commit/2eeb9f14e87a3726a6265461dfaacbf8f756823d)

## 13. Passing a floppy between a simulator and a real Z80

Use the same disposable application disk in AltairZ80 and on Rev 6.
Write a tiny maze generator in SPL in the simulator. Close the disk,
transfer its `.DSK` file, boot CP/M on the board and compile the program
there. Save a maze as text on B:, unmount cleanly and open the disk
back in the simulator to print the puzzle.

Follow a sector of that save through the emulated 88-DISK ports into a
137-byte sector in the file. Explain why the disk BIOS can work without
knowing about FAT. The [2018 DMA experiment](../blog/2018-05-24-dma-disk-transfers.md)
used a different interface at `FDh`. Keep this demo on the floppy path
at `08h–0Ah` with the same geometry on both machines.
[Boot and SPL walkthrough](../guides/altairz80-disk-images.md) · [Floppy controller](../../firmware/lib/emulation/simh/floppy.c).

- **2018-01-15** — Added disk emulation and the boot command. [`1d7fe35`](https://github.com/jblang/z80ctrl/commit/1d7fe356954c9d6161cb91b0932360fc709d1a2e) [`1d6990f`](https://github.com/jblang/z80ctrl/commit/1d6990f777e74f268ac12502a0130ffc626181d1)
- **2018-01-16 and 2018-01-18** — Added boot support for AltairZ80 images and their bootstrap. [`645ebbf`](https://github.com/jblang/z80ctrl/commit/645ebbf6791b5d5754e16fe6733908dd5e836743) [`3f9c6cc`](https://github.com/jblang/z80ctrl/commit/3f9c6ccf8592bb39de69b2408732188155cec59a)
- **2026-12-11 and 2026-12-12** — Moved `SIMHBOOT.BIN` onto the card and simplified the AltairZ80 image loader and 88-DISK reads. [`2eeb9f1`](https://github.com/jblang/z80ctrl/commit/2eeb9f14e87a3726a6265461dfaacbf8f756823d) [`dbde734`](https://github.com/jblang/z80ctrl/commit/dbde734363c67aa79acba4788285fb41fdbcaeb1)

## Roundup — What's new at the monitor?

Use the format of [New Features](../blog/2019-12-22-new-features.md).
Record one session running a program that reverses a line of text.
Give each improvement a few lines and the command that shows it.
Use the HEX and serial demos below as parts of this one article.

1. Inspect the card with `type` or `cat`. Stop a long listing with
   **Ctrl+C**. Show how `cat.prg` runs the Z80 example instead.
2. List mounted images with `mount` and show how a letter, filename and
   access mode help identify a scratch disk before unmounting it.
3. Paste the program as Intel HEX, check the target bytes with `dump`
   and select the program's bank on the companion board.
4. Set `watch halt on` to report when the program finishes. Show how
   `break key` replaces `haltkey` in old startup scripts and point out
   the default **Ctrl+]** shortcut for stopping a running program.
5. Move the emulated serial port, attach the input and output files,
   run the program and read the reversed line back at the monitor.

[File commands](../reference/monitor-commands.md#files-directories-and-scripts) · [Disk commands](../reference/monitor-commands.md#disk-images-and-directory-exports) · [Debugging and script migration](../reference/monitor-commands.md#execution-and-debugging).

- **2026-12-11** — Added mounted image listings and drive letters. [`77a77b3`](https://github.com/jblang/z80ctrl/commit/77a77b3e46f6aa97daab301a83393e9b0193ad27)
- **2026-12-12** — Restricted halt-key detection to the console and moved the key and signal controls under `break` and `watch`. [`58cb5ec`](https://github.com/jblang/z80ctrl/commit/58cb5ec2bb800572f09e4aeea3ac552959675d08) [`66737c1`](https://github.com/jblang/z80ctrl/commit/66737c1d14c6c552fc43459ad07ff624e01a8a1a)
- **2026-12-13** — Added `type`, `cat` and interruptible listings. [`81e273f`](https://github.com/jblang/z80ctrl/commit/81e273f8f6884c455d0bd861973bcd02698b0739)

### Pasting Intel HEX into banked memory

The [2018 paging article](../blog/2018-06-28-transparent-paging.md)
left extended HEX loading on the wish list. Show a type 04 record,
the program above 64 KiB and EOF restoring the saved base. Read back
the code at its physical address. Explain why a record can contain
up to 34 data bytes at the prompt and up to 255 when read from a file.
[Current Intel HEX behavior](../reference/monitor-commands.md#intel-hex-records).

- **2018-01-13** — Added disk loading. [`e0328f6`](https://github.com/jblang/z80ctrl/commit/e0328f605892fd9e534dcc794811348195dcd531)
- **2018-05-21** — Moved HEX input and output onto stdio streams. Authored on 2018-05-20. [`b97a0a8`](https://github.com/jblang/z80ctrl/commit/b97a0a8829381d30fac8d451b74378904271e4db)
- **2026-12-13** — Added extended segment and linear addresses, prompt record handling and the checks that prevent a rejected address from redirecting later writes. [`299ecfd`](https://github.com/jblang/z80ctrl/commit/299ecfdcb587ae829317a9fda24ce4e3b8e952dd)

### Moving an emulated serial port without moving the console

Give a short Z80 program a line of text through a relocated ACIA2 at
`20h–21h`. Have it print the line backwards through ACIA3 to a file.
Show the port map and detach the output before reading the file at
the monitor. ACIA0 remains the console throughout. The host suite's
[`acia-files` test](../../firmware/test/integration/guests.py)
is a starting point for the routing.
[Earlier dual-UART post](../blog/2018-05-22-new-and-improved.md) · [Peripheral survey](../reference/monitor-commands.md#peripheral-survey) · [ACIA wire reference](../reference/dma-and-byte-io.md#acia-serial-ports).

- **2019-07-30 and 2020-06-12** — Added file attachments and later run-time I/O port assignment. [`a28bfe6`](https://github.com/jblang/z80ctrl/commit/a28bfe6c56ffe4e0b5e1cd09935a31ac661ff7f3) [`a812c27`](https://github.com/jblang/z80ctrl/commit/a812c27e25019d9a8acd78d3429d5d962bdc0712)
- **2026-12-07** — Added the programmable byte-channel design, authored 2026-12-06. [`37a3d82`](https://github.com/jblang/z80ctrl/commit/37a3d825a9f699050d90fb97ba13963cd91353dc)
- **2026-12-12** — Replaced that design with four ACIAs and tested relocatable port groups, routing and RomWBW discovery. [`bcfd173`](https://github.com/jblang/z80ctrl/commit/bcfd173b658862c72f0403c0a7362ca750d18d4d) [`ff37bc2`](https://github.com/jblang/z80ctrl/commit/ff37bc25bf0afb76b5bc8d755ace6f4a3b87dd73)

## Shorter articles

### Launching a ColecoVision cartridge from the monitor

The earlier Rev 6 and anniversary posts showed the game hardware. This
post can show the `coleco` monitor command added in 2023, using a homebrew
cartridge on a board with the video, sound and controller hardware fitted.
Show where the command loads the BIOS and cartridge in RAM, then capture
the launch and the return to the monitor. This is a new workflow for
hardware readers already saw in the archive.
[Rev 6 announcement](../blog/2020-10-03-z80ctrl-rev-6-and-cpuramrtc-board.md) · [Loader command](../reference/monitor-commands.md#execution-and-debugging).

- **2023-07-22** — Added `coleco` on `master`. The command sets the clock divisor and stop condition for the cartridge and restores the monitor settings on return. [Commit `604193a`](https://github.com/jblang/z80ctrl/commit/604193aa8863bb2b35ec638a63691be24419f2e2).
- **2023-07-22** — Related Rev 5 and Rev 6 halt behavior fix, authored 2023-07-15. [Commit `22e8a80`](https://github.com/jblang/z80ctrl/commit/22e8a80828bb7864a53c7c7d8d904f5c5ce8ab9e).

### A fortune cookie program for the native DMA interface

Start from [CAT.PRG](../../guest/cat.asm). Write a `FORTUNE.PRG`
that checks the interface revision and takes a file of fixed-width
fortunes as its argument. Use the file size to count complete entries,
choose one using the timer, seek straight to it and print just that
entry. Reject an empty file and close the handle. Show the mailbox
before and after the read. Readers can supply their own file of jokes.
[Earlier DMA article](../blog/2019-12-22-new-features.md#fatfs-dma-interface) · [Native examples](../guides/native-programming.md#try-the-examples) · [File calls](../reference/guest-assembly.md#native-sd-files) · [Mailbox relocation](../reference/dma-and-byte-io.md#move-the-mailbox-0x1a).

- **2019-08-01 and 2019-12-22** — Added general FatFs DMA and monitor launch for native programs. [`48b784a`](https://github.com/jblang/z80ctrl/commit/48b784a5b7f62ebfba53ba01dcc552e89370a962) [`4451aaa`](https://github.com/jblang/z80ctrl/commit/4451aaaabf5a29fa2a7615b1dddad272c95316fb)
- **2026-12-07** — Moved native FAT to port `07h` with firmware-owned handles, authored 2026-12-06, and added the guest library and examples. [`0272a79`](https://github.com/jblang/z80ctrl/commit/0272a7945b58139234e975ceee3b7a08bb865621) [`06dc9d2`](https://github.com/jblang/z80ctrl/commit/06dc9d22488bd233c5fc495c2d4a80b027a60e79)
- **2026-12-11 and 2026-12-12** — Established the fixed mailbox, then added explicit relocation with discovery and reset behavior. [`c856134`](https://github.com/jblang/z80ctrl/commit/c85613464de575eaa5f49e24ad3b0eb4752d1b76) [`67a8227`](https://github.com/jblang/z80ctrl/commit/67a8227b1c185646168bfde072101611690ccf38)

### Revisiting the MSX-BASIC graphical clock

Bring back the [2019 clock](../blog/2019-01-02-msx-basic-on-rc2014.md)
and the [2020 source for both RTCs](https://github.com/jblang/z80ctrl/blob/466d6baf21e84658cd577b9ff4ae17ce1cf89e82/examples/graphclk.bas).
Keep the drawing routines. Replace the chip selection, register lists
and BCD conversion with one set of binary reads on ports 5 and 6.
Pause between reading seconds and minutes across a minute rollover
to show how a snapshot keeps the hands together.

Try the same BASIC listing with each clock's matching firmware.
Use a TMS9918A, MSX-BASIC and a J4 setting that covers both the RTC
and emulated MSX keyboard. Include a short console-only MBASIC version
for anyone without the video board.
[BASIC clock](../reference/dma-and-byte-io.md#read-the-clock-in-mbasic) · [RTC selectors](../reference/dma-and-byte-io.md#rtc-port-access) · [J4 settings](../reference/classic-jumpers.md#j4-io-wait-address).

- **2019-01-01 and 2019-01-03** — Added MSX keyboard support and then tick marks on the clock face. [`f9d8e7a`](https://github.com/jblang/z80ctrl/commit/f9d8e7a37e192c53b08b8d8cfbf789daf95f1697) [`aa36ebd`](https://github.com/jblang/z80ctrl/commit/aa36ebdfa2bcde9ec009e3765a54144b7d2f00b9)
- **2020-11-26** — Adapted the RTC and graphical clock programs for the DS1306 and DS1302. [`45d1bc6`](https://github.com/jblang/z80ctrl/commit/45d1bc6fdd7e1e4119afcd7a0af1088aaf52f2e9) [`466d6ba`](https://github.com/jblang/z80ctrl/commit/466d6baf21e84658cd577b9ff4ae17ce1cf89e82)
- **2026-12-12** — Added binary clock fields and latched the calendar on a seconds read. [`f1463b5`](https://github.com/jblang/z80ctrl/commit/f1463b5dca348ce7d1023a26aa891014cd76fcd1) [`828a0df`](https://github.com/jblang/z80ctrl/commit/828a0dff4ac102f12bf12418f658b66f0c7c3d2b)

## Other mainline milestones for background

- **2022-04-05** — Merged Michael Kamprath's Adafruit SD breakout fix, which he committed on 2022-03-05. Cite it if discussing the choice of SD breakout on Classic boards. [Assembly notes](../hardware/classic-assembly-rev6.md#5-fit-the-sd-breakout-at-j7) · [Fix `8cbcc3a`](https://github.com/jblang/z80ctrl/commit/8cbcc3a22f23b92ace165538df34a6897cbea711) · [Merge `01b63f6`](https://github.com/jblang/z80ctrl/commit/01b63f6076e0f4c2c4345cc1b833ebf750e8e6c0).
- **2022-10-22** — Migrated the hardware projects to KiCad 6. [Commit `1b008da`](https://github.com/jblang/z80ctrl/commit/1b008da8e3c61fc4c0cf499c55e4aa6316396d8d).
- **2023-11-28 and 2023-12-02** — Upgraded FatFs and moved local adaptations into its wrapper, then reorganized the firmware and split up the monitor source. These are useful starting points for the later ZSDOS and host-testing work. [FatFs `d693761`](https://github.com/jblang/z80ctrl/commit/d693761b1e7465e04c8ac29b955cbd2c149323e3) · [Reorganization `d10545a`](https://github.com/jblang/z80ctrl/commit/d10545a7b2ab0d7b448652beccc194a24421ee28).

## Topics to revisit when there's new evidence

The archive already covers the Classic Rev 6 and CPU/RAM/RTC design,
MSX-BASIC keyboard emulation, the LCD examples, flash programming and
ordinary transparent paging. Keep those as background for new projects.
Revisit the [SIMH pseudo-device] and [front panel] when each has a
working demo.

[chips Z80 emulator]: https://github.com/floooh/chips/blob/7ef8776f637a6424ac615da64de6b968b06de791/chips/z80.h
[interactive host monitor]: ../developer/host-integration.md#start-the-monitor
[scripted boot]: ../developer/host-integration.md#replay-a-boot
[package check]: ../developer/host-integration.md#test-a-package-before-copying-it-to-a-card
[SIMH pseudo-device]: ../developer/plans/complete/firmware/simh-pseudo-device.md
[front panel]: ../developer/plans/hardware-designs/front-panel-proposal.md
