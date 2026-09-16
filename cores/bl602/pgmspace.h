/*
 * pgmspace.h - PROGMEM / F() compatibility for BL602 Arduino core.
 *
 * BL602 executes directly from flash through XIP cache; `const` data
 * is stored in flash and readable directly. PROGMEM macros are provided
 * for Arduino sketch compatibility.
 *
 * Ported/adapted under Apache-2.0 from XEMOWO/AiWB2-BL602-Arduino-Core.
 */
#ifndef pgmspace_h
#define pgmspace_h

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define PROGMEM
#define PSTR(s) (s)
#define F(x)    (x)
#define fstring_t const char *

#define pgm_read_byte(a)      (*(const uint8_t *)(a))
#define pgm_read_word(a)      (*(const uint16_t *)(a))
#define pgm_read_dword(a)     (*(const uint32_t *)(a))
#define pgm_read_float(a)     (*(const float *)(a))
#define pgm_read_ptr(a)       (*(const void **)(a))

#define strlen_P(a)           strlen((a))
#define strcpy_P(d, s)        strcpy((d), (s))
#define strncpy_P(d, s, n)    strncpy((d), (s), (n))
#define strcmp_P(a, b)        strcmp((a), (b))
#define strncmp_P(a, b, n)    strncmp((a), (b), (n))
#define strstr_P(a, b)        strstr((a), (b))
#define strchr_P(a, b)        strchr((a), (b))
#define memcpy_P(d, s, n)     memcpy((d), (s), (n))
#define memcmp_P(a, b, n)     memcmp((a), (b), (n))

#endif /* pgmspace_h */
