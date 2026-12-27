// @flags /O2 /Ob1 /Gr
/* Two lookups in the loaded structure BSP, the level's geometry. Its tree of planes divides space into leaves
   grouped into clusters, regions of the level. Finds the cluster a leaf belongs to and tests whether one
   cluster can be seen from another. */

#include "base_definitions.h"
#include "globals.h"
#include "structure_cluster_lookup.h"
#include "structure_geometry.h"
#include "ai_clumps.h"

// Returns the cluster of a leaf, or NONE if the leaf is NONE.
// @retail 0x11bff0
long structure_leaf_cluster_get(long leaf_index)
{
	long result;

	if (leaf_index != NONE)
	{
		result = g_loaded_level_section->leaves[leaf_index].cluster_index;
	}
	else
	{
		result = NONE;
	}
	return result;
}

// Tests whether the target cluster (column) is potentially visible from the source (row). Each row
// has one bit per cluster and is padded to a multiple of 32 bits.
// @retail 0x11c010
bool structure_cluster_can_see_cluster(short row, short column)
{
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	return (bsp->cluster_visibility[((bsp->cluster_count + (long)k_cluster_bit_mask) >> (long)k_cluster_word_shift) * row +
		(column >> (long)k_cluster_word_shift)] & (1 << (column & (long)k_cluster_bit_mask))) != 0;
}
