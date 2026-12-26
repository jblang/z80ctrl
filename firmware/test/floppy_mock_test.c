#include <assert.h>
#include <stdbool.h>
#include <string.h>

#include "simh/floppy.h"
#include "simh/internal.h"
#include "diskio.h"
#include "fat/fat.h"
#include "ffwrap.h"

enum {
    SECTOR_SIZE = 137,
    SECTORS_PER_TRACK = 32,
    IMAGE_SIZE = SIMH_RAW137_77_BYTES,
    STEP_IN = 0x01,
    STEP_OUT = 0x02,
    LOAD_HEAD = 0x04,
    WRITE_SECTOR = 0x80,
    WRITE_NOT_READY = 0x01,
    IMAGE_NOT_MOUNTED = 0x10,
    NOT_TRACK_ZERO = 0x40,
};

typedef struct {
    uint8_t bytes[IMAGE_SIZE];
    size_t length;
} disk_image;

static disk_image images[4]; /* Three disk images and the SIMH boot asset. */
static uint8_t guest_ram[65536];
static FRESULT seek_result, rewind_result, write_result, close_result;
static FRESULT map_result = FR_NOT_ENOUGH_CORE;
static bool seek_clipped;
static UINT write_limit;
static struct {
    unsigned opens, closes, seeks, rewinds, reads, writes, maps, diagnostics;
    disk_image* written_image;
    FSIZE_t written_offset;
    UINT written_size;
} calls;

static disk_image* get_image(FIL* file)
{
    assert(file->obj.sclust > 0 && file->obj.sclust <= 4);
    return &images[file->obj.sclust - 1];
}

FRESULT fat_guard_mutation(const char* path, bool close_bdos)
{
    assert(close_bdos);
    return FR_OK;
}

FRESULT f_open(FIL* file, const TCHAR* name, BYTE mode)
{
    if (!strcmp(name, "/SIMHBOOT.BIN")) {
        assert(mode == FA_READ);
        if (!images[3].length)
            return FR_NO_FILE;
        *file = (FIL){ .obj.sclust = 4, .obj.objsize = images[3].length };
        return FR_OK;
    }
    assert(mode == (FA_READ | FA_WRITE | FA_OPEN_EXISTING));
    const char* names[] = { "first.dsk", "second.dsk", "replacement.dsk" };
    for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++) {
        if (strcmp(name, names[i]) == 0) {
            calls.opens++;
            file->obj.sclust = i + 1;
            file->obj.objsize = images[i].length;
            file->fptr = 0;
            file->err = FR_OK;
            return FR_OK;
        }
    }
    return FR_NO_FILE;
}

FRESULT f_close(FIL* file)
{
    get_image(file);
    calls.closes++;
    if (close_result == FR_OK)
        file->obj.sclust = 0;
    return close_result;
}

FRESULT f_lseek(FIL* file, FSIZE_t offset)
{
    get_image(file);
#if FF_USE_FASTSEEK
    if (offset == CREATE_LINKMAP && file->cltbl) {
        calls.maps++;
        file->cltbl[0] = map_result == FR_NOT_ENOUGH_CORE ? 8 : 4;
        return map_result;
    }
#endif
    calls.seeks++;
    if (f_error(file) != FR_OK)
        return f_error(file);
    if (offset == 0) {
        calls.rewinds++;
        if (rewind_result == FR_OK)
            file->fptr = 0;
        return rewind_result;
    }
    if (seek_result == FR_DISK_ERR)
        file->err = seek_result;
    if (seek_result == FR_OK)
        file->fptr = seek_clipped ? offset - 1 : offset;
    return seek_result;
}

FRESULT f_read(FIL* file, void* buf, UINT len, UINT* br)
{
    disk_image* image = get_image(file);
    calls.reads++;
    size_t remaining = file->fptr < image->length ? image->length - file->fptr : 0;
    *br = len < remaining ? len : remaining;
    if (*br > 0)
        memcpy(buf, image->bytes + file->fptr, *br);
    file->fptr += *br;
    return FR_OK;
}

