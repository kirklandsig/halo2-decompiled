/* Converts UTF-16 text to UTF-8 one code unit at a time. */

#ifndef UTF8_STRING_H
#define UTF8_STRING_H

#include "base_definitions.h"

/* Converts a text that ends with a zero. */
void __fastcall utf16_string_to_utf8_string(const word *source, char *destination, long destination_size);

#endif
