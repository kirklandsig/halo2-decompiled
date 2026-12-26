/* Bounded text formatting and the allocator used when storage is already in place. */

#ifndef STRING_FORMAT_AND_VIRTUAL_MEMORY_H
#define STRING_FORMAT_AND_VIRTUAL_MEMORY_H

/* Its allocation callback returns zero and its release callback does nothing. */
extern const void *g_null_memory_allocator;

/* Write formatted text and return buffer. maximum_count must include at least one byte for the final zero. */
char *__cdecl string_format_bounded(char *buffer, long maximum_count, const char *format, ...);

/* Append formatted text and return buffer. The existing string and its final zero must already fit
   in maximum_count bytes. Both formatting calls truncate to fit and zero buffer[maximum_count - 1]. */
char *__cdecl string_append_formatted(char *buffer, long maximum_count, const char *format, ...);

/* Ignores its argument and returns 0. It stands in callback tables where nothing is to be done. */
long __stdcall callback_return_zero(long unused);

#endif
