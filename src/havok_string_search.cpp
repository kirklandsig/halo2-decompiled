// @flags /O2 /GL-
// Havok searches for the last occurrence of a character in a string. The search includes
// the terminating null character and returns a null pointer if the character is absent.

#include <string.h>
#include "havok_string_operations.h"

// @retail 0x2d8da0
char *__cdecl havok_string_find_last_character(char const *string, int character)
{
	return strrchr(string, character);
}
