/**
 * @file
 * @ingroup guest
 * @brief Internal SIMH disk, serial and pseudo-device interfaces.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "emulation_config.h"

#if FEAT_DISK_IMAGES
#include "image.h"

/* Image slots and controller I/O. */
/** @brief Look up an image slot for mounting or mutable file I/O.
 * @param unit Zero-based drive number.
 * @return Slot including unmounted entries, or NULL for an invalid unit.
 */
simh_image_t* image_slot(uint8_t unit);
#if FEAT_SIMH_FLOPPY
/** @brief Test whether a mounted slot provides 137-byte sectors.
 * @param slot Slot returned by simh_image_get(), possibly NULL.
 * @return True for a mounted Altair or AltairZ80 floppy image.
 */
bool image_is_floppy(const simh_image_t* slot);

/** @brief Read up to 137 bytes from a raw sector.
 * @param unit Mounted raw-sector image.
 * @param track Zero-based track number.
 * @param sector Zero-based sector within the track.
 * @param[out] buf Destination for 137 bytes.
 * @param[out] br FatFs byte count on a read. A short read at EOF can return FR_OK.
 * @return FatFs seek or read result. At or beyond EOF, return FR_OK with
 * zero bytes without extending the image.
 */
FRESULT sector_read_floppy(uint8_t unit, uint8_t track, uint8_t sector, uint8_t* buf, UINT* br);
/** @brief Check write permission before accepting any bytes from the controller.
 * @param slot Mounted image.
 * @param track Zero-based track number.
 * @param sector Zero-based sector within the track.
 * @return True for writable media when the entire sector fits within the fixed image size.
 */
bool sector_can_write_floppy(const simh_image_t* slot, uint8_t track, uint8_t sector);
/** @brief Write one raw sector through the open FatFs image without extending EOF.
 * @param unit Mounted writable raw-sector image.
 * @param track Zero-based track number.
 * @param sector Zero-based sector within the track.
 * @param buf Source containing 137 bytes.
 * @param[out] bw FatFs byte count if a write is attempted.
 * @return FatFs result, including FR_DENIED for a short write, read-only
 * medium, or a sector past EOF.
 */
FRESULT sector_write_floppy(uint8_t unit, uint8_t track, uint8_t sector, const uint8_t* buf, UINT* bw);
#endif

#if FEAT_SIMH_HDSK
/** @brief Check whether the HDSK controller can use an image slot.
 * @param slot Slot returned by simh_image_get(), possibly NULL.
 * @return True for a mounted hard disk with 512-byte blocks.
 */
bool image_is_hdsk(const simh_image_t* slot);

/** @brief Read one full HDSK block.
 * @param unit Mounted HDSK slot.
 * @param lba Zero-based block number.
 * @param[out] buf Destination for 512 bytes.
 * @return True after reading all 512 bytes.
 */
bool sector_read_block(uint8_t unit, uint32_t lba, uint8_t* buf);
/** @brief Write one HDSK block and sync the medium.
 * @param unit Mounted HDSK slot.
 * @param lba Zero-based block number.
 * @param buf Source of 512 bytes.
 * @return True after a full write and successful sync.
 */
bool sector_write_block(uint8_t unit, uint32_t lba, const uint8_t* buf);
#endif
#endif

#if FEAT_SIMH_PSEUDO
/* Session clocks. */
/** @brief Read the RTC with the session offset for the selected clock.
 * @param cpm3 True for CP/M 3, false for ZSDOS.
 * @param[out] out Five CP/M 3 bytes or six ZSDOS bytes on success.
 * @return False for an unavailable RTC or a date outside the guest range.
 */
bool clock_get(bool cpm3, uint8_t* out);
/** @brief Adjust one guest clock without changing the board RTC.
 * @param cpm3 True for CP/M 3, false for ZSDOS.
 * @param in Five CP/M 3 bytes or six ZSDOS bytes.
 * @return True if the RTC and guest fields produced a valid offset.
 */
bool clock_set(bool cpm3, const uint8_t* in);
/** @brief Discard both clock offsets at the end of a session. */
void clock_reset(void);

/* ACIA1 file routing for the reader and punch. */
/** @brief Clear a pending ACIA1 master reset before a SIMH reader attach. */
void acia_clear_reader_reset(void);
/** @brief Update ACIA1 attachment flags when the tape reader changes state.
 * @param reader Current tape reader state, zero for ordinary serial input.
 */
void acia_refresh_reader(uint8_t reader);
/** @brief Check the current ACIA1 route before a tape command.
 * @param dir ACIA_INPUT or ACIA_OUTPUT.
 * @return The attachment mode for this direction.
 */
uint8_t acia_tape_mode(uint8_t dir);
/** @brief Open an ACIA1 file in place on a detached endpoint.
 * @param dir ACIA_INPUT to read or ACIA_OUTPUT to create or truncate.
 * @param filename File path on the SD card.
 * @return True if the file was attached.
 */
bool acia_open_tape(uint8_t dir, const char* filename);
/** @brief Close an ACIA1 file without changing a UART route.
 * @param dir ACIA_INPUT or ACIA_OUTPUT.
 * @return False if the file remains open after a close error.
 */
