// @flags /O2 /Ob1 /Gr
/* Two lookups in the loaded structure bsp, the level's geometry, which is divided into clusters: the cluster
   that a leaf belongs to, and whether one cluster can be seen from another. */

#include "base_definitions.h"
#include "globals.h"
#include "structure_cluster_lookup.h"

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

// Returns the cluster of a leaf, or NONE if the leaf is NONE.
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

// Tests whether the target cluster (column) is potentially visible from the source (row). Each row
// has one bit per cluster and is padded to a multiple of 32 bits.
// @retail 0x11c010
bool structure_cluster_can_see_cluster(short row, short column)
{
	s_structure_cluster_visibility_view *bsp = (s_structure_cluster_visibility_view *)g_loaded_level_section;
	return (bsp->bits[((bsp->cluster_count + 31) >> 5) * row + (column >> 5)] & (1 << (column & 31))) != 0;
}
