// @flags /O2 /Gr
/* Finds a recorded animation of the scenario by its name. A command script names the recording it plays,
   and recorded_animation_start needs the index. */

#include "base_definitions.h"

/* one recorded animation of the scenario (0x34 bytes); only its name is read here */
struct s_named_entry
{
	char name[0x20];
	byte unknown20[0x34 - 0x20];
};

/* the scenario, of which this file reads only the block of recorded animations at +0x110 */
struct s_named_entry_owner
{
	byte unknown000[0x110];
	long count;
	s_named_entry *entries;
};

int string_compare_ignore_case(char const *s1, char const *s2);

// Returns the index of the first entry with the name, or NONE. Upper and lower case count as the same.
// @retail 0x2c0bf0
short named_entry_find(s_named_entry_owner const *owner, char const *name)
{
	short result = NONE;

	for (short i = 0; i < owner->count; i++)
	{
		s_named_entry const *entry = &owner->entries[i];

		if (!string_compare_ignore_case(entry->name, name))
		{
			result = i;
			break;
		}
	}
	return result;
}
