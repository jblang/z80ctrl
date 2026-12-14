/**
 * @file
 * @ingroup utilities
 * @brief ZMODEM batch transfers on UART 0 at the monitor prompt.
 */

#pragma once

/** @brief Receive a batch of new files in the current FAT directory.
 *
 * Call after the sender's rz command with interrupts enabled and UART 0
 * dedicated to the transfer. Use sz -w 1024 to bound outstanding data.
 * @retval 0 All files received.
 * @retval 1 One or more existing files skipped.
 * @retval -1 Transfer failed or canceled.
 * @retval -2 Sender exceeded the receive window.
 */
int zm_receive(void);

/** @brief Send files to a ZMODEM receiver on UART 0.
 * @param count Number of input files, at least one.
 * @param paths FAT paths. Only the final component goes on the wire.
 * @retval 0 All files sent.
 * @retval 1 The receiver skipped one or more files.
 * @retval -1 Transfer failed or canceled.
 */
int zm_send(int count, char* paths[]);
