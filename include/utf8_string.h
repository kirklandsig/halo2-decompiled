/* Converts UTF-16 text to UTF-8 one code unit at a time. */

#ifndef UTF8_STRING_H
#define UTF8_STRING_H

#include "base_definitions.h"

/* Converts a zero-terminated UTF-16 string to UTF-8. It encodes each half of a surrogate pair separately.
   destination_size counts bytes including the final zero. If the buffer fills, the zero replaces the last
   byte, even within a character. A zero size writes nothing. */
void __fastcall utf16_string_to_utf8_string(const word *source, char *destination, long destination_size);

#endif
