/* The monitor opens one HEX stream at a time. Scripts use FatFs directly.
 * Use the address of the AVR-style FILE as a handle. Only the console
 * streams belong to the host C library. */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>

static struct {
    FILE* stream;
    void* data;
    int (*put)(char, FILE*);
    int (*get)(FILE*);
    bool error;
} hex;

void fdev_setup_stream(FILE* stream, int (*put)(char, FILE*), int (*get)(FILE*), int mode)
{
    assert(mode == _FDEV_SETUP_RW);
    hex.stream = stream;
    hex.put = put;
    hex.get = get;
    hex.error = false;
}

void fdev_set_udata(FILE* stream, void* data)
{
    assert(stream == hex.stream);
    hex.data = data;
}

void* fdev_get_udata(FILE* stream)
{
    assert(stream == hex.stream);
    return hex.data;
}

static int hex_getc(FILE* stream)
{
    int c = hex.get(stream);
    if (c == _FDEV_ERR)
        hex.error = true;
    return c < 0 ? EOF : c;
}

static int hex_putc(int c, FILE* stream)
{
    if (stream == stdout)
        return fputc(c, stream);
    return hex.put(c, stream) == 0 ? c : EOF;
}

/* Keep the substitutions local to the firmware's HEX reader and writer. */
#undef fgetc
#undef fputc
#undef ferror
#define fgetc hex_getc
#define fputc hex_putc
#define ferror(stream) hex.error
#include "../../lib/util/ihex.c"
