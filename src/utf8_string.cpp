// @flags /O2 /Gr /arch:SSE
/* Converts UTF-16 text to UTF-8. The other text conversions are in unicode_strings.cpp; this one is on its
   own because the original's code needs other compiler flags. */

#include "base_definitions.h"
#include "unicode_characters.h"

long utf8_encode_character(dword value, byte *buffer, long buffer_size);

// Converts a text that ends with a zero. Each 16-bit unit is converted alone, so a surrogate pair becomes two
// sequences of three bytes. destination_size is in bytes. A text that does not fit is cut, even inside a
// character, and still ends with a zero.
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
