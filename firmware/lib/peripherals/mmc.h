/*-----------------------------------------------------------------------*/
/**
 * @file
 * @ingroup peripherals
 * @brief SD card status, power, timer hook, and sector I/O interfaces.
 *
 * Call storage operations in foreground code with interrupts enabled.
 * Their polling timeouts depend on the 100 Hz timer interrupt. The
 * driver selects the card for transfers and normally releases it on return.
 */
/*   (C)ChaN, 2016
/-----------------------------------------------------------------------*/

#ifndef HARDWARE_MMC_H
/** @brief Include guard for the SD/MMC SPI backend. */
#define HARDWARE_MMC_H

#include "diskio.h"

#ifdef __cplusplus
extern "C" {
#endif

/*---------------------------------------*/
/* Prototypes for disk control functions */

/** @brief Set up board I/O, start the timer, and initialize the card at slow SPI speed.
 * Starts with a socket reset delay. Rev 3/4 drive socket power through the expander.
 * Restores fast SPI after the initialization attempt, including on failure.
 * @return DSTATUS flags after attempting initialization.
 */
DSTATUS mmc_disk_initialize(void);
/** @brief Read the current drive status bits.
 * @return DSTATUS flags maintained by initialization and the timer.
 */
DSTATUS mmc_disk_status(void);
/** @brief Read consecutive 512-byte sectors.
 * @param [out] buff AVR RAM with room for count sectors.
 * @param sector Starting logical sector number, converted to a byte address for older
 * cards.
 * @param count Positive sector count.
 * @return RES_OK for a complete transfer, or a disk error. An error can leave earlier
 * sectors in buff.
 */
DRESULT mmc_disk_read(BYTE* buff, DWORD sector, UINT count);
/** @brief Send consecutive 512-byte sectors to the card.
 * Use CTRL_SYNC to wait for pending card programming.
 * @param buff Source of count complete sectors.
 * @param sector Starting logical sector number.
 * @param count Positive sector count.
 * @return RES_OK if accepted, or a disk error. Earlier sectors may have been accepted on
 * error.
 */
DRESULT mmc_disk_write(const BYTE* buff, DWORD sector, UINT count);
/** @brief Wait for any pending SD card programming to finish.
 * @return RES_OK when ready, RES_NOTRDY if uninitialized, or RES_ERROR on timeout.
 */
DRESULT mmc_disk_sync(void);
/** @brief Issue a disk control, geometry, or card-register operation.
 * The optional CTRL_TRIM path can leave the card selected. The firmware's
 * FatFs configuration leaves automatic trim disabled.
 * @param cmd Control code from diskio.h.
 * @param buff Command-specific argument or result buffer. CTRL_SYNC needs no buffer.
 * @return Disk result for the selected operation.
 */
DRESULT mmc_disk_ioctl(BYTE cmd, void* buff);
/** @brief Tick the SD timeouts and update disk status every 10 ms.
 * Runs in the timer ISR and calls the optional hook after updating the driver.
 */
void mmc_disk_timerproc(void);
/** @brief Install an optional extra callback for the driver's 100 Hz tick.
 * @param hook ISR-safe callback or NULL to clear it. Configure before starting the timer
 * or with interrupts masked.
 */
void mmc_set_timer_hook(void (*hook)(void));

#ifdef __cplusplus
}
#endif

#endif