FRESULT f_write(FIL* file, const void* data, UINT len, UINT* bw)
{
    disk_image* image = get_image(file);
    calls.writes++;
    calls.written_image = image;
    calls.written_offset = file->fptr;
    calls.written_size = len;
    *bw = 0;
    if (f_error(file) != FR_OK)
        return f_error(file);
    if (write_result == FR_DISK_ERR)
        file->err = write_result;
    if (write_result != FR_OK)
        return write_result;
    *bw = len < write_limit ? len : write_limit;
    assert(file->fptr + *bw <= sizeof image->bytes);
    memcpy(image->bytes + file->fptr, data, *bw);
    file->fptr += *bw;
    return FR_OK;
}

DRESULT disk_sync(BYTE pdrv)
{
    (void)pdrv;
    return RES_OK;
}

int printf_P(const char* format, ...)
{
    calls.diagnostics++;
    return 0;
}

void fdev_setup_stream(FILE* stream, int (*put)(char, FILE*), int (*get)(FILE*), int mode)
{
    assert(0);
}

void fdev_set_udata(FILE* stream, void* data) { assert(0); }
void* fdev_get_udata(FILE* stream) { assert(0); return NULL; }

static void clear_failures(void)
{
    seek_result = rewind_result = write_result = close_result = FR_OK;
    map_result = FR_NOT_ENOUGH_CORE;
    seek_clipped = false;
    write_limit = SECTOR_SIZE;
}

static void reset(void)
{
    clear_failures();
    simh_floppy_select(0xff);
    simh_floppy_unmount(0);
    simh_floppy_unmount(1);
    memset(&calls, 0, sizeof calls);
    for (unsigned i = 0; i < sizeof images / sizeof images[0]; i++) {
        memset(images[i].bytes, 0x5c + i, IMAGE_SIZE);
        images[i].length = IMAGE_SIZE;
    }
}

static void check_unselected_port_reads(void)
{
    reset();
    /* RomWBW SURVEY probes each port three times before any drive selection. */
    for (unsigned i = 0; i < 3; i++) {
        assert(simh_floppy_status() == 0xff);
        assert(simh_floppy_sector() == 0);
        assert(simh_floppy_read() == 0);
    }
    assert(calls.diagnostics == 0);
}

static unsigned offset(uint8_t track, uint8_t sector)
{
    return (track * SECTORS_PER_TRACK + sector) * SECTOR_SIZE;
}

static void position_drive(uint8_t drv, uint8_t track, uint8_t sector)
{
    simh_floppy_select(drv);
    simh_floppy_control(LOAD_HEAD);
    for (unsigned tries = 0; simh_floppy_status() & NOT_TRACK_ZERO; tries++) {
        assert(tries < 5);
        simh_floppy_control(STEP_OUT);
    }
    for (unsigned t = 0; t < track; t++)
        simh_floppy_control(STEP_IN);
    for (unsigned s = 0; s <= sector; s++)
        assert(simh_floppy_sector() == s * 2);
}

static void write_partial(void)
{
    simh_floppy_control(WRITE_SECTOR);
    assert(!(simh_floppy_status() & WRITE_NOT_READY));
    simh_floppy_write(0xab);
    simh_floppy_write(0xcd);
}

static void check_saved_sector(disk_image* image, uint8_t track, uint8_t sector)
{
    unsigned start = offset(track, sector);
    assert(calls.written_image == image && calls.written_offset == start);
    assert(calls.written_size == SECTOR_SIZE);
    assert(image->bytes[start] == 0xab && image->bytes[start + 1] == 0xcd);
    for (unsigned i = 2; i < SECTOR_SIZE; i++)
        assert(image->bytes[start + i] == 0);
    assert(image->bytes[start - 1] == 0x5c && image->bytes[start + SECTOR_SIZE] == 0x5c);
}

