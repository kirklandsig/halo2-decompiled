// @flags /O2 /Ob1 /Gr
/* STRUCTURE_CLUSTER_LOOKUP.CPP: the cluster of a leaf of the structure bsp (the file of
   structure_location.cpp; its own /Ob1 file because retail calls it out of line
   from the camera code) */

#include "base_definitions.h"
#include "globals.h"

struct s_structure_leaf_view
{
	short cluster_index;
	byte unknown02[6];
};

struct s_structure_leaves_view
{
	byte unknown00[0x30];
	s_structure_leaf_view *leaves;
};

// @retail 0x11bff0
long structure_leaf_cluster_get(long leaf_index)
{
	long result;

	if (leaf_index != NONE)
	{
		result = ((s_structure_leaves_view *)g_loaded_level_section)->leaves[leaf_index].cluster_index;
	}
	else
	{
		result = NONE;
	}
	return result;
}

struct s_structure_cluster_visibility_view
{
	byte unknown00[0x58];
	dword *bits;
	byte unknown5c[0x9c - 0x5c];
	long cluster_count;
};

// Tells whether one cluster of the structure can be seen from another.
// @retail 0x11c010
bool structure_cluster_can_see_cluster(short row, short column)
{
	s_structure_cluster_visibility_view *bsp = (s_structure_cluster_visibility_view *)g_loaded_level_section;
	return (bsp->bits[((bsp->cluster_count + 31) >> 5) * row + (column >> 5)] & (1 << (column & 31))) != 0;
}
