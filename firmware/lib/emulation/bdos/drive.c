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

/*
 * Credit to RunCPM https://github.com/MockbaTheBorg/RunCPM for showing me
 * that emulating BDOS on a FAT filesystem was possible, and for serving as
 * a sanity check to help me understand BDOS behavior when I wasn't sure
 * from reading the BDOS assembly code.  No code has been copied though.
 */

/**
 * @file
 * @ingroup guest
 * @brief Resolve guest drives and maintain login and protection bitmaps.
 */

#include "internal.h"
#include "searchpath.h"
#include "compiler.h"

#if FEAT_CPM_FAT
_Static_assert(SEARCHPATH_DIR_SIZE <= BDOS_ROOT_MAX, "utility directories must fit BDOS paths");
/** @brief Login bitmap for standalone drives A: through H:. */
static uint8_t logged_drives = 1;

/** @brief Start a standalone session with only drive A logged in. */
void drive_init(void)
{
    logged_drives = 1;
    search_forget_drive();
}

/** @brief Resolve a guest drive, including the standalone launch directory on A.
 * @param drive Zero-based logical drive.
 * @return FAT directory or NULL for an unavailable drive.
 */
static const char* resolve_root(uint8_t drive)
{
    return launch_standalone() && drive == 0 ? launch_root() : share_drive_root(drive);
}

/** @brief Combine guest and monitor protection, masking export A during standalone use.
 * @param guest Guest write-protection bitmap.
 * @return Effective protection bitmap for this request.
 */
static uint8_t readonly_vector(uint8_t guest)
{
    uint8_t exports = share_readonly_drives();
    if (launch_standalone())
        exports &= ~1u;
    return guest | exports;
}

/** @brief Mark a valid drive as logged in.
 * @param drive Zero-based standalone drive number.
 */
static void login(uint8_t drive)
{
    logged_drives |= 1u << drive;
}

/** @brief Enumerate drives available to the current guest.
 * @return Bitmap of exports, with A always set during standalone launches.
 */
static uint8_t mounted_drives(void)
{
    uint8_t mask = launch_standalone();
    for (uint8_t drive = launch_standalone(); drive < BDOS_MAX_DRIVES; drive++)
        if (share_drive_root(drive))
            mask |= 1u << drive;
    return mask;
}

/** @brief Test for a dollar-prefixed submit file in the drive directory.
 * @param root FAT drive directory, or NULL for the current directory.
 * @param[out] present Whether a matching file exists, valid on success.
 * @return FR_OK or a FatFs directory error.
 */
static FRESULT has_submit_file(const char* root, bool* present)
{
    *present = false;
    DIR dir;
    FRESULT fr = f_opendir(&dir, path_root(root));
    if (fr != FR_OK)
        return fr;
    FILINFO info;
    uint8_t name[11];
    while ((fr = path_next_exposed(&dir, &info, name)) == FR_OK) {
        if (name[0] == '$') {
            *present = true;
            break;
        }
    }
    FRESULT closed = f_closedir(&dir);
    return fr == FR_NO_FILE || fr == FR_OK ? closed : fr;
}

/** @brief Check logged-in, available drives for a submit file.
 * @param[out] present Whether a submit file was found, valid on success.
 * @return FR_OK or the first filesystem error.
 */
static NOINLINE FRESULT scan_logged_drives(bool* present)
{
    *present = false;
    if (!FEAT_BDOS_FAT_SUBMIT_SCAN)
        return FR_OK;
    for (uint8_t drive = 0; drive < BDOS_MAX_DRIVES; drive++) {
        if (!(logged_drives & (1u << drive)))
            continue;
        bool submit;
        const char* root = resolve_root(drive);
        if (!root)
            continue;
        FRESULT fr = has_submit_file(root, &submit);
        if (fr != FR_OK)
            return fr;
        *present |= submit;
    }
    return FR_OK;
}

/** @brief Close cached files and the search cursor for selected drives.
 * @param drives Drive bitmap with bit zero selecting A:.
 * @return FR_OK or the first filesystem error.
 */
static FRESULT close_selected(uint8_t drives)
{
    FRESULT result = FR_OK;
    for (uint8_t drive = 0; drive < BDOS_MAX_DRIVES; drive++) {
        if (!(drives & (1u << drive)))
            continue;
        const char* root = resolve_root(drive);
        FRESULT fr = root ? cache_close_root(root) : FR_OK;
        if (fr == FR_OK)
            fr = search_close_drive(drive);
        if (result == FR_OK)
            result = fr;
    }
    return result;
}

/** @brief Resolve an FCB against the active drive, user and utility path.
 * @param[out] drive Resolved directory, guest drive and effective protection.
 * @param[in,out] mb Request with the resolved user or an error reply.
 * @param fcb Guest selector and any binding retained from Open.
 * @param flags Access requirements of this operation.
 * @return True when the operation can proceed.
 */