static void check_step(uint8_t command)
{
    reset();
    assert(simh_floppy_mount(0, "first.dsk"));
    position_drive(0, 3, 2);
    write_partial();
    simh_floppy_control(command);
    assert(calls.writes == 1);
    check_saved_sector(&images[0], 3, 2);
    assert(simh_floppy_sector() == 0);
}

static void check_drive_switch(void)
{
    reset();
    assert(simh_floppy_mount(0, "first.dsk") && simh_floppy_mount(1, "second.dsk"));
    position_drive(0, 3, 2);
    write_partial();
    simh_floppy_select(1);
    assert(calls.writes == 1 && calls.closes == 0);
    check_saved_sector(&images[0], 3, 2);
    simh_floppy_control(LOAD_HEAD);
    assert(simh_floppy_sector() == 0 && simh_floppy_read() == 0x5d);
    simh_floppy_select(0);
    assert(simh_floppy_status() & NOT_TRACK_ZERO);
    assert(simh_floppy_read() == 0xff);
    simh_floppy_control(LOAD_HEAD);
    assert(simh_floppy_sector() == 0 && simh_floppy_sector() == 2 && simh_floppy_sector() == 4);
    assert(simh_floppy_read() == 0xab && simh_floppy_read() == 0xcd);
}

static void check_other_unit(void)
{
    reset();
    assert(simh_floppy_mount(0, "first.dsk") && simh_floppy_mount(1, "second.dsk"));
    position_drive(1, 2, 1);
    write_partial();
    simh_floppy_unmount(0);
    assert(simh_floppy_mount(0, "replacement.dsk"));
    assert(simh_floppy_bootload());
    assert(calls.writes == 0 && !(simh_floppy_status() & WRITE_NOT_READY));
    simh_floppy_write(0xef);
    assert(simh_floppy_read() == 0xab);
    simh_floppy_unmount(0);
    assert(simh_floppy_read() == 0xcd && simh_floppy_read() == 0xef);
    assert(calls.writes == 1 && calls.written_image == &images[1]);
    assert(calls.written_offset == offset(2, 1));
}

static void check_unmount(void)
{
    reset();
    assert(simh_floppy_mount(0, "first.dsk"));
    position_drive(0, 3, 2);
    write_partial();
    simh_floppy_unmount(0);
    assert(calls.writes == 1 && calls.closes == 1);
    assert(simh_floppy_status() == 0xff);
    check_saved_sector(&images[0], 3, 2);
    simh_floppy_unmount(0);
    simh_floppy_write(0x42);
    assert(calls.writes == 1 && calls.closes == 1);
}

static void check_media_status(void)
{
    reset();
    assert(simh_floppy_mount(0, "first.dsk"));
    position_drive(0, 0, 0);
    simh_floppy_unmount(0);
    simh_floppy_control(LOAD_HEAD | STEP_IN);
    assert(simh_floppy_status() == 0xff);
    assert(simh_floppy_mount(0, "second.dsk"));
    assert(simh_floppy_status() == 0xa5); /* Mounted, enabled, movable, track zero. */
    assert(simh_floppy_read() == 0xff);
}

static void check_image_replacement(void)
{
    reset();
    assert(simh_floppy_mount(0, "first.dsk"));
    position_drive(0, 3, 2);
    write_partial();

    seek_result = FR_DISK_ERR;
    simh_floppy_unmount(0);
    assert(calls.closes == 0 && !(simh_floppy_status() & IMAGE_NOT_MOUNTED));
    assert(!simh_floppy_mount(0, "replacement.dsk"));
    assert(calls.opens == 1 && calls.closes == 0 && calls.writes == 0);

    clear_failures();
    close_result = FR_DISK_ERR;
    assert(!simh_floppy_mount(0, "replacement.dsk"));
    assert(calls.opens == 1 && calls.writes == 1 && calls.closes == 1);
    assert(!(simh_floppy_status() & IMAGE_NOT_MOUNTED));
    check_saved_sector(&images[0], 3, 2);
    assert(simh_floppy_read() == 0xab); /* A failed close preserves the old sector. */

    clear_failures();
    assert(simh_floppy_mount(0, "replacement.dsk"));
    assert(calls.opens == 2 && calls.writes == 1 && calls.closes == 2);
    assert(simh_floppy_sector() == 0 && simh_floppy_read() == 0x5e);
}

