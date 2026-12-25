// @flags /O2 /Gr
/* The length of a string in a buffer of known size, which may lack the ending zero. */

#include "base_definitions.h"
#include "string_length_limited.h"

// Returns the length of a string, looking at no more than size characters.
// @retail 0x11c9a0
unsigned long string_length_limited(char const *string, unsigned long size)
{
	unsigned long length;
	for (length = 0; length < size && *string++ != 0; length++)
		;
	return length;
}