bool drive_select(drive_t* drive, bdos_mailbox_t* mb, const fcb_t* fcb, uint8_t flags)
{
    bool standalone = launch_standalone();
    bool all_users = mb->func == F_SFIRST && fcb_all_users(fcb);
    drive->number = all_users || !fcb->dr ? mb->curdrv : (uint8_t)(fcb->dr - 1u);
    bool bound = fcb->s1 & FCB_USER_VALID;
    bool path_hit = standalone && bound && (fcb->s1 & FCB_MONITOR_PATH) &&
        (fcb->fn[6] & FCB_PATH_FLAG) && mb->func != F_OPEN && mb->func != F_MAKE;
    drive->readonly = path_hit;
    if (path_hit) {
        drive->root = searchpath_get(fcb->s1 & 31);
        mb->usernum = 0;
    } else {
        if (standalone && bound && ((flags & BDOS_F_BOUND) || mb->error_mode))
            mb->usernum = fcb->s1 & 31;
        if (!standalone && mb->usernum > 15) {
            mb->ret = 0x09ff;
            return false;
        }
        drive->root = mb->usernum <= BDOS_MAX_USER ? resolve_root(drive->number) : NULL;
    }

    if (mb->func == F_ATTRIB && !fcb_valid_attributes(fcb))
        return false;
    if (mb->func == F_SFIRST) {
        bool unsupported = !FEAT_CPNET_FAT_CPM3 && !standalone && fcb->dr == 0xbf;
        if (!drive->root || unsupported || (!all_users && fcb->ex != '?' && fcb->ex >= EXTCNT)) {
            search_close();
            search_forget_drive();
            if (!standalone)
                mb->ret = drive->root ? 0x09ff : 0x04ff;
            return false;
        }
    }
    if (!drive->root) {
        if (!path_hit)
            mb->ret = 0x04ff;
        return false;
    }
    if (drive->number < BDOS_MAX_DRIVES) {
        login(drive->number);
        drive->readonly |= (readonly_vector(mb->rodsk) & (1u << drive->number)) != 0;
    }
    if (drive->readonly && (flags & BDOS_F_WRITE)) {
        error_result(mb, fcb, FR_WRITE_PROTECTED);
        mb->ret = 0x02ff;
        return false;
    }
    return true;
}

/** @brief Reset selected drives and check for a pending standalone submit file.
 * @param mb Drive reset request with the selected bitmap in DE.
 * @return Guest reset status or an extended drive error.
 */
static uint16_t reset(const bdos_mailbox_t* mb)
{
    bool all = mb->func == DRV_ALLRESET;
    FRESULT fr = all ? bdos_close_all(false) : close_selected(mb->de);
    if (!launch_standalone())
        return fr == FR_OK ? BDOS_OK : 0x01ff;
    if (fr == FR_OK) {
        logged_drives &= ~(all ? UINT8_MAX : (uint8_t)mb->de);
        uint8_t drive = all ? 0 : mb->curdrv;
        if (!resolve_root(drive))
            return 0x04ff;
        login(drive);
        bool present;
        fr = scan_logged_drives(&present);
        if (fr == FR_OK)
            return present ? 0xff : BDOS_OK;
    }
    error_result(mb, NULL, fr);
    return 0x01ff;
}

/** @brief Handle drive selection, status, flush and reset requests.
 * @param mb Decoded mailbox.
 * @return Guest drive bitmap or completion status.
 */
uint16_t drive_request(const bdos_mailbox_t* mb)
{
    switch (mb->func) {
#if FEAT_CPNET_FAT
    case F_FLUSH:
        return cache_sync(NULL) == FR_OK ? BDOS_OK : 0x01ff;
    case F_FREEBLK:
        return bdos_close_cache() == FR_OK ? BDOS_OK : 0x01ff;
    case DRV_FREE:
        return close_selected(mb->de) == FR_OK ? BDOS_OK : 0x01ff;
    case F_DIRLBL:
#endif
    case DRV_SET:
    case DRV_ALLOCVEC: {
        uint8_t drive = mb->func == DRV_ALLOCVEC ? mb->curdrv : (uint8_t)mb->de;
        if (!resolve_root(drive))
            return mb->func == DRV_ALLOCVEC ? error_result(mb, NULL, FR_INVALID_PARAMETER) : 0x04ff;
        login(drive);
        return FEAT_CPNET_FAT_CPM3 && mb->func == F_DIRLBL ? 1 : BDOS_OK;
    }
    case DRV_ALLRESET:
    case DRV_RESET:
        return reset(mb);
    case DRV_LOGINVEC:
        return mounted_drives() & (launch_standalone() ? logged_drives : UINT8_MAX);
    case DRV_ROVEC:
        return readonly_vector(mb->rodsk);
    default:
        return error_result(mb, NULL, FR_INVALID_PARAMETER);
    }
}
#endif
