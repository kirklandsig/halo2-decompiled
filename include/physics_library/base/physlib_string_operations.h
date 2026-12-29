/* The physics library wraps the C library routines it uses to format text, search strings and move bytes. */

#ifndef PHYSLIB_STRING_OPERATIONS_H
#define PHYSLIB_STRING_OPERATIONS_H

#include <stdarg.h>

/* Both functions write formatted text to buffer, at most count bytes.
   They return the formatted length, or a negative value on overflow. If the output
   fills all count bytes there is no terminating zero. */
int __cdecl physlib_string_format_argument_list(char *buffer, unsigned int count, char const *format,
	va_list arguments);
int __cdecl physlib_string_format_with_limit(char *buffer, unsigned int count, char const *format, ...);

/* Copies count bytes, padding short strings with zeros. If the source has at least count
   bytes before its terminating zero, the copy has no terminator.
   A zero count leaves destination untouched. */
void __cdecl physlib_string_copy_bounded(char *destination, char const *source, unsigned int count);

/* The length counts bytes before the first zero byte. */
unsigned int __cdecl physlib_string_get_length(char const *string);

/* Returns a pointer to the last occurrence of the character in the string, or null if there is none.
   The search includes the terminating zero. */
char *__cdecl physlib_string_find_last_character(char const *string, int character);

/* Copies count bytes from source to destination. The two regions may overlap. */
void __cdecl physlib_memory_move_bytes(void *destination, void const *source, unsigned int count);

#endif
