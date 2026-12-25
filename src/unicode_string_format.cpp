// Formats text into a buffer of 256 wide characters.

#include "base_definitions.h"
#include <stdarg.h>
#include <stdio.h>
#include <wchar.h>
#include "unicode_string_format.h"

// @flags /O2 /Gr

// Writes at most 255 characters of formatted text and returns the buffer. The buffer must hold 256
// characters, because its last one is always set to 0.
// @retail 0x1630e0
word *unicode_string_format(word *buffer, const word *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	_vsnwprintf((wchar_t *)buffer, 0xff, (const wchar_t *)format, arguments);
	va_end(arguments);

	buffer[0xff] = 0;
	return buffer;
}
