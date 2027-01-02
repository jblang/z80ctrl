/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2023 J.B. Langston
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

/**
 * @file
 * @ingroup monitor
 * @brief Monitor entry points, command handlers, and shared limits.
 *
 * Handlers share a calling convention. The dispatcher supplies argc with
 * the command name included and a NULL-terminated argv pointing into the
 * mutable command line. For direct calls, supply the arguments documented
 * for the handler. The command table normally checks their count.
 */

#ifndef CLI_H
/** @brief Include guard for shared monitor declarations. */
#define CLI_H
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>

#include "emulation_config.h"

/** @brief Separators used to tokenize a monitor command line. */
#define WHITESPACE " \t\r\n"
/** @brief Capacity of a monitor line or path buffer, including the terminating NUL. */
#define MAXBUF 256
/** @brief Slots in the dispatch vector, including its terminating NULL. */
#define MAXARGS 128
/** @brief Maximum-arity nibble that leaves the command subject only to the dispatch vector limit. */
#define CLI_ANY 0x0f
/** @brief Startup script path resolved from the current directory. */
#define AUTOEXEC "autoexec.z8c"

/* benchmark.c */
/** @brief Time bus and file operations, debugger execution or guest requests.
 * @param argc Argument count including the command name.
 * @param argv Command name optionally followed by micro, debug, records, bdos, floppy or report.
 */
void cli_bench(int argc, char* argv[]);

/* cli.c */
/** @brief Dispatch one mutable line from a console or script.
 * @param[in,out] buf NUL-terminated command text or Intel HEX record.
 * Records are decoded in place. Tokenization replaces separators
 * with NULs. Built-in dispatch also writes the canonical name into the first token.
 *
 * Handlers borrow argv and its strings until they return. See
 * @ref firmware/src/cli.c for lookup order and argument-count checks.
 */
void cli_dispatch(char* buf);
/** @brief Read one bounded monitor line from a stream.
 * @param[in] stream Console or batch input stream.
 * @param[out] buf Storage for the line and its NUL terminator.
 * @param[in] capacity Size of buf in bytes.
 * @retval 1 A line is ready. A line ending read into buf remains there.
 * @retval 0 End of input, read error, or capacity below two bytes.
 * @retval -1 An overlong line was drained and a diagnostic was printed.
 */
int cli_readline(FILE* stream, char* buf, size_t capacity);
/** @brief Print the firmware banner and license notices, or list enabled features.
 * @param argc Argument count including the command name.
 * @param argv Command name, optionally followed by "features".
 */
void cli_about(int argc, char *argv[]);
/** @brief List built-ins whose table rows have help text.
 * @param argc Argument count including the command name.
 * @param argv Command name only.
 */
void cli_help(int argc, char *argv[]);
#if FEAT_SEARCH_PATH
/** @brief Display or replace the monitor program and script search path.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by an optional semicolon-delimited list
 *     of absolute FAT directories. A single semicolon clears the path.
 */
void cli_path(int argc, char* argv[]);
#endif
#ifndef __AVR__
/** @brief Close the disk image and exit the host monitor.
 * @param argc Argument count including the command name.
 * @param argv Command name only.
 */
void cli_quit(int argc, char* argv[]);
#endif
/** @brief Run the startup script and enter the interactive monitor loop. */
void cli_start(void);

/* coleco.c */
/** @brief Load the ColecoVision BIOS at 0000h and the game ROM at 8000h.
 *
 * Run from reset with the Coleco clock and halt settings, then restore the
 * monitor settings.
 * @param argc Argument count including the command name.
 * @param argv Command name, game ROM path, and optional BIOS path (defaults to
 *     coleco.rom).
 */
void cli_coleco(int argc, char* argv[]);

/* cpm.c */
#if FEAT_SIMH_FLOPPY
/** @brief Mount 1–8 floppy images starting at unit 0 (A–H) and boot unit 0.
 *
 * When `FEAT_SIMH_HDSK` is enabled, a successful bootload refreshes
 * `/SIMH/I.DSK` through `L.DSK` on unmounted `I:`–`L:` slots (preserving manual
 * mounts and releasing automatic RomWBW mounts). A failed mount or bootstrap
 * load leaves execution in the monitor.
 * @param argc Argument count including the command name (2–9).
 * @param argv Command name followed by 1–8 image paths to mount on units 0–7.
 */
