// @flags /O2 /GL-
// Havok (third-party physics library): formatting into a buffer of a given
// size, through the C library.
#include <stdio.h>
#include "havok_string_operations.h"

// Formats text into a buffer of a given size from a list of arguments.
// @retail 0x2d8c90
int __cdecl havok_string_format_argument_list(char *buffer, unsigned int count, char const *format, va_list arguments)
{
	return _vsnprintf(buffer, count, format, arguments);
}

// Formats text into a buffer of a given size.
// @retail 0x2d8ca0
int __cdecl havok_string_format_with_limit(char *buffer, unsigned int count, char const *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	return _vsnprintf(buffer, count, format, arguments);
}
