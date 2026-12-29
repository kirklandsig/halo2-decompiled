// @flags /O2 /arch:SSE /Gr
/* These queries check visibility, hearing conditions and submersion in a level's clusters.
   A cluster is a division of the level's structure. point_raise_into_structure moves a point up
   to bring it inside the structure. scenario_find_object_name is not about locations. It looks up a name in the
   scenario's object name table. */

#include "sound_permutation_timing.h"
#include "sound_portal_paths.h"
#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include "location_zones.h"
#include "location_queries.h"
#include "scenario_named_objects.h"
#include "layout_checks.h"
#include "bit_vector.h"
#include "looping_sounds.h"
#include <string.h>
#include "structure_location.h"
#include "structure_cluster_portals.h"

enum
{
	k_point_raise_maximum_attempts = 150
};

#define k_point_raise_step_z 0.05f

// Raises the point in place if necessary and returns true only if it was already inside the structure.
// Tries up to 150 steps of 0.05 world units to find a leaf, a piece of the space inside the structure.
// Each search starts at node zero, the root of the tree.
// @retail 0x11bf90
long point_raise_into_structure(long object_index, point3f *point)
{
	short attempts = 0;
	while (bsp3d_find_leaf(g_structure_bsp3d, 0, point) == NONE && attempts++ < k_point_raise_maximum_attempts)
		point->z += k_point_raise_step_z;
	return attempts == 0;
}

// The low byte of s_looping_sound_tag::flags in looping_sounds.h. Reading only that byte matches the original's code.
struct s_looping_sound_tag_flags
{
	byte flags;
};

// Returns whether the cluster's background sound loop marks poor visibility. The cluster index must be valid.
// At either end of a sound path poor visibility cuts the hearing range in actor_rate_audibility to a quarter.
// @retail 0x11bf30
bool location_is_hard_to_see_in(s_location const *location)
{
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	s_level_cluster *cluster = &bsp->clusters[location->cluster_index];
	bool result = false;
	if (cluster->sound_index != NONE && cluster->sound_index < bsp->background_sound_count)
	{
		s_loop_path_sound *entry = bsp->background_sounds + cluster->sound_index;
		if (entry->tag != NONE)
			result = (((s_looping_sound_tag_flags const *)
				g_tag_instances[entry->tag & k_tag_index_mask].bytes)->flags &
				_looping_sound_hard_to_see_flag) != 0;
	}
	return result;
}

// Returns the position of the first case-sensitive match in the scenario's object name table, or NONE.
// The matching entry's placement_index identifies the placement within its object type.
// A name can match even when its placement_index is NONE.
// @retail 0x11c0b0
short scenario_find_object_name(char const *name, s_scenario_name_table *table)
{
	s_scenario_object_name *entries;
	for (short i = 0; i < table->object_name_count; i++)
	{
		entries = table->object_names;
		if (!strcmp(entries[i].name, name))
			return i;
	}
	return NONE;
}

// Returns true if the local visibility mask includes the location's cluster. The index must be valid.
// The mask covers local players or the menu camera and can also include the scripted camera.
// Effects that can differ between machines use this test.
__declspec(noinline)
// @retail 0x11c050
bool location_is_locally_visible(s_location const *location)
{
	long cluster_index = location->cluster_index;

	return bit_vector_test(g_current_game->locally_visible_clusters, cluster_index);
}

// Returns true if the shared visibility mask includes the location's cluster. The index must be valid.
// The mask covers all players or the menu camera and can also include the scripted camera.
// Deterministic effects, which are the same on every machine, use this test.
__declspec(noinline)
// @retail 0x11c080
bool location_is_visible_to_players(s_location const *location)
{
	long cluster_index = location->cluster_index;

	return bit_vector_test(g_current_game->visible_clusters, cluster_index);
}

/* Returns true if the point is submerged in its cluster's fog zone.
   Actors and effects also use location_point_in_zone_inline directly to match the original's code. */
__declspec(noinline) bool location_point_is_submerged(
	s_location const *location, point3f const *point, short *material_type);

// Tests whether a point is submerged in its cluster.
// On success the optional output receives the fog plane's material type for footsteps and impacts.
// @retail 0x11c120
bool location_point_is_submerged(s_location const *location, point3f const *point, short *material_type)
{
	return location_point_in_zone_inline(location, point, material_type);
}
