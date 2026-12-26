// @flags /O2 /Gr
/* Finds a recorded animation of the scenario by its name. A command script names the recording it plays,
   and recorded_animation_start needs the index. */

#include "base_definitions.h"
#include "layout_checks.h"
#include "recorded_animation_lookup.h"
#include "string_compare_ignore_case.h"

#define k_recorded_animation_name_length 0x20

// recorded_animation_start reads the version, duration and control stream after the name.
struct s_recorded_animation_entry
{
	char name[k_recorded_animation_name_length];
	byte unknown20[0x34 - k_recorded_animation_name_length];
};
CHECK_SIZE(s_recorded_animation_entry, 0x34);

struct s_scenario_recordings_view
{
	byte unknown000[0x110];
	long count;
	s_recorded_animation_entry *entries;
};
CHECK_OFFSET(s_scenario_recordings_view, entries, 0x114);

// Returns the index of the first entry with the name, or NONE. Upper and lower case count as the same.
// @retail 0x2c0bf0
short recorded_animation_find_by_name(s_scenario_recordings_view const *scenario, char const *name)
{
	short result = NONE;

	for (short i = 0; i < scenario->count; i++)
	{
		s_recorded_animation_entry const *entry = &scenario->entries[i];

		if (!string_compare_ignore_case(entry->name, name))
		{
			result = i;
			break;
		}
	}
	return result;
}
