// @flags /O2 /Gr
/* Formats text into buffers of limited size. */

#include "base_definitions.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <xtl.h>
#include "string_format.h"

// Formats text into a buffer and always ends it with a zero. maximum_count includes the ending zero
// and must be at least one.
// @retail 0x11c9c0
char *string_format_bounded(char *buffer, long maximum_count, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	_vsnprintf(buffer, maximum_count - 1, format, arguments);
	buffer[maximum_count - 1] = 0;
	return buffer;
}

// Appends formatted text. The existing string, including its ending zero, must fit in maximum_count.
// @retail 0x11c9e0
char *string_append_formatted(char *buffer, long maximum_count, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	long length = (long)strlen(buffer);
	long remaining = maximum_count - length;
	char *end = buffer + length;
	_vsnprintf(end, remaining - 1, format, arguments);
	end[remaining - 1] = 0;
	return buffer;
}
