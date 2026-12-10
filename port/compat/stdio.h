/* port/compat/stdio.h: the host's <stdio.h>, plus the two formatted-print
   calls the game makes under Microsoft's names: _vsnprintf for narrow text
   and _vsnwprintf for wide (16-bit) text. The game passes a buffer, the
   most characters to write, a format and an argument list, and in two places
   returns the int result. The port's runtime defines them on top of the
   host's vsnprintf. */

#ifndef PORT_STDIO_H
#define PORT_STDIO_H

#include_next <stdio.h>
#include <stdarg.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif
int _vsnprintf(char *buffer, size_t count, const char *format, va_list arguments);
int _vsnwprintf(wchar_t *buffer, size_t count, const wchar_t *format, va_list arguments);
#ifdef __cplusplus
}
#endif

#endif /* PORT_STDIO_H */
