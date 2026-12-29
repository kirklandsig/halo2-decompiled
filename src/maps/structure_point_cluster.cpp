// @flags /O2 /arch:SSE /Gr
// Finds the level cluster just above a point. A cluster is a region of the level, connected to others by portals.
// The AI uses it to check positions and flocks use it to check whether their spawn points are in active clusters.

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "structure_point_cluster.h"
#include "structure_geometry.h"
#include "structure_cluster_portals.h"

// Adds the vector times distance to the point and returns the result's address, which the BSP query takes.
// point_offset_along_vector does the same sum but returns nothing.
__forceinline point3f *point3d_offset_along_vector(point3f const *point, vector3f const *vector, real distance, point3f *result)
{
	result->x = vector->i * distance + point->x;
	result->y = vector->j * distance + point->y;
	result->z = vector->k * distance + point->z;
	return result;
}

// Kept from being inlined to match the original's code.
#pragma auto_inline(off)

// Returns the cluster a little above a point, or NONE outside the structure. The structure's BSP, a tree that divides
// space by planes, gives the leaf around the raised point, and the leaf names its cluster.
// @retail 0x272af0
short __stdcall structure_find_cluster_above_point(s_structure_bsp_tag *structure, point3f const *point)
{
	short cluster_index = NONE;
	point3f raised_point;
	long leaf_index = bsp3d_find_leaf(structure->bsp, 0 /* root */,
		point3d_offset_along_vector(point, g_real_math_up3d, k_cluster_probe_height, &raised_point));
	if (leaf_index != NONE)
		cluster_index = structure->leaves[leaf_index].cluster_index;
	return cluster_index;
}
#pragma auto_inline(on)
