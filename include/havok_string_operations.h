/* Havok wraps the C library routines it uses to format text, search strings and move bytes. */

#ifndef HAVOK_STRING_OPERATIONS_H
#define HAVOK_STRING_OPERATIONS_H

#include <stdarg.h>

/* Both formatters return the formatted length, or a negative value on overflow. If the output
   fills all count bytes there is no terminating zero. */
int __cdecl havok_string_format_argument_list(char *buffer, unsigned int count, char const *format, va_list arguments);
int __cdecl havok_string_format_with_limit(char *buffer, unsigned int count, char const *format, ...);

/* Copies count bytes, padding short strings with zeros. If the source has at least count
   bytes before its terminating zero, the copy has no terminator.
   A zero count leaves destination untouched. */
void __cdecl havok_string_copy_bounded(char *destination, char const *source, unsigned int count);

/* The length counts bytes before the first zero byte. */
unsigned int __cdecl havok_string_get_length(char const *string);

/* Searches through the terminating zero and returns the last match or null. */
char *__cdecl havok_string_find_last_character(char const *string, int character);

/* Copies count bytes from source to destination. The two regions may overlap. */
void __cdecl havok_memory_move_bytes(void *destination, void const *source, unsigned int count);

#endif
