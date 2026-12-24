/* SCENARIO_SKIES.H: the scenario's sky block as read by the cluster sky lookup
   (src/structure_cluster_portals.cpp, 0x14b360) and the sky lighting query
   (src/object_surface_lighting.cpp, object_lighting_sample_sky): each entry is a tag reference whose tag
   index names a sky tag. */

#ifndef SCENARIO_SKIES_H
#define SCENARIO_SKIES_H

#include "base_definitions.h"
#include "globals.h"
#include <stddef.h>

/* one entry of the scenario's sky block: a tag reference, 8 bytes */
struct s_scenario_sky_reference
{
	byte unknown00[4];
	long sky_index;
};
typedef char assert_scenario_sky_reference_size[(sizeof(s_scenario_sky_reference) == 8) ? 1 : -1];

/* the scenario (g_scenario) as the sky lookups see it: its sky block and flags */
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

/* the tag data of a scenario sky, or NULL when the index or its tag is NONE */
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
