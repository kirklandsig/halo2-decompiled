// @flags /O2 /Gr /arch:SSE
/* Converts UTF-16 text to UTF-8 one code unit at a time. */

#include "utf8_string.h"
#include "unicode_strings.h"

// Converts a zero-terminated UTF-16 string to UTF-8 one code unit at a time. Each half of a surrogate pair
// produces its own three bytes. If the buffer fills, the terminator replaces the last byte, even in the
// middle of an encoded character.
// @retail 0x140650
void utf16_string_to_utf8_string(const word *source, char *destination, long destination_size)
{
	long destination_index = 0;

	for (long i = 0; source[i]; i++)
	{
		dword character = source[i];
		long remaining = destination_size - destination_index;
		long length = utf8_encode_character(character, (byte *)destination + destination_index, remaining);

		destination_index += length <= remaining ? length : remaining;
	}

	if (destination_index < destination_size)
		destination[destination_index] = 0;
	else if (destination_index > 0)
		destination[destination_index - 1] = 0;
}
