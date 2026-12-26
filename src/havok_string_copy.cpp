// @flags /O2 /GL-
// Havok copies text into a fixed number of bytes and pads short strings with zeros.
#include <string.h>
#include "havok_string_operations.h"

// Copy count bytes into the destination, padding a short string with zeros.
// A zero count leaves the destination untouched. If the source has at least count bytes
// before its terminating zero, the copy has no terminator.
// @retail 0x2d8d60
void __cdecl havok_string_copy_bounded(char *destination, char const *source, unsigned int count)
{
	if (count)
	{
		strncpy(destination, source, count);
	}
}
