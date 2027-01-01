/**
 * @file
 * @ingroup monitor
 * @brief Command table rows for names, arguments, help, and handlers.
 *
 * Include with CMD(name, min_args, max_args, usage, help, handler)
 * defined for the desired table. The name is the case-insensitive lookup
 * key. min_args and max_args count operands, excluding the command name.
 * Use @ref CLI_ANY for a variable argument count. The usage text describes
 * the operands, help supplies the listing text, and handler names the
 * function called after validation. An empty help string hides the command
 * from the listing, including aliases that share a handler.
 */

CMD("about", 0, 1, "[features]", "z80ctrl copyrights, licenses, or enabled features", cli_about)
CMD("ascii", 1, CLI_ANY, "<char>", "", cli_ascii)
CMD("attrib", 0, CLI_ANY, "[+|-r|h|s|a ...] [path ...]", "view or change file attributes", cli_attrib)
CMD("survey", 0, 0, "", "show board, memory, and I/O peripherals", cli_survey)
CMD("attach", 0, 3, "[unit r|w|rw uart0|uart1|none|file]", "route ACIA input and output", cli_attach)
#if FEAT_BANKING
CMD("base", 0, 1, CLI_U_ADDR, "set the base memory address", cli_base)
#endif
CMD("baud", 2, 2, "<uart> <baud>", "configure UART baud rate", cli_baud)
#if FEAT_DEBUG_BDOS
CMD("bdosdbg", 0, 1, "[on|off]", "", cli_bdosdbg)
#endif
#if FEAT_BENCHMARK
CMD("bench", 0, 1, "[micro|debug|records|bdos|floppy|report]", "", cli_bench)
#endif
#if FEAT_SIMH_FLOPPY
CMD("boot", 0, 1, CLI_U_FILENAME_OPT, "boot from specified disk image", cli_boot)
#endif
CMD("bus", 0, 0, "", "display low-level bus status", cli_bus)
CMD("break", 0, 3, "[type [from] [to] | (halt|reset|int|nmi) [on|off] | key [value] | off]", "configure breakpoints, stop signals and the halt key", cli_break)
CMD("c", 0, 1, CLI_U_ADDR_OPT, "", cli_debug)
CMD("cat", 1, CLI_ANY, "[-m] <file> [file ...]", "", cli_type)
CMD("cd", 0, 1, CLI_U_PATH_OPT, "change or display directory", cli_chdir)
CMD("chdir", 0, 1, CLI_U_PATH_OPT, "", cli_chdir)
CMD("chmod", 0, CLI_ANY, "", "", cli_chmod)
CMD("clkdiv", 0, 1, "[divisor]", "set Z80 clock divider", cli_clkdiv)
CMD("cls", 0, 0, "", "clear screen", cli_cls)
CMD("coleco", 1, 2, "<rom> [bios]", "run a colecovision game", cli_coleco)
#if FEAT_BDOS_FAT
#endif
#if FEAT_RECURSIVE
CMD("copy", 2, CLI_ANY, "[/s] [/y] <from> <to>", "copy files or directories (alias cp)", cli_copy)
CMD("cp", 2, CLI_ANY, "[-r] [-f] <from> <to>", "", cli_copy)
#else
CMD("copy", 2, CLI_ANY, "[/y] <from> <to>", "copy a file (alias cp)", cli_copy)
CMD("cp", 2, CLI_ANY, "[-f] <from> <to>", "", cli_copy)
#endif
#if FEAT_RTC
CMD("date", 0, 7, "[yy mm dd wd hh mm ss]", "display or set the date on the rtc", cli_date)
#endif
CMD("debug", 0, 1, CLI_U_ADDR_OPT, "debug code at address (alias c)", cli_debug)
CMD("defecho", 0, 1, "[on|off]", "set default script command echo", cli_defecho)
CMD("del", 1, CLI_ANY, CLI_U_FILENAME, "erase a file (alias era, rm)", cli_del)
#if FEAT_RECURSIVE
#if FEAT_FORCE_DELETE
CMD("deltree", 1, CLI_ANY, "[/y] <path> [path ...]", "delete directory tree", cli_deltree)
#else
CMD("deltree", 1, CLI_ANY, CLI_U_PATH, "delete directory tree", cli_deltree)
#endif
#endif
CMD("df", 0, 0, "", "display volume capacity and free space", cli_df)
#if FEAT_DIR_SORT
CMD("dir", 0, CLI_ANY, "[/w] [/a] [/p] [/o[:][-]n|e|s|d|g] [path]", "shows directory listing in DOS format", cli_dir)
#else
CMD("dir", 0, CLI_ANY, "[/w] [/a] [/p] [path]", "shows directory listing in DOS format", cli_dir)
#endif
#if FEAT_DISASM
CMD("disasm", 1, 2, "<start> [end]", "disassembles memory location", cli_disasm)
#endif
#if FEAT_SCRIPT_FLOW
CMD("do", 1, CLI_ANY, "<script> [args...]", "run a script file", cli_do)
#endif
CMD("dump", 0, 2, CLI_U_ADDR_END, "dump memory in hex and ascii (alias d)", cli_dump)
CMD("d", 0, 2, CLI_U_ADDR_END, "", cli_dump)
CMD("echo", 0, CLI_ANY, "[text ...]", "print text to the console", cli_echo)
CMD("era", 1, CLI_ANY, CLI_U_FILENAME, "", cli_del)
#if FEAT_SST_FLASH
CMD("erase", 1, 1, "<addr|all>", "erase flash ROM", cli_erase)
#endif
CMD("esc", 1, CLI_ANY, "<codes>+", "", cli_esc)
CMD("fill", 3, 3, CLI_U_FILL, "fill memory with byte", cli_fill)
#if FEAT_SST_FLASH
CMD("flash", 2, 4, CLI_U_LOAD, "flash file to ROM", cli_flash)
#endif
CMD("help", 0, 1, "[command]", "list commands or show command usage", cli_help)
CMD("in", 1, 1, CLI_U_ADDR, "read a value from a port", cli_in)
CMD("ioxrd", 1, 1, "<selector>", "", cli_ioxread)
CMD("ioxwr", 2, 2, "<selector> <value>", "", cli_ioxwrite)
#if FEAT_VOL_LABEL
CMD("label", 0, 1, "[name|-]", "display, set, or clear volume label", cli_label)
#endif
CMD("loadbin", 2, 4, CLI_U_LOAD, "load binary file to memory", cli_loadbin)
#if FEAT_INTEL_HEX
CMD("loadhex", 0, 1, CLI_U_FILENAME_OPT, "load intel hex file to memory", cli_loadhex)
#endif
#if FEAT_DIR_SORT
CMD("ls", 0, CLI_ANY, "[-l] [-a] [-m] [-S|-t|-U] [-r] [path]", "shows directory listing in Unix format", cli_dir)
#else
CMD("ls", 0, CLI_ANY, "[-l] [-a] [-m] [path]", "shows directory listing in Unix format", cli_dir)
#endif
CMD("md", 1, CLI_ANY, CLI_U_PATH, "", cli_mkdir)
CMD("mkdir", 1, CLI_ANY, CLI_U_PATH, "create a subdirectory (alias md)", cli_mkdir)
#if FEAT_DISK_IMAGES
#if FEAT_SIMH_HDSK
CMD("mount", 0, 3, "[drive filename [128|512]]", "list or mount disk images", cli_mount)
#else
CMD("mount", 0, 2, "[drive filename]", "list or mount disk images", cli_mount)
#endif
#endif
CMD("more", 1, CLI_ANY, CLI_U_FILES, "display file one page at a time", cli_type)
CMD("move", 2, CLI_ANY, CLI_U_FROM_TO, "", cli_ren)
CMD("mv", 2, CLI_ANY, CLI_U_FROM_TO, "", cli_ren)
CMD("out", 2, CLI_ANY, "<addr> <value>+", "write a value to a port", cli_out)
#if FEAT_SEARCH_PATH
CMD("path", 0, 1, "[\\dir1;\\dir2;...]", "set or display the program and script search path", cli_path)
#endif
CMD("pause", 0, CLI_ANY, "[text ...]", "print text and wait for a keypress", cli_echo)
CMD("poke", 1, CLI_ANY, "<addr> [values]+", "poke values into memory", cli_poke)
CMD("pwd", 0, 0, "", "print current directory", cli_pwd)
#ifndef __AVR__
CMD("quit", 0, 0, "", "close the disk image and exit the host monitor", cli_quit)
#endif
CMD("rd", 1, CLI_ANY, CLI_U_PATH, "", cli_del)
CMD("rem", 0, CLI_ANY, "[comment]", "ignore a comment line", cli_rem)
CMD("ren", 2, CLI_ANY, CLI_U_FROM_TO, "rename/move a file or directory (alias mv)", cli_ren)
#if FEAT_RECURSIVE && FEAT_FORCE_DELETE
CMD("rm", 1, CLI_ANY, "[-rf] <path>", "", cli_del)
#elif FEAT_RECURSIVE
CMD("rm", 1, CLI_ANY, "[-r] <path>", "", cli_del)
#else
CMD("rm", 1, CLI_ANY, CLI_U_PATH, "", cli_del)
#endif
CMD("rmdir", 1, CLI_ANY, CLI_U_PATH, "", cli_del)
#if FEAT_HARD_DISK
CMD("romwbw", 0, 1, CLI_U_FILENAME_OPT, "load and run RomWBW ROM image", cli_romwbw)
#endif
CMD("run", 0, 1, CLI_U_ADDR_OPT, "execute code at address", cli_run)
CMD("reset", 0, 1, CLI_U_ADDR_OPT, "", cli_reset)
#if FEAT_XYMODEM
CMD("rx", 0, CLI_ANY, "[file ...]", "receive files via x/ymodem", cli_rx)
#endif
#if FEAT_ZMODEM
CMD("rz", 0, 0, "", "receive new files via zmodem", cli_rz)
#endif
CMD("savebin", 3, 3, "<from> <to> <file>", "save binary file from memory", cli_savebin)
#if FEAT_INTEL_HEX
CMD("savehex", 2, 3, "<from> <to> [file]", "save intel hex file from memory", cli_savehex)
#endif
CMD("screen", 0, 2, "[width] [height]", "set screen size", cli_screen)
CMD("s", 0, 1, CLI_U_COUNT, "", cli_step)
#if FEAT_CPM_FAT
CMD("share", 0, 3, "[drive] [directory] [ro]", "list or share FAT directories", cli_share)
#endif
CMD("step", 0, 1, CLI_U_COUNT, "run to the Nth breakpoint match (alias s)", cli_step)
CMD("sync", 0, 0, "", "flush cached writes to SD card", cli_sync)
#if FEAT_XYMODEM
CMD("sx", 1, 1, "<file>", "send file via xmodem", cli_sx)
#endif
#if FEAT_ZMODEM
CMD("sz", 1, CLI_ANY, CLI_U_FILES, "send files via zmodem", cli_sz)
#endif
#if FEAT_TMS9918
CMD("tmsreg", 0, 0, "", "report tms registers", cli_tmsreg)
CMD("tmsdump", 0, 2, "[from] [to]", "dump tms memory in hex and ascii", cli_tmsdump)
CMD("tmsfill", 3, 3, CLI_U_FILL, "fill tms memory with byte", cli_tmsfill)
CMD("tmslbin", 2, 4, CLI_U_LOAD, "load binary file to tms memory", cli_tmslbin)
#endif
CMD("touch", 1, CLI_ANY, CLI_U_FILES, "create file or update timestamp", cli_touch)
CMD("type", 1, CLI_ANY, "[/p] <file> [file ...]", "display file contents (alias cat, more)", cli_type)
#if FEAT_VOL_LABEL
CMD("vol", 0, 0, "", "display volume label and serial number", cli_vol)
#endif
#if FEAT_DISK_IMAGES
CMD("unmount", 1, 1, "<drive>", "unmount a disk image", cli_unmount)
#endif
#if FEAT_CPM_FAT
CMD("unshare", 1, 1, "<drive|all>", "stop sharing FAT directories", cli_unshare)
#endif
CMD("watch", 0, 3, "[type [from] [to] | (halt|reset|int|nmi) [on|off] | off]", "trace bus events or report signal stops", cli_watch)
