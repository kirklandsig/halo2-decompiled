// Formats text into a buffer of a fixed size.

#include "base_definitions.h"
#include <stdarg.h>
#include <stdio.h>
#include <wchar.h>
#include "unicode_string_format.h"

// @flags /O2 /Gr

// Writes formatted text and returns the buffer. What does not fit is cut off, and the last character is always set
// to 0.
// @retail 0x1630e0
word *unicode_string_format(word *buffer, const word *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	_vsnwprintf((wchar_t *)buffer, k_formatted_string_capacity - 1, (const wchar_t *)format, arguments);
	va_end(arguments);

	buffer[k_formatted_string_capacity - 1] = 0;
	return buffer;
}
