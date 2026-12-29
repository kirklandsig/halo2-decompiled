// @flags /O2 /GL-
// The physics library searches for the last occurrence of a character in a string. The search
// includes the terminating null character and returns a null pointer if the character is absent.

#include <string.h>
#include "physlib_string_operations.h"

// @retail 0x2d8da0
char *__cdecl physlib_string_find_last_character(char const *string, int character)
{
	return strrchr(string, character);
}
