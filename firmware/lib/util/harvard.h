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
 * @ingroup utilities
 * @brief AVR program-memory imports and their host compatibility aliases.
 *
 * On AVR, this header imports the avr-libc program-memory interface. On hosts,
 * the same source can use ordinary pointers and memory routines. The read
 * macros dereference the supplied pointer using its C type and qualifiers.
 */

#ifndef UTIL_PGMSPACE_H
/** @brief Include guard for the program-memory compatibility layer. */
#define UTIL_PGMSPACE_H

#ifdef __AVR__
#include <avr/pgmspace.h>
#if defined(__GNUC__) && !defined(__clang__) && !defined(DOXYGEN)
#undef PSTR
/** @brief Place a single NUL-terminated string literal in a linker-mergeable flash section.
 * @param s Single NUL-terminated string literal without embedded NUL bytes.
 */
#define PSTR(s) (__extension__({                                                            \
    static const char __c[] __attribute__((section(".progmem.str1.1,\"aMS\",@progbits,1;"))) \
        = (s);                                                                              \
    &__c[0];                                                                                \
}))
#endif
#else
/** @brief Empty host storage annotation. Objects use ordinary memory. */
#define PROGMEM
/** @brief Host pointer to a constant character in ordinary memory. */
#define PGM_P const char*
/** @brief Host pointer to an object of unspecified type in ordinary memory. */
#define PGM_VOID_P const void*

/** @brief Use the supplied string expression directly on the host. @param s String or address expression, passed through unchanged. */
#define PSTR(s) (s)
/** @brief Dereference the supplied pointer in ordinary host memory. @param p Pointer to a value of the required type. */
#define pgm_read_byte_near(p) (*(p))
/** @brief Dereference the supplied pointer in ordinary host memory. @param p Pointer to a value of the required type. */
#define pgm_read_word_near(p) (*(p))
/** @brief Dereference the supplied pointer in ordinary host memory. @param p Pointer to a value of the required type. */
#define pgm_read_dword_near(p) (*(p))
/** @brief Dereference the supplied pointer in ordinary host memory. @param p Pointer to a value of the required type. */
#define pgm_read_float_near(p) (*(p))
/** @brief Dereference the supplied pointer in ordinary host memory. @param p Pointer to a value of the required type. */
#define pgm_read_ptr_near(p) (*(p))
/** @brief Dereference the supplied pointer in ordinary host memory. @param p Pointer to a value of the required type. */
#define pgm_read_byte_far(p) (*(p))
/** @brief Dereference the supplied pointer in ordinary host memory. @param p Pointer to a value of the required type. */
#define pgm_read_word_far(p) (*(p))
/** @brief Dereference the supplied pointer in ordinary host memory. @param p Pointer to a value of the required type. */
#define pgm_read_dword_far(p) (*(p))
/** @brief Dereference the supplied pointer in ordinary host memory. @param p Pointer to a value of the required type. */
#define pgm_read_float_far(p) (*(p))
/** @brief Dereference the supplied pointer in ordinary host memory. @param p Pointer to a value of the required type. */
#define pgm_read_ptr_far(p) (*(p))
/** @brief Dereference the supplied pointer in ordinary host memory. @param p Pointer to a value of the required type. */
#define pgm_read_byte(p) (*(p))
/** @brief Dereference the supplied pointer in ordinary host memory. @param p Pointer to a value of the required type. */
#define pgm_read_word(p) (*(p))
/** @brief Dereference the supplied pointer in ordinary host memory. @param p Pointer to a value of the required type. */
#define pgm_read_dword(p) (*(p))
/** @brief Dereference the supplied pointer in ordinary host memory. @param p Pointer to a value of the required type. */
#define pgm_read_float(p) (*(p))
/** @brief Dereference the supplied pointer in ordinary host memory. @param p Pointer to a value of the required type. */
#define pgm_read_ptr(p) (*(p))

/** @brief Use the supplied expression directly as the host address. @param var String or address expression, passed through unchanged. */
#define pgm_get_far_address(var) (var)

