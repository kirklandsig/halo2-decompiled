// @flags /O2 /Gr
/* Comparing strings without regard to case. */

#include "base_definitions.h"
#include <wctype.h>
#include "string_compare_ignore_case.h"

// Returns -1, 0 or 1 according as first sorts before, equals or follows second, ignoring case.
// The first string is read at a fixed offset from the second to match the original's code.
// @retail 0x11c920
int string_compare_ignore_case(char const *first, char const *second)
{
	int first_character = towlower(*first);
	int second_character = towlower(*second);
	if (first_character)
	{
		dword offset = (dword)first - (dword)second;
		do
		{
			if (!second_character)
				return first_character != 0;
			if (first_character != second_character)
				return first_character > second_character ? 1 : -1;
			++second;
			first_character = towlower(*(char const *)((dword)second + offset));
			second_character = towlower(*second);
		}
		while (first_character);
	}
	return second_character ? -1 : 0;
}
