// @flags /O2 /GL-
// The physics library formats strings and compares text without regard to the case of ASCII letters.
#include <stdarg.h>
#include <stdio.h>

// Writes the formatted text and returns the number of bytes before the terminator,
// or a negative value if vsprintf fails.
// The caller must provide enough space for the entire result and its terminating zero.
// @retail 0x2d8cc0
int __cdecl physlib_string_format(char *buffer, char const *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	return vsprintf(buffer, format, arguments);
}

static inline char lower_ascii(char c)
{
	if (c >= 'A' && c <= 'Z')
	{
		return c + ('a' - 'A');
	}
	return c;
}

// Compares two strings without regard to ASCII letter case.
// Returns -1, 0 or 1 when the left string sorts before, matches or sorts after the right string.
// @retail 0x2d8ce0
int __cdecl physlib_string_compare_ignore_case(char const *left, char const *right)
{
	for (int i = 0; left[i] != 0 || right[i] != 0; i++)
	{
		if (lower_ascii(left[i]) < lower_ascii(right[i]))
		{
			return -1;
		}
		if (lower_ascii(left[i]) > lower_ascii(right[i]))
		{
			return 1;
		}
	}
	return 0;
}