static void check_failed_flush(FRESULT seek, FRESULT write, UINT limit)
{
    reset();
    assert(simh_floppy_mount(0, "first.dsk") && simh_floppy_mount(1, "second.dsk"));
    position_drive(0, 3, 2);
    write_partial();

    seek_result = seek;
    write_result = write;
    write_limit = limit;
    unsigned reads_before = calls.reads;
    simh_floppy_control(STEP_IN);
    assert(!(simh_floppy_status() & WRITE_NOT_READY));
    simh_floppy_select(1);
    assert(!(simh_floppy_status() & WRITE_NOT_READY));
    assert(simh_floppy_sector() == 0xff);
    assert(simh_floppy_read() == 0xff && calls.reads == reads_before);
    assert(calls.writes == (seek == FR_OK ? 4u : 0u));

    clear_failures();
    assert(simh_floppy_sector() == 6); // Still drive 0, track 3, now sector 3.
    assert(calls.rewinds == (seek == FR_DISK_ERR || write == FR_DISK_ERR ? 4u : 0u));
    check_saved_sector(&images[0], 3, 2);
    assert(simh_floppy_status() & WRITE_NOT_READY);
}

static void check_failed_rewind(void)
{
    reset();
    assert(simh_floppy_mount(0, "first.dsk"));
    position_drive(0, 3, 2);
    write_partial();

    write_result = FR_DISK_ERR;
    assert(simh_floppy_sector() == 0xff);
    clear_failures();
    rewind_result = FR_INVALID_OBJECT;
    simh_floppy_unmount(0);
    assert(calls.rewinds == 1 && calls.writes == 1 && calls.closes == 0);
    assert(!(simh_floppy_status() & IMAGE_NOT_MOUNTED));

    clear_failures();
    assert(simh_floppy_sector() == 6);
    assert(calls.rewinds == 2 && calls.writes == 2);
    check_saved_sector(&images[0], 3, 2);
}

static void check_failed_write_is_frozen(void)
{
    reset();
    assert(simh_floppy_mount(0, "first.dsk") && simh_floppy_mount(1, "second.dsk"));
    position_drive(0, 3, 2);
    write_partial();
    write_result = FR_DISK_ERR;
    simh_floppy_select(1);
    simh_floppy_control(WRITE_SECTOR);
    simh_floppy_write(0x42);
    clear_failures();
    simh_floppy_unmount(0);
    check_saved_sector(&images[0], 3, 2);
}

static void check_failed_read(void)
{
    reset();
    assert(simh_floppy_mount(0, "first.dsk"));
    position_drive(0, 0, 1);
    seek_result = FR_DISK_ERR;
    assert(simh_floppy_read() == 0xff);
    clear_failures();
    for (unsigned i = 1; i < SECTOR_SIZE; i++)
        assert(simh_floppy_read() == 0xff);
    assert(simh_floppy_sector() == 4 && simh_floppy_read() == 0x5c);

    /* A failed pre-read flush also has to preserve the 137-byte boundary. */
    write_partial();
    write_result = FR_DISK_ERR;
    assert(simh_floppy_read() == 0xff);
    clear_failures();
    for (unsigned i = 1; i < SECTOR_SIZE; i++)
        assert(simh_floppy_read() == 0xff);
    assert(simh_floppy_read() == 0xab && simh_floppy_read() == 0xcd);
    check_saved_sector(&images[0], 0, 2);
}

