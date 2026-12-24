// @flags /O2 /GL-
// Havok limits formatted output to a byte count supplied by the caller.
// If the output fills the buffer, it can lack a terminating zero.
#include <stdio.h>
#include "havok_string_operations.h"

// @retail 0x2d8c90
int __cdecl havok_string_format_argument_list(char *buffer, unsigned int count, char const *format, va_list arguments)
{
	return _vsnprintf(buffer, count, format, arguments);
}

// @retail 0x2d8ca0
int __cdecl havok_string_format_with_limit(char *buffer, unsigned int count, char const *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	return _vsnprintf(buffer, count, format, arguments);
}
