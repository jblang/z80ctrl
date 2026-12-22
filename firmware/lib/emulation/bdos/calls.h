/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2026 J.B. Langston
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
 * @ingroup guest
 * @brief BDOS function numbers for standalone and CP/NET requests.
 */

#pragma once

/** @brief CP/M function numbers shared by the BDOS and CP/NET adapters. */
enum {
    P_TERMCPM    = 0, /**< Terminate the current program. */
    C_READ       = 1, /**< Read one console character. */
    C_WRITE      = 2, /**< Write one console character. */
    A_READ       = 3, /**< Read from the auxiliary device. */
    A_WRITE      = 4, /**< Write to the auxiliary device. */
    L_WRITE      = 5, /**< Write to the list device. */
    C_RAWIO      = 6, /**< Perform direct console I/O. */
    C_GETIOB     = 7, /**< Read the I/O byte. */
    C_SETIOB     = 8, /**< Set the I/O byte. */
    C_WRITESTR   = 9, /**< Write a CP/M console string. */
    C_READSTR    = 10, /**< Read a buffered console line. */
    C_STAT       = 11, /**< Query console input readiness. */
    S_BDOSVER    = 12, /**< Query the BDOS version. */
    DRV_ALLRESET = 13, /**< Reset disk state for all drives. */
    DRV_SET      = 14, /**< Select a logical drive. */
    F_OPEN       = 15, /**< Open the file described by an FCB. */
    F_CLOSE      = 16, /**< Close the file described by an FCB. */
    F_SFIRST     = 17, /**< Start a directory search. */
    F_SNEXT      = 18, /**< Continue a directory search. */
    F_DELETE     = 19, /**< Delete files matching an FCB pattern. */
    F_READ       = 20, /**< Read a sequential 128-byte record. */
    F_WRITE      = 21, /**< Write a sequential 128-byte record. */
    F_MAKE       = 22, /**< Create the file described by an FCB. */
    F_RENAME     = 23, /**< Rename a file using the destination encoded in the FCB. */
    DRV_LOGINVEC = 24, /**< Return the logged-in drive vector. */
    DRV_GET      = 25, /**< Return the current drive. */
    F_DMAOFF     = 26, /**< Set the guest DMA buffer address. */
    DRV_ALLOCVEC = 27, /**< Return the allocation vector. */
    DRV_SETRO    = 28, /**< Set the selected drive read-only. */
    DRV_ROVEC    = 29, /**< Return the read-only drive vector. */
    F_ATTRIB     = 30, /**< Set file attributes from the FCB. */
    DRV_DPB      = 31, /**< Return the disk parameter block. */
    F_USERNUM    = 32, /**< Read or change the current CP/M user. */
    F_READRAND   = 33, /**< Read a record by its random record number. */
    F_WRITERAND  = 34, /**< Write a record by its random record number. */
    F_SIZE       = 35, /**< Return file size as a record count in the random record fields. */
    F_RANDREC    = 36, /**< Copy the sequential position into the random record fields. */
    DRV_RESET    = 37, /**< Reset selected drives. */
    DRV_ACCESS   = 38, /**< Acknowledge the CP/M 3 drive access request. */
    DRV_FREE     = 39, /**< Acknowledge the CP/M 3 drive release request. */
    F_WRITEZF    = 40, /**< Write a random record with zero-filled gaps. */
    F_LOCK       = 42, /**< Acknowledge the CP/NET record lock request. */
    F_UNLOCK     = 43, /**< Acknowledge the CP/NET record unlock request. */
    DRV_SPACE    = 46, /**< Report free space in 128-byte records. */
    F_FLUSH      = 48, /**< Flush the cached file. */
    F_FREEBLK    = 98, /**< Release cached file state. */
    F_TRUNC      = 99, /**< Truncate at the FCB random record position. */
    F_DIRLBL     = 101, /**< Return directory label information supported by the server. */
    F_TIMEDATE   = 102, /**< CP/M 3 file timestamp request (unsupported on FAT exports). */
    F_SETSTAMP   = 103, /**< Set the FAT modification time from a ZSDOS file stamp. */
    S_GETTIME    = 105, /**< Return CP/M 3 server time. */
};

/** @brief z80ctrl mailbox extensions. */
enum {
    BDOS_CLOCK_READ = 0x80, /**< Read the six-byte ZSDOS calendar. */
    BDOS_CLOCK_WRITE,       /**< Set the six-byte ZSDOS calendar. */
    BDOS_PROBE = 0xff,      /**< Query the shared mailbox revision. */
};
