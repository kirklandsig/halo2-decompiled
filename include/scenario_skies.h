/* The scenario stores a sky tag reference for each sky. Both cluster_get_sky and
   object_lighting_sample_sky use this block. */

#ifndef SCENARIO_SKIES_H
#define SCENARIO_SKIES_H

#include "base_definitions.h"
#include "globals.h"
#include <stddef.h>

/* Each sky reference occupies eight bytes. */
struct s_scenario_sky_reference
{
	byte unknown00[4];
	long sky_index;
};
typedef char assert_scenario_sky_reference_size[(sizeof(s_scenario_sky_reference) == 8) ? 1 : -1];

struct s_scenario_skies_view
{
	byte unknown00[8];
	long sky_count;
	s_scenario_sky_reference *skies;
	byte unknown10[2];
	byte flags;
};
typedef char assert_scenario_skies_view_count[(offsetof(s_scenario_skies_view, sky_count) == 8) ? 1 : -1];
typedef char assert_scenario_skies_view_flags[(offsetof(s_scenario_skies_view, flags) == 0x12) ? 1 : -1];

/* Return NULL for an out-of-range sky index or a sky with no tag. */
__forceinline byte *sky_surface_data(short index)
{
	s_scenario_skies_view *scenario = (s_scenario_skies_view *)g_scenario;
	long tag_index = NONE;
	if (index >= 0)
	{
		long count = scenario->sky_count;
		if (index < count)
			tag_index = scenario->skies[index].sky_index;
	}
	byte *result = NULL;
	if (tag_index != NONE)
		result = g_tag_instances[tag_index & 0xffff].bytes;
	return result;
}

#endif
