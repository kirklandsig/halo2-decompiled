// @flags /O2 /Gr
/* Appending to a string in a buffer of a fixed size. */

#include "base_definitions.h"
#include <string.h>
#include "string_append.h"

/* Appends as much of suffix as fits and returns the string. The buffer must hold k_appended_string_capacity
   characters. The last slot always gets a zero, even when the original string fills the buffer. */
// @retail 0x122810
char *string_append_suffix(char *string, const char *suffix)
{
	const char *cursor = string;
	dword length;

	for (length = 0; length < k_appended_string_capacity; length++)
	{
		if (!*cursor++)
		{
			break;
		}
	}
	strncpy(string + length, suffix, k_appended_string_capacity - length);
	string[k_appended_string_capacity - 1] = 0;
	return string;
}
