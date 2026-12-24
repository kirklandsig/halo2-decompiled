// @flags /O2 /Gr
/* STRUCTURE_LOCATION.CPP: the location (leaf and cluster of the structure bsp) of
   a point. Decompiled by lane F for 0x18c3b0. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_queries.h"

struct s_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);

/* the structure bsp's collision bsp */
s_bsp3d *g_4e033c;

struct s_slot_entry_list;
extern s_slot_entry_list *g_4e0340;
extern long g_4686c0;
void cache_files_dispose_map(void);

// Disposes the loaded map and forgets the scenario and structure that were in use.
// @retail 0x11be50
void scenario_release_and_structure(void)
{
	cache_files_dispose_map();
	g_4686c0 = NONE;
	g_4e0350 = NULL;
	g_4e034c = NULL;
	g_4686c4 = NONE;
	g_4e0348 = NULL;
	g_4e0344 = NULL;
	g_4e0340 = NULL;
	g_4e033c = NULL;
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
	location->cluster_index = leaf_index != NONE ? ((s_structure_bsp_leaves_view *)g_4e0348)->leaves[leaf_index].cluster_index : NONE;
	location->bsp_index = g_4686c4;
}

// Fills in a location with the leaf and cluster of the structure that a point lies in.
// @retail 0x11bed0
void location_find_for_position(s_location *location, point3f const *point)
{
	if (g_4686c4 == NONE)
	{
		location->leaf_index = NONE;
		location->cluster_index = NONE;
	}
	else
	{
		long leaf_index = bsp3d_find_leaf(g_4e033c, 0, (point3f *)point);
		location->leaf_index = leaf_index;
		location->cluster_index = leaf_index != NONE ? ((s_structure_bsp_leaves_view *)g_4e0348)->leaves[leaf_index].cluster_index : NONE;
	}
	location->bsp_index = g_4686c4;
}
