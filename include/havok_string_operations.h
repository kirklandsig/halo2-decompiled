// Havok wraps the C library routines it uses to format text, search strings and move bytes.

#ifndef HAVOK_STRING_OPERATIONS_H
#define HAVOK_STRING_OPERATIONS_H
#include <stdarg.h>

// Both formatters take the buffer size in bytes. The first accepts an existing argument list.
int __cdecl havok_string_format_argument_list(char *buffer, unsigned int count, char const *format, va_list arguments);
int __cdecl havok_string_format_with_limit(char *buffer, unsigned int count, char const *format, ...);

// A source of count characters or more leaves the copy without a terminator. A zero count does nothing.
void __cdecl havok_string_copy_bounded(char *destination, char const *source, unsigned int count);

// Havok calls the C library through this out-of-line length routine.
unsigned int __cdecl havok_string_get_length(char const *string);

// The search returns null if the character is absent.
char *__cdecl havok_string_find_last_character(char const *string, int character);

// The source and destination may overlap.
void __cdecl havok_memory_move_bytes(void *destination, void const *source, unsigned int count);

#endif
