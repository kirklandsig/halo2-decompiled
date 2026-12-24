// @flags /O2 /GL-
// Format a string and compare ASCII text without regard to letter case.
#include <stdarg.h>
#include <stdio.h>

// Formats text into a buffer without checking its size.
// @retail 0x2d8cc0
int __cdecl havok_string_format(char *buffer, char const *format, ...)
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

// Compares two strings without regard to the case of ASCII letters; -1, 0 or 1.
// @retail 0x2d8ce0
int __cdecl havok_string_compare_ignore_case(char const *left, char const *right)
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
