// @flags /O2 /Gr
/* Finds where a point lies in the loaded structure BSP, the level's geometry: its leaf in the BSP tree and
   the cluster (region of the level) that owns that leaf. It also forgets the scenario and the structure when
   the map is disposed of. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_queries.h"
#include "structure_location.h"
#include "structure_geometry.h"
#include "structure_cluster_portals.h"
#include "breakable_surface_groups.h"
#include "map_tags_and_load_progress.h"

// g_structure_collision_bsp and g_structure_bsp3d point at the same collision BSP.
s_bsp3d *g_structure_bsp3d;

extern long g_loaded_scenario_datum;

// Disposes of the loaded map and clears what pointed into it: the scenario, the globals and the structure.
// @retail 0x11be50
void scenario_release_and_structure(void)
{
	cache_files_dispose_map();
	g_loaded_scenario_datum = NONE;
	g_scenario = NULL;
	g_globals_tag = NULL;
	g_scenario_loaded_structure = NONE;
	g_loaded_level_section = NULL;
	g_level_baked_lighting = NULL;
	g_structure_collision_bsp = NULL;
	g_structure_bsp3d = NULL;
}

// Fills in a location with the leaf, its cluster and the current BSP index. When the leaf is NONE,
// the cluster is NONE but the location still gets the current BSP index.
// @retail 0x11be90
void location_from_leaf(s_location *location, long leaf_index)
{
	location->leaf_index = leaf_index;
	// This is structure_leaf_cluster_get written out, here and in location_find_for_position. That keeps the
	// leaf test inline.
	location->cluster_index = leaf_index != NONE ? g_loaded_level_section->leaves[leaf_index].cluster_index : NONE;
	location->bsp_index = g_scenario_loaded_structure;
}

// Fills in a location with the leaf and cluster that a point lies in, both NONE outside the structure or
// while none is loaded.
// @retail 0x11bed0
void location_find_for_position(s_location *location, point3f const *point)
{
	if (g_scenario_loaded_structure == NONE)
	{
		location->leaf_index = NONE;
		location->cluster_index = NONE;
	}
	else
	{
		long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0 /* root */, (point3f *)point);
		location->leaf_index = leaf_index;
		location->cluster_index = leaf_index != NONE ? g_loaded_level_section->leaves[leaf_index].cluster_index : NONE;
	}
	location->bsp_index = g_scenario_loaded_structure;
}
