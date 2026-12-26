/* Formats text into a buffer of a fixed size. */

#ifndef UNICODE_STRING_FORMAT_H
#define UNICODE_STRING_FORMAT_H

#include "base_definitions.h"

/* the characters that the buffer must have room for */
enum { k_formatted_string_capacity = 0x100 };

/* Write up to k_formatted_string_capacity - 1 words and return the buffer.
   Always clear the last slot in the buffer, even when the text is shorter. */
word *__cdecl unicode_string_format(word *buffer, const word *format, ...);

#endif
