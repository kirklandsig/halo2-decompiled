// @flags /O2 /arch:SSE /Gr
// Finds the level cluster just above a point. The AI uses it to check positions and flocks use it
// to check whether their spawn points are in active clusters.

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "structure_point_cluster.h"
#include "structure_geometry.h"
#include "structure_cluster_portals.h"

// Unlike point_offset_along_vector, return the destination for the BSP query.
__forceinline point3f *point3d_offset_along_vector(point3f const *point, vector3f const *vector, real distance, point3f *result)
{
	result->x = vector->i * distance + point->x;
	result->y = vector->j * distance + point->y;
	result->z = vector->k * distance + point->z;
	return result;
}

// Kept from being inlined to match the original's code.
#pragma auto_inline(off)

// Returns the cluster of the bsp leaf that lies a little above a point, or NONE outside the structure.
// @retail 0x272af0
short __stdcall structure_find_cluster_above_point(s_structure_bsp_tag *structure, point3f const *point)
{
	short cluster_index = NONE;
	point3f raised_point;
	long leaf_index = bsp3d_find_leaf(structure->bsp, 0,
		point3d_offset_along_vector(point, g_real_math_up3d, k_cluster_probe_height, &raised_point));
	if (leaf_index != NONE)
		cluster_index = structure->leaves[leaf_index].cluster_index;
	return cluster_index;
}
#pragma auto_inline(on)
