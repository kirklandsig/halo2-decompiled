#ifndef HAVOK_STRING_OPERATIONS_H
#define HAVOK_STRING_OPERATIONS_H
// Havok (third-party physics library): its small wrappers of the C library's
// string and memory routines.
#include <stdarg.h>

// formats into a buffer of `count` bytes, from an argument list (0x2d8c90)
// or from the arguments that follow (0x2d8ca0)
int __cdecl havok_string_format_argument_list(char *buffer, unsigned int count, char const *format, va_list arguments);
int __cdecl havok_string_format_with_limit(char *buffer, unsigned int count, char const *format, ...);
// copies at most `count` characters, when there is room for any
void __cdecl havok_string_copy_bounded(char *destination, char const *source, unsigned int count);
// the string's length (the C++ library's, out of line; not decompiled)
unsigned int __cdecl havok_string_get_length(char const *string);
// the last place the character appears in the string, or null
char *__cdecl havok_string_find_last_character(char const *string, int character);
// copies `count` bytes, which may overlap the destination
void __cdecl havok_memory_move_bytes(void *destination, void const *source, unsigned int count);

#endif