void cli_boot(int argc, char* argv[]);
#endif
#if FEAT_HARD_DISK
/** @brief Load a RomWBW ROM image at address zero and start the Z80.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by an optional image path (defaults to
 *     /romwbw/romwbw.rom).
 */
void cli_romwbw(int argc, char* argv[]);
#endif

/** @brief List or change ACIA attachments. Files require a single direction.
 * @param argc Argument count including the command name.
 * @param argv Command name, optionally followed by unit 0–3, r/w/rw and
 *     uart0, uart1, none or a FAT filename.
 */
void cli_attach(int argc, char* argv[]);
#if FEAT_DISK_IMAGES
/** @brief List mounted images or mount an image for the emulated floppy controller.
 * @param argc Argument count including the command name.
 * @param argv Command name alone, or followed by a drive (A–H or 0–7) and image path.
 */
void cli_mount(int argc, char* argv[]);
/** @brief Unmount an image from the emulated floppy controller.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by a drive (A–H or 0–7).
 */
void cli_unmount(int argc, char* argv[]);
#endif
#if FEAT_BDOS_FAT
#endif
#if FEAT_DEBUG_BDOS
/** @brief Report the BDOS trace setting and optionally change it.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by optional on or off.
 */
void cli_bdosdbg(int argc, char* argv[]);
#endif
#if FEAT_CPM_FAT
/** @brief List shared directories or export a FAT directory to one drive.
 *
 * With just a drive, export the current directory. With just a directory, use
 * drive A.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by an optional drive or directory, or a
 *     drive and directory with an optional ro flag.
 */
void cli_share(int argc, char* argv[]);
/** @brief Remove one or all directory exports.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by a drive (A–H or 0–7) or all.
 */
void cli_unshare(int argc, char* argv[]);
#endif
/** @brief Flush dirty disk images, CP/M caches, native FAT handles, ACIA outputs, and SD media.
 * @param argc Argument count including the command name.
 * @param argv Command name only.
 */
void cli_sync(int argc, char* argv[]);
/** @brief Probe the SD card before a command and drop stale state if removed or uninitialized. */
void cli_check_media_before(void);
/** @brief Reconcile stale-media state after a command and report recovery once remounted. */
void cli_check_media_after(void);
/** @brief Load a resolved COM program and the standalone ZSDOS runtime.
 * @param argc Argument count including the requested program name.
 * @param argv Program name and arguments borrowed for the duration of the call.
 * @param filename Resolved path to the COM file.
 * @param size Length of the COM file in bytes.
 */
void cli_runcom(int argc, char* argv[], const char* filename, uint32_t size);

/* file.c */
/** @brief Print the current FAT directory using backslashes as separators.
 * @param argc Argument count including the command name.
 * @param argv Command name only.
 */
void cli_pwd(int argc, char* argv[]);
/** @brief Change the current FAT directory, or display it when given no path.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by an optional directory path.
 */
void cli_chdir(int argc, char* argv[]);
/** @brief Create each requested FAT directory and print individual failures.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by one or more directory paths.
 */
void cli_mkdir(int argc, char* argv[]);
/** @brief Print FAT directory entries in detailed (dir) or wide (ls) format.
 *
 * Defaults to the current directory. Supports `/w`, `/a`, `/p`, and `/o...` on
 * `dir`, and `-l`, `-a`, `-m`, `-S`, `-t`, `-r`, `-U` on `ls`. Sorting requires
 * FEAT_DIR_SORT.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by optional switches and an optional path
 *     or filename pattern.
 */
void cli_dir(int argc, char* argv[]);
/** @brief Display FAT files on stdout, treating CR, LF and CRLF as newlines.
 *
 * Supports `/p` on `type`, `-m` on `cat`, and always pages for `more`.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by optional paging flag and one or more
 *     file paths.
 */
void cli_type(int argc, char* argv[]);
/** @brief Copy FAT files, expanding wildcards in the source arguments.
 *
 * Use a directory destination for multiple matches.
 * @param argc Argument count including the command name.
 * @param argv Command name, one or more source paths or patterns, and the
 *     destination path.
 */
void cli_copy(int argc, char* argv[]);
/** @brief Rename or move FAT files, expanding wildcards in the source arguments.
 *
 * Use a directory destination for multiple matches.
 * @param argc Argument count including the command name.
 * @param argv Command name, one or more source paths or patterns, and the
 *     destination path.
 */
void cli_ren(int argc, char* argv[]);
/** @brief Delete matching FAT files or directories, reporting failures to the console.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by one or more paths or patterns.
 */
