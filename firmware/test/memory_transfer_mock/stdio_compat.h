#pragma once

#include <stdio.h>
#include <strings.h>

#define _FDEV_ERR (-1)
#define _FDEV_EOF (-2)
#define _FDEV_SETUP_RW 3
#define sscanf_P sscanf

void fdev_setup_stream(FILE* stream, int (*put)(char, FILE*), int (*get)(FILE*), int mode);
void fdev_set_udata(FILE* stream, void* data);
void* fdev_get_udata(FILE* stream);
int printf_P(const char* format, ...);
static inline int puts_P(const char* s)
{
    return printf_P("%s\n", s);
}
static inline int fputs_P(const char* s, FILE* stream)
{
    return stream == stdout ? printf_P("%s", s) : fputs(s, stream);
}

#ifdef _WIN32
#include <string.h>

/* MinGW lacks strsep. Keep empty components in monitor search paths. */
static inline char* strsep(char** next, const char* delimiters)
{
    char* token = *next;
    if (token) {
        char* end = token + strcspn(token, delimiters);
        *next = *end ? end + 1 : NULL;
        *end = 0;
    }
    return token;
}
#endif
