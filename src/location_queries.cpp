// @flags /O2 /arch:SSE /Gr
/* The game uses structure clusters to check visibility, hearing conditions and submersion.
   These queries also help place points inside the structure and find named scenario objects. */

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include "location_zones.h"
#include <string.h>
#include "structure_location.h"
#include "structure_cluster_portals.h"

enum
{
	k_point_raise_maximum_attempts = 150,
	k_scenario_object_name_length = 0x20
};

#define k_point_raise_step_z 0.05f
#define k_cluster_environment_hard_to_see_flag 1

// Raise the point in place by up to 150 steps of 0.05 world units to find a leaf.
// The result is true only if the original point was already inside the structure.
// @retail 0x11bf90
long point_raise_into_structure(long object_index, point3f *point)
{
	short attempts = 0;
	while (bsp3d_find_leaf(g_structure_bsp3d, 0, point) == NONE && attempts++ < k_point_raise_maximum_attempts)
		point->z += k_point_raise_step_z;
	return attempts == 0;
}

struct s_cluster_environment_entry
{
	byte unknown00[0x24];
	long tag_index;
	byte unknown28[0x64 - 0x28];
};

// Bit 0 of the cluster's environment tag marks poor visibility. If either end of a sound path
// has this flag, actor_rate_audibility cuts the actor's hearing range to a quarter.
// @retail 0x11bf30
bool location_is_hard_to_see_in(s_location const *location)
{
	s_location_zone_bsp *bsp = (s_location_zone_bsp *)g_loaded_level_section;
	s_level_cluster *cluster = &bsp->clusters[location->cluster_index];
	bool result = false;
	if (cluster->sound_index != NONE && cluster->sound_index < bsp->sound_count)
	{
		s_cluster_environment_entry *entry = (s_cluster_environment_entry *)bsp->sounds + cluster->sound_index;
		if (entry->tag_index != NONE)
			result = (*g_tag_instances[entry->tag_index & 0xffff].bytes & k_cluster_environment_hard_to_see_flag) != 0;
	}
	return result;
}

struct s_scenario_name_entry
{
	char name[k_scenario_object_name_length];
	long value;
};

struct s_scenario_name_table
{
	byte unknown00[0x48];
	long count;
	s_scenario_name_entry *entries;
};

// Return the first case-sensitive match in the scenario's object names, or NONE.
// @retail 0x11c0b0
short scenario_find_object_name(char const *name, s_scenario_name_table *table)
{
	s_scenario_name_entry *entries;
	for (short i = 0; i < table->count; i++)
	{
		entries = table->entries;
		if (!strcmp(entries[i].name, name))
			return i;
	}
	return NONE;
}

// The local players' cluster mask controls visibility for nondeterministic effects.
__declspec(noinline)
// @retail 0x11c050
bool location_is_locally_visible(s_location const *location)
{
	long cluster_index = location->cluster_index;

	return (g_current_game->locally_visible_clusters[cluster_index >> 5] & (1 << (cluster_index & 31))) != 0;
}

// Deterministic effects use the combined mask of clusters visible to any player in the game.
__declspec(noinline)
// @retail 0x11c080
bool location_is_visible_to_players(s_location const *location)
{
	long cluster_index = location->cluster_index;

	return (g_current_game->visible_clusters[cluster_index >> 5] & (1 << (cluster_index & 31))) != 0;
}

/* Some callers use location_point_in_zone_inline directly to match the original's code. */
__declspec(noinline) bool location_point_is_submerged(s_location const *location, point3f const *point, short *zone_index);

// A submerged point can supply the surface material for footsteps and impacts through zone_index.
// @retail 0x11c120
bool location_point_is_submerged(s_location const *location, point3f const *point, short *zone_index)
{
	return location_point_in_zone_inline(location, point, zone_index);
}
