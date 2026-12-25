// @flags /O2 /Gr
/* Appending to a string in a buffer of 0x100 characters. */

#include "base_definitions.h"
#include <string.h>
#include "string_append.h"

/* Appends suffix to a string in a buffer of 0x100 characters and returns the string. What does not fit is cut
   off, and the string always stays terminated. */
// @retail 0x122810
char *string_append_suffix(char *string, const char *suffix)
{
	const char *cursor = string;
	dword length;

	for (length = 0; length < 0x100; length++)
	{
		if (!*cursor++)
		{
			break;
		}
	}
	strncpy(string + length, suffix, 0x100 - length);
	string[0xff] = 0;
	return string;
}