void cli_del(int argc, char* argv[]);
#if FEAT_RECURSIVE
/** @brief Recursively delete directory trees after optional confirmation.
 * @param argc Argument count including the command name.
 * @param argv Command name, optional `/y` (with `FEAT_FORCE_DELETE`), and target paths.
 */
void cli_deltree(int argc, char* argv[]);
#endif
#if FEAT_VOL_LABEL
/** @brief Display the current FAT volume label and serial number.
 * @param argc Argument count including the command name.
 * @param argv Command name only.
 */
void cli_vol(int argc, char* argv[]);
/** @brief Display, set, or clear (`-`) the current FAT volume label.
 * @param argc Argument count including the command name.
 * @param argv Command name optionally followed by a label or `-`.
 */
void cli_label(int argc, char* argv[]);
#endif
/** @brief View or modify FAT file attributes (`+|-r|h|s|a`).
 * @param argc Argument count including the command name.
 * @param argv Command name followed by optional attribute changes and paths or patterns.
 */
void cli_attrib(int argc, char* argv[]);
/** @brief Hidden stub directing users to `attrib`.
 * @param argc Argument count including the command name.
 * @param argv Command arguments (ignored).
 */
void cli_chmod(int argc, char* argv[]);
/** @brief Create empty files or update timestamps to get_fattime().
 * @param argc Argument count including the command name.
 * @param argv Command name followed by one or more file paths.
 */
void cli_touch(int argc, char* argv[]);
/** @brief Display FAT volume capacity, used space, and free space in KiB.
 * @param argc Argument count including the command name.
 * @param argv Command name only.
 */
void cli_df(int argc, char* argv[]);
/** @brief Load Intel HEX records into Z80 memory and print the byte count and address range.
 *
 * Read from the console when the path is omitted. A blank console line cancels
 * loading. Restore the incoming memory base on return.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by an optional input path.
 */
void cli_loadhex(int argc, char* argv[]);
/** @brief Write an inclusive Z80 address range as Intel HEX records.
 *
 * Write to the console when the path is omitted. An output path is created or
 * truncated.
 * @param argc Argument count including the command name.
 * @param argv Command name, 16-bit hexadecimal start and end, and an optional
 *     output path.
 */
void cli_savehex(int argc, char* argv[]);
/** @brief Load a raw file into banked Z80 memory.
 *
 * An omitted or zero length reads through EOF, up to the loader's 1 MiB limit.
 * @param argc Argument count including the command name.
 * @param argv Command name, hexadecimal destination address, filename, and
 *     optional hexadecimal file offset and length.
 */
void cli_loadbin(int argc, char* argv[]);
/** @brief Program the optional SST flash from a raw file.
 *
 * Available with FEAT_SST_FLASH. Erase the target sectors as needed before
 * programming.
 * @param argc Argument count including the command name.
 * @param argv Command name, hexadecimal flash address, filename, and optional
 *     hexadecimal file offset and length.
 */
void cli_flash(int argc, char* argv[]);
/** @brief Load a raw file into TMS9918A video RAM.
 *
 * Available with FEAT_TMS9918.
 * @param argc Argument count including the command name.
 * @param argv Command name, hexadecimal video RAM address, filename, and
 *     optional hexadecimal file offset and length.
 */
void cli_tmslbin(int argc, char* argv[]);
/** @brief Save an inclusive range of banked Z80 memory to a raw FAT file.
 *
 * The output file is created or truncated.
 * @param argc Argument count including the command name.
 * @param argv Command name, hexadecimal start and end, and the output path.
 */
void cli_savebin(int argc, char* argv[]);
/** @brief Receive a ZMODEM batch initiated by the sender's rz command.
 * @param argc Argument count including the command name.
 * @param argv Command name only.
 */
void cli_rz(int argc, char* argv[]);
/** @brief Send a ZMODEM batch from the SD card to the host.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by one or more FAT paths.
 */
void cli_sz(int argc, char* argv[]);
/** @brief Receive files on the console serial port using XMODEM or YMODEM.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by optional local output filenames.
 */
void cli_rx(int argc, char* argv[]);
/** @brief Send a FAT file on the console serial port using XMODEM.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by the input path.
 */
