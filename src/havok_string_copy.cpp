// @flags /O2 /GL-
// Havok copies text into a fixed number of bytes and pads short strings with zeros.
#include <string.h>
#include "havok_string_operations.h"

// A zero count leaves the destination untouched. A source of count bytes or more leaves no terminator.
// @retail 0x2d8d60
void __cdecl havok_string_copy_bounded(char *destination, char const *source, unsigned int count)
{
	if (count)
	{
		strncpy(destination, source, count);
	}
}