bool acia_close_tape(uint8_t dir);
/** @brief Seek the open ACIA1 input file to its beginning.
 * @return True on success.
 */
bool acia_rewind_tape(void);

/* Paper tape commands and register status. */
/** @brief Mark a reader attach pending before acquiring the guest bus. */
void tape_prepare_read(void);
/** @brief Attach a SIMH reader or punch without replacing a UART route.
 * @param dir ACIA_INPUT for a reader or ACIA_OUTPUT for a punch.
 * @param filename Existing input file or output file to create or truncate.
 * @return True if the attachment succeeded.
 */
bool tape_attach(uint8_t dir, const char* filename);
/** @brief Rewind the ACIA1 reader file. */
void tape_rewind(void);
/** @brief Close an ACIA1 file without altering UART routes.
 * @param dir ACIA_INPUT for a reader or ACIA_OUTPUT for a punch.
 * @return False if the file could not be closed.
 */
bool tape_detach(uint8_t dir);
/** @brief Close SIMH-owned files at session end, preserving failed handles. */
void tape_end(void);
/** @brief Clear SIMH ownership and pending read or write status for one direction.
 * @param dir ACIA_INPUT for the reader or ACIA_OUTPUT for the punch.
 */
void tape_clear(uint8_t dir);
/** @brief Test whether an attach is pending or the reader has reached EOF.
 * @return True when the input endpoint must not be read.
 */
bool tape_input_blocked(void);
/** @brief Mark a ready reader exhausted on its first empty or failed read.
 * @return True when the guest should receive the tape end marker.
 */
bool tape_mark_eof(void);
/** @brief Check whether the current punch has already reported an error.
 * @return True when further ACIA1 writes should be suppressed.
 */
bool tape_write_failed(void);
/** @brief Suppress further writes after an error on a SIMH-owned punch. */
void tape_mark_write_error(void);
/** @brief Override the normal ACIA1 input mode during a tape command.
 * @param[in,out] input Current route, replaced with the reader's ready state.
 * @return True when tape status takes precedence over the control register.
 */
bool tape_status(uint8_t* input);

/* File and tape commands. */
/** @brief Select the guest command tail used by FIND and tape commands.
 * @param address Address of the length byte in the current Z80 mapping.
 */
void files_set_tail(uint16_t address);
/** @brief Release the FIND cursor and restore the CP/M command tail address. */
void files_reset(void);
/** @brief Schedule a new FIND only if the current reply has finished. */
void files_find(void);
/** @brief Stream one FIND byte, advancing after each terminated filename.
 * @param[out] data Next byte, including the final zero after the last name.
 * @return True while more bytes belong to this reply.
 */
bool files_read(uint8_t* data);
/** @brief Attach the command-tail file to the ACIA1 reader or punch.
 * @param dir ACIA_INPUT for the reader or ACIA_OUTPUT for the punch.
 * @return True if the guest path was valid and the attachment succeeded.
 */
bool files_attach(uint8_t dir);

/* Elapsed time, stopwatch and clock divider. */
/** @brief Convert the active clock divider to a SIMH speed reply.
 * @return Z80 clock frequency in whole kilohertz.
 */
uint16_t timing_speed(void);
/** @brief Apply the requested kilohertz and save the original divider for cleanup.
 * @param requested Desired frequency in kHz. Zero selects the default divider of two.
 * @param hardware_clock True if PWM must restart after the change.
 */
void timing_set_speed(uint16_t requested, bool hardware_clock);
/** @brief Push the current time if there is room on the timer stack. */
void timing_start(void);
/** @brief Print milliseconds since the most recent unmatched timer start.
 * @param pop True to stop that timer, false to leave it running.
 */
void timing_elapsed(bool pop);
/** @brief Set the stopwatch origin to the current millisecond tick. */
void timing_restart(void);
/** @brief Read the guest stopwatch without stopping it.
 * @return Elapsed milliseconds modulo 65536.
 */
uint16_t timing_stopwatch(void);
/** @brief Discard nested timers without disturbing the stopwatch or CPU speed. */
void timing_reset(void);
/** @brief Restore the monitor clock divider and clear the session stopwatch. */
void timing_end(void);

/* Interrupt requests. */
/** @brief Clear all requests and restore the default interval. */
void irq_reset(void);
/** @brief Start the periodic timer and cancel its outstanding request.
 * @param now_ms Current monotonic millisecond tick.
 */
void irq_start(uint32_t now_ms);
/** @brief Stop the timer and clear its request, preserving software requests. */
void irq_stop(void);
/** @brief Change the interval after the next scheduled interrupt.
 * @param interval_ms Period in milliseconds, or zero for the 100 ms default.
 */
void irq_set_interval(uint16_t interval_ms);
/** @brief Queue or replace a software interrupt for one source.
 * @param source Source index, ignored if outside the request table.
 * @param vector Data byte supplied on interrupt acknowledge.
 */
void irq_request(uint8_t source, uint8_t vector);
#endif