void cli_sx(int argc, char* argv[]);
/** @brief Read and dispatch lines from a FAT batch script (`.Z8C`, `.SUB`, or `.BAT`).
 *
 * Overlong lines are discarded and processing resumes on the following line.
 * Positional arguments `$0`-`$9` and `%0`-`%9` expand from `argv` (with `$0`/`%0`
 * falling back to `filename`). The file remains open until the script ends and
 * nested dispatch has returned.
 * @param filename Script path. An absent @ref AUTOEXEC is silently skipped.
 * @param argc Number of positional entries in `argv` (0 for @ref AUTOEXEC).
 * @param argv Borrowed argument vector (`argv[0]` is the invoked script name), or NULL.
 */
void cli_exec(const char* filename, int argc, char* argv[]);
/** @brief Print arguments verbatim; `pause` waits for a keypress before the final newline.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by optional text tokens.
 */
void cli_echo(int argc, char* argv[]);
/** @brief Query or set the default script command echo state (`off` initially).
 * @param argc Argument count including the command name.
 * @param argv Command name optionally followed by `on` or `off`.
 */
void cli_defecho(int argc, char* argv[]);
/** @brief Ignore a comment line.
 * @param argc Argument count including the command name.
 * @param argv Ignored comment tokens.
 */
void cli_rem(int argc, char* argv[]);
#if FEAT_SCRIPT_FLOW
/** @brief Resolve and run a monitor script with optional positional arguments.
 * @param argc Argument count including the command name.
 * @param argv Command name, script path or name, and optional script arguments.
 */
void cli_do(int argc, char* argv[]);
#endif

/* io.c */
/** @brief Report detected memory, configured software peripherals, and probed hardware ports.
 * @param argc Argument count including the command name.
 * @param argv Command name only.
 */
void cli_survey(int argc, char* argv[]);
/** @brief Write successive bytes to a single Z80 I/O port.
 *
 * Bytes already written remain in effect if a later argument fails to parse.
 * @param argc Argument count including the command name.
 * @param argv Command name, hexadecimal port, and one or more hexadecimal
 *     bytes.
 */
void cli_out(int argc, char* argv[]);
/** @brief Read a byte from a Z80 I/O port and print it in hexadecimal.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by a hexadecimal port.
 */
void cli_in(int argc, char* argv[]);
/** @brief Print the saved TMS9918A registers and status.
 *
 * Available with FEAT_TMS9918.
 * @param argc Argument count including the command name.
 * @param argv Command name only.
 */
void cli_tmsreg(int argc, char* argv[]);

/* hardware.c */
/** @brief Flush pending UART traffic and configure one physical AVR UART.
 * @param argc Argument count including the command name.
 * @param argv Command name, decimal UART number (0 or 1), and decimal baud
 *     rate.
 */
void cli_baud(int argc, char* argv[]);
/** @brief Read the RTC or set all seven date and time fields.
 *
 * Available with FEAT_RTC. Supply all seven fields to set the clock.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by optional decimal year, month, day,
 *     weekday, hour, minute and second.
 */
void cli_date(int argc, char* argv[]);
/** @brief Read one IOX GPIO function and print the resulting byte.
 * @param argc Argument count including the command name.
 * @param argv Command name and hexadecimal GPIO selector.
 */
void cli_ioxread(int argc, char* argv[]);
/** @brief Write one IOX GPIO function.
 * @param argc Argument count including the command name.
 * @param argv Command name, hexadecimal GPIO selector and byte value.
 */
void cli_ioxwrite(int argc, char* argv[]);

/* memory.c */
/** @brief Report or change the base address used by banked memory commands.
 *
 * Available with FEAT_BANKING. Setting the base also selects the bank
 * restored by an Intel HEX end-of-file record at the prompt.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by an optional hexadecimal address aligned
 *     to 64 KiB.
 */
void cli_base(int argc, char* argv[]);
/** @brief Print a hex and ASCII dump of banked Z80 memory.
 *
 * An omitted start continues from the shared dump cursor. The terminal
 * geometry controls the default length and row width.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by optional hexadecimal start and end
 *     addresses.
 */
void cli_dump(int argc, char* argv[]);
/** @brief Print a hex and ASCII dump of TMS9918A video RAM.
 *
 * Available with FEAT_TMS9918. Uses the same cursor and formatting as dump.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by optional hexadecimal start and end
 *     addresses.
 */
void cli_tmsdump(int argc, char* argv[]);
/** @brief Fill an inclusive banked Z80 memory range with a byte or repeated ramp.
 * @param argc Argument count including the command name.
 * @param argv Command name, hexadecimal start and end, and a hexadecimal byte,
 *     asc, or desc.
 */
