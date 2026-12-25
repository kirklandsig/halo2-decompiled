/* Formats text into a buffer of 256 wide characters. */

#ifndef UNICODE_STRING_FORMAT_H
#define UNICODE_STRING_FORMAT_H

#include "base_definitions.h"

/* Writes at most 255 characters of formatted text and returns the buffer. The buffer must hold 256
   characters, because its last one is always set to 0. */
word *__cdecl unicode_string_format(word *buffer, const word *format, ...);

#endif
