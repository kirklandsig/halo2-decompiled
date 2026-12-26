/* Formats text into a buffer of a fixed size. */

#ifndef UNICODE_STRING_FORMAT_H
#define UNICODE_STRING_FORMAT_H

#include "base_definitions.h"

/* the characters that the buffer must have room for */
enum { k_formatted_string_capacity = 0x100 };

/* Writes formatted text and returns the buffer. What does not fit is cut off, and the last character is always set
   to 0. */
word *__cdecl unicode_string_format(word *buffer, const word *format, ...);

#endif
