// @flags /O2 /Gr
/* Finds a recorded animation of the scenario by its name. A command script names the recording it plays,
   and recorded_animation_start needs the index. */

#include "base_definitions.h"
#include "layout_checks.h"
#include "recorded_animation_lookup.h"
#include "string_compare_ignore_case.h"

// Returns the index of the first entry with the name, or NONE. Upper and lower case count as the same.
// @retail 0x2c0bf0
short recorded_animation_find_by_name(s_scenario_recordings_view const *scenario, char const *name)
{
	short result = NONE;

	for (short i = 0; i < scenario->recorded_animation_count; i++)
	{
		s_scenario_recorded_animation const *entry = &scenario->unit_recordings[i];

		if (!string_compare_ignore_case(entry->name, name))
		{
			result = i;
			break;
		}
	}
	return result;
}
