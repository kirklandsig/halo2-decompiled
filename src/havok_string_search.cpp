// @flags /O2 /GL-
// Havok (third-party physics library): the last place a character appears in
// a string, through the C library.
#include <string.h>
#include "havok_string_operations.h"

// Returns the last place a character appears in a string, or null.
// @retail 0x2d8da0
char *__cdecl havok_string_find_last_character(char const *string, int character)
{
	return strrchr(string, character);
}
