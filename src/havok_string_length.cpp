// @flags /O2 /GL-
// The out-of-line C++ string-length wrapper.
#include <string.h>
#include "string_helpers_2d8c90.h"

// Returns the length of a string.
// @retail 0x2d8d80
unsigned int __cdecl havok_string_get_length(char const *string)
{
	return strlen(string);
}
