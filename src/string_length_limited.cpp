// @flags /O2 /Gr
/* STRING_LENGTH_LIMITED.CPP: the bounded string length of string_compare_ignore_case (the callers in
   other files, such as src/game_engine_state_sync.cpp, have it inlined) */

#include "base_definitions.h"

// Returns the length of a string, looking at no more than the given number of characters.
// @retail 0x11c9a0
unsigned long string_length_limited(char const *string, unsigned long size)
{
	unsigned long length;
	for (length = 0; length < size && *string++ != 0; length++)
		;
	return length;
}
