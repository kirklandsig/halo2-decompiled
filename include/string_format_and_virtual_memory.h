/* Formats text into buffers of limited size, gives the allocators whole pages of memory from the system,
   and turns the console's language setting into the game's own language number. */

#ifndef STRING_FORMAT_AND_VIRTUAL_MEMORY_H
#define STRING_FORMAT_AND_VIRTUAL_MEMORY_H

/* Formats text into a buffer of the given size and always ends it with a zero. */
char *__cdecl string_format_bounded(char *buffer, long maximum_count, const char *format, ...);

/* Appends formatted text to the string in a buffer. maximum_count is the size of the whole buffer. */
char *__cdecl string_append_formatted(char *buffer, long maximum_count, const char *format, ...);

/* Ignores its argument and returns 0. It stands in callback tables where nothing is to be done. */
long __stdcall callback_return_zero(long unused);

extern const void *g_null_memory_allocator;

#endif
