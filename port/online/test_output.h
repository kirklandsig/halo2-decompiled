/* Keeps what a tested part prints, so that a check can search it.
   system_link_game_parts_test.cpp and full_house_plans_test.cpp include parts
   of the system link and full house tests with printf defined as
   keep_what_is_said. Clear said[0] before the next case. */
#ifndef PORT_ONLINE_TEST_OUTPUT_H
#define PORT_ONLINE_TEST_OUTPUT_H

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* The compiler layer declares this under Microsoft's name alone. */
extern "C" int __cdecl vsnprintf(char *text, size_t size, const char *format, va_list values);

/* The tests that include this header search said for the output they expect. */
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
