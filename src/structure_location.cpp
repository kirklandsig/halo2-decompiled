// @flags /O2 /Gr
/* Finds where a point lies in the loaded structure bsp, the level's geometry: its leaf and its cluster. It
   also forgets the scenario and the structure when the map is disposed of. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_queries.h"

struct s_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);

/* the collision bsp of the loaded structure; g_structure_collision_bsp points at the same one */
s_bsp3d *g_structure_bsp3d;

struct s_slot_entry_list;
extern s_slot_entry_list *g_structure_collision_bsp;
extern long g_loaded_scenario_datum;
void cache_files_dispose_map(void);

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

struct s_structure_leaf
{
	short cluster_index;
	byte unknown02[6];
};

struct s_structure_bsp_leaves_view
{
	byte unknown00[0x30];
	s_structure_leaf *leaves;
};

// Fills in a location from a leaf of the structure: the leaf, its cluster and the current structure.
// @retail 0x11be90
void location_from_leaf(s_location *location, long leaf_index)
{
	location->leaf_index = leaf_index;
	location->cluster_index = leaf_index != NONE ? ((s_structure_bsp_leaves_view *)g_loaded_level_section)->leaves[leaf_index].cluster_index : NONE;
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
		long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0, (point3f *)point);
		location->leaf_index = leaf_index;
		location->cluster_index = leaf_index != NONE ? ((s_structure_bsp_leaves_view *)g_loaded_level_section)->leaves[leaf_index].cluster_index : NONE;
	}
	location->bsp_index = g_scenario_loaded_structure;
}
