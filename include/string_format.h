/* Formatting text into buffers of limited size. */

#ifndef STRING_FORMAT_H
#define STRING_FORMAT_H

/* Write formatted text and return buffer. maximum_count must include at least one byte for the final zero. */
char *__cdecl string_format_bounded(char *buffer, long maximum_count, const char *format, ...);

/* Append formatted text and return buffer. The existing string and its final zero must already fit
   in maximum_count bytes. Both formatting calls truncate to fit and zero buffer[maximum_count - 1]. */
char *__cdecl string_append_formatted(char *buffer, long maximum_count, const char *format, ...);

#endif