void cli_fill(int argc, char* argv[]);
/** @brief Fill an inclusive TMS9918A video RAM range with a byte or repeated ramp.
 *
 * Available with FEAT_TMS9918.
 * @param argc Argument count including the command name.
 * @param argv Command name, hexadecimal start and end, and a hexadecimal byte,
 *     asc, or desc.
 */
void cli_tmsfill(int argc, char* argv[]);
/** @brief Write a sequence of bytes to banked RAM or open the interactive memory editor.
 *
 * The supplied byte list is validated before any writes. In the editor, a
 * blank line advances without writing.
 * @param argc Argument count including the command name.
 * @param argv Command name, hexadecimal start, and optional hexadecimal
 *     replacement bytes.
 */
void cli_poke(int argc, char* argv[]);
/** @brief Erase the selected SST flash sector or the entire chip.
 *
 * Available with FEAT_SST_FLASH. Addresses above 7FFFFh also select chip erase.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by a hexadecimal address or all.
 */
void cli_erase(int argc, char* argv[]);

/* term.c */
/** @brief Print the terminal geometry and update dimensions that pass validation.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by optional decimal width (at least 40)
 *     and height (at least 24).
 */
void cli_screen(int argc, char* argv[]);
/** @brief Reset terminal attributes, home the cursor, and clear the screen.
 * @param argc Argument count including the command name.
 * @param argv Command name only.
 */
void cli_cls(int argc, char* argv[]);
/** @brief Write an ESC byte followed by each argument's text to the terminal.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by one or more escape sequence suffixes.
 */
void cli_esc(int argc, char* argv[]);
/** @brief Write each hexadecimal byte directly to the terminal.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by one or more hexadecimal bytes.
 */
void cli_ascii(int argc, char* argv[]);

/** @brief Configured terminal width in columns, used by listings and dumps. */
extern uint8_t screenwidth;
/** @brief Configured terminal height in rows, used by memory dumps. */
extern uint8_t screenheight;

/* z80.c */
/** @brief Disassemble Z80 instructions from memory.
 *
 * The default end is 15 bytes past the start.
 * @param argc Argument count including the command name.
 * @param argv Command name, hexadecimal 16-bit start, and optional hexadecimal
 *     16-bit end.
 */
void cli_disasm(int argc, char* argv[]);
/** @brief Report the current Z80 clock and optionally change its divisor.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by an optional decimal divisor from 2
 *     through 255.
 */
void cli_clkdiv(int argc, char* argv[]);
/** @brief Reset the Z80 and optionally install a jump from the reset vector.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by an optional hexadecimal destination
 *     (defaults to zero).
 */
void cli_reset(int argc, char* argv[]);
/** @brief Start free-running guest execution and return when the guest stops.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by an optional hexadecimal reset
 *     destination.
 */
void cli_run(int argc, char* argv[]);
/** @brief Run with debugger breakpoint and watch handling.
 *
 * Uses a debugger count of one, so the first matching breakpoint can stop
 * execution.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by an optional hexadecimal reset
 *     destination.
 */
void cli_debug(int argc, char* argv[]);
/** @brief Advance the Z80 with the debugger using the requested breakpoint count.
 * @param argc Argument count including the command name.
 * @param argv Command name followed by an optional decimal count (defaults to
 *     one).
 */
void cli_step(int argc, char* argv[]);
/** @brief Sample and print the address, data, and control signals on the Z80 bus.
 * @param argc Argument count including the command name.
 * @param argv Command name only.
 */
void cli_bus(int argc, char* argv[]);
/** @brief Configure debugger breakpoints and the signals that stop guest execution.
 * @param argc Argument count including the command name.
 * @param argv Command name alone for status, an event type with optional
 *     hexadecimal bounds, or off to clear address breakpoints. Query halt,
 *     reset, int or nmi by name and append on or off to change it.
 *     Use key with an optional control code (caret notation or hex 01-1F or 7F) or off
 *     to inspect or change the UART0 halt key.
 * @see get_haltmask()
 */
void cli_break(int argc, char* argv[]);
/** @brief Configure debugger traces and signal stop reporting.
 * @param argc Argument count including the command name.
 * @param argv Command name alone for status, an event type with optional
 *     hexadecimal bounds, or off to clear all. Query halt, reset, int
 *     or nmi by name and append on or off to change reporting.
 */
void cli_watch(int argc, char* argv[]);

/** @brief Startup banner in AVR program memory, optionally including the build version. */
extern const char z80ctrl_banner[];
/** @brief License and attribution text in AVR program memory. */
extern const char z80ctrl_copyright[];
#endif
