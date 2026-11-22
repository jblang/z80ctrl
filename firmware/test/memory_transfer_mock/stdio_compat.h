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
