// @flags /O2 /arch:SSE /Gr
/* The game uses structure clusters to check visibility, hearing conditions and submersion.
   These queries also help place points inside the structure and find named scenario objects. */

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include "location_zones.h"
#include "location_queries.h"
#include "layout_checks.h"
#include "bit_vector.h"
#include "looping_sounds.h"
#include <string.h>
#include "structure_location.h"
#include "structure_cluster_portals.h"

enum
{
	k_point_raise_maximum_attempts = 150,
	k_scenario_object_name_length = 0x20
};

#define k_point_raise_step_z 0.05f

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
	long looping_sound_index;
	byte unknown28[0x64 - 0x28];
};
CHECK_SIZE(s_cluster_environment_entry, 0x64);
CHECK_OFFSET(s_cluster_environment_entry, looping_sound_index, 0x24);

// Only the low byte of the looping sound flags is read here.
struct s_looping_sound_tag_flags
{
	byte flags;
};

// The cluster's background loop also marks poor visibility. At either end of a sound
// path this cuts the hearing range in actor_rate_audibility to a quarter.
// @retail 0x11bf30
bool location_is_hard_to_see_in(s_location const *location)
{
	s_location_zone_bsp *bsp = (s_location_zone_bsp *)g_loaded_level_section;
	s_level_cluster *cluster = &bsp->clusters[location->cluster_index];
	bool result = false;
	if (cluster->sound_index != NONE && cluster->sound_index < bsp->sound_count)
	{
		s_cluster_environment_entry *entry = (s_cluster_environment_entry *)bsp->sounds + cluster->sound_index;
		if (entry->looping_sound_index != NONE)
			result = (((s_looping_sound_tag_flags const *)
				g_tag_instances[entry->looping_sound_index & 0xffff].bytes)->flags &
				_looping_sound_hard_to_see_flag) != 0;
	}
	return result;
}

struct s_scenario_name_entry
{
	char name[k_scenario_object_name_length];
	short type;
	short index;
};
CHECK_SIZE(s_scenario_name_entry, 0x24);

struct s_scenario_name_table
{
	byte unknown00[0x48];
	long count;
	s_scenario_name_entry *entries;
};
CHECK_OFFSET(s_scenario_name_table, entries, 0x4c);

// Return the name table position of the first case-sensitive match, or NONE.
// The entry's index identifies the placement within its object type.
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

	return bit_vector_test(g_current_game->locally_visible_clusters, cluster_index);
}

// Deterministic effects use the combined mask of clusters visible to any player in the game.
__declspec(noinline)
// @retail 0x11c080
bool location_is_visible_to_players(s_location const *location)
{
	long cluster_index = location->cluster_index;

	return bit_vector_test(g_current_game->visible_clusters, cluster_index);
}

/* Some callers use location_point_in_zone_inline directly to match the original's code. Actors and effects also call
   the inline test directly. */
__declspec(noinline) bool location_point_is_submerged(
	s_location const *location, point3f const *point, short *material_type);

// On success the optional output receives the fog plane's material type for footsteps and impacts.
// @retail 0x11c120
bool location_point_is_submerged(s_location const *location, point3f const *point, short *material_type)
{
	return location_point_in_zone_inline(location, point, material_type);
}