static void check_clipped_seek(void)
{
    reset();
    assert(simh_floppy_mount(0, "first.dsk"));
    position_drive(0, 3, 2);
    write_partial();

    // FatFs can return FR_OK at a lower offset if extending a file runs out of space.
    seek_clipped = true;
    assert(simh_floppy_sector() == 0xff);
    assert(calls.writes == 0);

    clear_failures();
    assert(simh_floppy_sector() == 6);
    check_saved_sector(&images[0], 3, 2);
}

static void check_write_sequence(void)
{
    reset();
    assert(simh_floppy_mount(0, "first.dsk"));
    simh_floppy_select(0);
    simh_floppy_write(0x42);
    simh_floppy_control(WRITE_SECTOR);
    simh_floppy_write(0x42);
    assert(calls.writes == 0 && calls.seeks == 0);

    simh_floppy_control(LOAD_HEAD);
    assert(simh_floppy_sector() == 0);
    simh_floppy_write(0x42);
    assert(simh_floppy_read() == 0x5c);
    simh_floppy_write(0x42);
    assert(calls.writes == 0);
    simh_floppy_control(WRITE_SECTOR);
    for (unsigned i = 0; i < SECTOR_SIZE; i++)
        simh_floppy_write(i);
    assert(calls.writes == 0 && !(simh_floppy_status() & WRITE_NOT_READY));
    simh_floppy_write(0xee); // Completion byte belongs to the protocol, not the image.
    assert(calls.writes == 1 && (simh_floppy_status() & WRITE_NOT_READY));
    simh_floppy_write(0xaa);
    assert(calls.writes == 1 && images[0].bytes[SECTOR_SIZE] == 0x5c);
    for (unsigned i = 0; i < SECTOR_SIZE; i++)
        assert(images[0].bytes[i] == i);
}

static void check_short_sector_read(void)
{
    reset();
    assert(simh_floppy_mount(0, "first.dsk"));
    position_drive(0, 0, 0);
    assert(simh_floppy_read() == 0x5c);
    assert(simh_floppy_sector() == 2);
    images[0].length = SECTOR_SIZE + 1;
    images[0].bytes[SECTOR_SIZE] = 0x28;
    assert(simh_floppy_read() == 0x28);
    unsigned reads = calls.reads;
    for (unsigned i = 1; i < SECTOR_SIZE; i++)
        assert(simh_floppy_read() == 0);
    assert(calls.reads == reads);
    assert(simh_floppy_read() == 0x28 && calls.reads == reads + 1);
    assert(simh_floppy_sector() == 4);
    for (unsigned i = 0; i < SECTOR_SIZE; i++)
        assert(simh_floppy_read() == 0);
}

void mem_write_banked(uint32_t addr, const void* buf, uint32_t len)
{
    assert(addr + len <= sizeof guest_ram);
    memcpy(guest_ram + addr, buf, len);
}

