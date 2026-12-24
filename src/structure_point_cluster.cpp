// @flags /O2 /arch:SSE /Gr
/* Finds the cluster of the level just above a point, for the ai's choice of positions. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"

struct s_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);

struct s_structure_cluster_lookup_view
{
	byte field_0[0x18];
	s_bsp3d *bsp_tree;
	byte field_1c[0x14];
	byte *bsp_leaves;
};

__forceinline point3f *point3d_offset_along_vector(point3f const *point, vector3f const *vector, real distance, point3f *result)
{
	result->x = vector->i * distance + point->x;
	result->y = vector->j * distance + point->y;
	result->z = vector->k * distance + point->z;
	return result;
}

// Kept from being inlined to match the original's code.
#pragma auto_inline(off)
// Returns the cluster of the bsp leaf that lies 0.1 units above a point, or NONE outside the structure.
// @retail 0x272af0
short __stdcall structure_find_cluster_above_point(s_match_globals *structure, point3f const *point)
{
	short cluster_index = NONE;
	point3f raised_point;
	long leaf_index = bsp3d_find_leaf(((s_structure_cluster_lookup_view *)structure)->bsp_tree, 0, point3d_offset_along_vector(point, g_real_math_up3d, 0.1f, &raised_point));
	if (leaf_index != NONE)
		cluster_index = *(short *)(((s_structure_cluster_lookup_view *)structure)->bsp_leaves + leaf_index * 8);
	return cluster_index;
}
#pragma auto_inline(on)
