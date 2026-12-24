// @flags /O2 /GL-
// Havok measures string length in bytes up to the first zero byte.
#include <string.h>
#include "havok_string_operations.h"

// @retail 0x2d8d80
unsigned int __cdecl havok_string_get_length(char const *string)
{
	return strlen(string);
}
