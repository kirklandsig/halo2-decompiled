// @flags /O2 /GL-
// Havok (third-party physics library): copies at most a given number of
// characters, when there is room for any.
#include <string.h>
#include "havok_string_operations.h"

// Copies at most the given number of characters; does nothing when that is 0.
// @retail 0x2d8d60
void __cdecl havok_string_copy_bounded(char *destination, char const *source, unsigned int count)
{
	if (count)
	{
		strncpy(destination, source, count);
	}
}
