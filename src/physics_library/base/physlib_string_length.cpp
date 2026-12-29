// @flags /O2 /GL-
// The physics library measures string length in bytes up to the first zero byte.
#include <string.h>
#include "physlib_string_operations.h"

// @retail 0x2d8d80
unsigned int __cdecl physlib_string_get_length(char const *string)
{
	return strlen(string);
}
