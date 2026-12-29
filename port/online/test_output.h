/* The system link and full house tests run selected parts with printf
   redirected to keep_what_is_said. Clear said[0] before the next case. */
#ifndef PORT_ONLINE_TEST_OUTPUT_H
#define PORT_ONLINE_TEST_OUTPUT_H

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* The compiler layer declares this under Microsoft's name alone. */
extern "C" int __cdecl vsnprintf(char *text, size_t size, const char *format, va_list values);

/* what the parts print is kept, and searched by the checks below */
static char said[0x4000];

static int __cdecl keep_what_is_said(const char *format, ...)
{
	size_t length = strlen(said);
	va_list values;
	va_start(values, format);
	int count = vsnprintf(said + length, sizeof(said) - length, format, values);
	va_end(values);
	return count;
}

#endif