static void check_boot_asset(const char* filename)
{
    reset();
    assert(simh_floppy_mount(0, "first.dsk"));
    position_drive(0, 0, 0);
    images[1].length = 50 * 512; /* Large enough to boot, but a block image. */
    assert(simh_floppy_mount(0, "second.dsk") == FEAT_BLOCK_DISK);
    assert(simh_floppy_status() == 0xff);
    simh_floppy_control(LOAD_HEAD);
    assert(simh_floppy_sector() == 0 && simh_floppy_read() == 0xff);
    simh_floppy_control(WRITE_SECTOR);
    simh_floppy_write(0xab);
    assert(simh_floppy_flush(0) == FR_OK && !calls.writes);
    assert(!simh_floppy_bootload() && !guest_ram[0]);
    images[1].length = IMAGE_SIZE;
    memset(images[0].bytes, 0xe5, 3);
    /* Mark the first record and both interleave transitions on track zero. */
    images[0].bytes[offset(0, 8) + 3] = 8;
    images[0].bytes[offset(0, 1) + 3] = 1;
    images[0].bytes[offset(1, 0) + 3] = 32;
    assert(simh_floppy_mount(0, "first.dsk"));
    images[3].length = 0;
    assert(!simh_floppy_bootload());
    images[3].length = 255;
    assert(!simh_floppy_bootload());
    assert(!guest_ram[0xff00] && !guest_ram[0]);
    FILE* input = fopen(filename, "rb");
    assert(input && fread(images[3].bytes, 1, 256, input) == 256 && fgetc(input) == EOF);
    fclose(input);
    images[3].length = 256;
    assert(simh_floppy_bootload());
    assert(!memcmp(guest_ram + 0xff00, images[3].bytes, 256));
    assert(guest_ram[0] == 8 && guest_ram[12 * 128] == 1 && guest_ram[28 * 128] == 32);
    assert(simh_floppy_mount(0, "second.dsk"));
    images[3].length = 0;
    assert(simh_floppy_bootload() && guest_ram[0] == 0x5d);
    images[1].length = 3 + 127;
    guest_ram[0] = 0;
    assert(!simh_floppy_bootload() && guest_ram[0] == 0);
}

static void check_fast_seek_and_sequential(void)
{
    reset();
#if FF_USE_FASTSEEK
    map_result = FR_OK;
    images[0].length = SIMH_RAW137_77_BYTES;
    assert(simh_floppy_mount(0, "first.dsk"));
    assert(calls.maps == 1);
    const FIL* fp = &simh_image_get(0)->fp;
    assert(fp->cltbl != NULL);

    /* Consecutive sequential sector reads skip redundant f_lseek calls. */
    uint8_t buf[SECTOR_SIZE];
    UINT io = 0;
    assert(sector_read_floppy(0, 0, 0, buf, &io) == FR_OK && io == SECTOR_SIZE);
    unsigned seeks_after_first = calls.seeks;
    assert(sector_read_floppy(0, 0, 1, buf, &io) == FR_OK && io == SECTOR_SIZE);
    assert(calls.seeks == seeks_after_first);

    /* Writing within 77 tracks keeps cltbl; writing past EOF is rejected. */
    memset(buf, 0x33, sizeof buf);
    assert(sector_write_floppy(0, 0, 1, buf, &io) == FR_OK && io == SECTOR_SIZE);
    assert(fp->cltbl != NULL);
    assert(!sector_can_write_floppy(simh_image_get(0), 77, 0));
    assert(sector_write_floppy(0, 77, 0, buf, &io) == FR_DENIED);
    assert(fp->cltbl != NULL);

    /* Empty and non-standard short images are rejected without creating a link map. */
    simh_floppy_unmount(0);
    unsigned maps_before = calls.maps;
    images[0].length = 0;
    assert(!simh_floppy_mount(0, "first.dsk"));
    assert(calls.maps == maps_before && fp->cltbl == NULL);
    images[0].length = 2 * SECTOR_SIZE;
    assert(!simh_floppy_mount(0, "first.dsk"));
    assert(calls.maps == maps_before && fp->cltbl == NULL);
#endif
}

int main(int argc, char** argv)
{
    assert(argc == 2);
    check_unselected_port_reads();
    check_boot_asset(argv[1]);
    check_write_sequence();
    check_step(STEP_IN);
    check_step(STEP_OUT);
    check_drive_switch();
    check_other_unit();
    check_unmount();
    check_media_status();
    check_image_replacement();
    check_failed_flush(FR_DISK_ERR, FR_OK, SECTOR_SIZE);
    check_failed_flush(FR_OK, FR_DISK_ERR, SECTOR_SIZE);
    check_failed_flush(FR_OK, FR_OK, 1);
    check_failed_rewind();
    check_failed_write_is_frozen();
    check_failed_read();
    check_clipped_seek();
    check_short_sector_read();
    check_fast_seek_and_sequential();
    reset();
    return 0;
}