/** @brief Use host memccpy() with an ordinary memory operand. */
#define memccpy_P memccpy
/** @brief Use host memchr() with an ordinary memory operand. */
#define memchr_P memchr
/** @brief Use host memcmp() with an ordinary memory operand. */
#define memcmp_P memcmp
/** @brief Use host memcmp() with an ordinary memory operand. */
#define memcmp_PF memcmp
/** @brief Use host memcpy() with an ordinary memory operand. */
#define memcpy_P memcpy
/** @brief Use host memcpy() with an ordinary memory operand. */
#define memcpy_PF memcpy
/** @brief Use host memmem() with an ordinary memory operand. */
#define memmem_P memmem
/** @brief Use host memrchr() with an ordinary memory operand. */
#define memrchr_P memrchr
/** @brief Use host strcasecmp() with an ordinary memory operand. */
#define strcasecmp_P strcasecmp
/** @brief Use host strcasecmp() with an ordinary memory operand. */
#define strcasecmp_PF strcasecmp
/** @brief Use host strcasestr() with an ordinary memory operand. */
#define strcasestr_P strcasestr
/** @brief Use host strcat() with an ordinary memory operand. */
#define strcat_P strcat
/** @brief Use host strcat() with an ordinary memory operand. */
#define strcat_PF strcat
/** @brief Use host strchr() with an ordinary memory operand. */
#define strchr_P strchr
/** @brief Use host strchrnul() with an ordinary memory operand. */
#define strchrnul_P strchrnul
/** @brief Use host strcmp() with an ordinary memory operand. */
#define strcmp_P strcmp
/** @brief Use host strcmp() with an ordinary memory operand. */
#define strcmp_PF strcmp
/** @brief Use host strcpy() with an ordinary memory operand. */
#define strcpy_P strcpy
/** @brief Use host strcpy() with an ordinary memory operand. */
#define strcpy_PF strcpy
/** @brief Use host strcspn() with an ordinary memory operand. */
#define strcspn_P strcspn
/** @brief Use host strlcat() with an ordinary memory operand. */
#define strlcat_P strlcat
/** @brief Use host strlcat() with an ordinary memory operand. */
#define strlcat_PF strlcat
/** @brief Use host strlcpy() with an ordinary memory operand. */
#define strlcpy_P strlcpy
/** @brief Use host strlcpy() with an ordinary memory operand. */
#define strlcpy_PF strlcpy
/** @brief Use host strlen() with an ordinary memory operand. */
#define strlen_P strlen
/** @brief Use host strlen() with an ordinary memory operand. */
#define strlen_PF strlen
/** @brief Use host strncasecmp() with an ordinary memory operand. */
#define strncasecmp_P strncasecmp
/** @brief Use host strncasecmp() with an ordinary memory operand. */
#define strncasecmp_PF strncasecmp
/** @brief Use host strncat() with an ordinary memory operand. */
#define strncat_P strncat
/** @brief Use host strncat() with an ordinary memory operand. */
#define strncat_PF strncat
/** @brief Use host strncmp() with an ordinary memory operand. */
#define strncmp_P strncmp
/** @brief Use host strncmp() with an ordinary memory operand. */
#define strncmp_PF strncmp
/** @brief Use host strncpy() with an ordinary memory operand. */
#define strncpy_P strncpy
/** @brief Use host strncpy() with an ordinary memory operand. */
#define strncpy_PF strncpy
/** @brief Use host strnlen() with an ordinary memory operand. */
#define strnlen_P strnlen
/** @brief Use host strnlen() with an ordinary memory operand. */
#define strnlen_PF strnlen
/** @brief Use host strpbrk() with an ordinary memory operand. */
#define strpbrk_P strpbrk
/** @brief Use host strrchr() with an ordinary memory operand. */
#define strrchr_P strrchr
/** @brief Use host strsep() with an ordinary memory operand. */
#define strsep_P strsep
/** @brief Use host strspn() with an ordinary memory operand. */
#define strspn_P strspn
/** @brief Use host strstr() with an ordinary memory operand. */
#define strstr_P strstr
/** @brief Use host strstr() with an ordinary memory operand. */
#define strstr_PF strstr
/** @brief Use host strtok() with an ordinary memory operand. */
#define strtok_P strtok
/** @brief Use host strtok_r() with an ordinary memory operand. */
#define strtok_rP strtok_r
#endif

#endif
