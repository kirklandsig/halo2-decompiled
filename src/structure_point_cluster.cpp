#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
// @flags /O2 /arch:SSE /Gr

struct s_bsp3d;
long bsp3d_find_leaf(s_bsp3d *arg_0, long arg_2, point3f *arg_1);

struct s_structure_cluster_lookup_view
{
	byte field_0[0x18];
	s_bsp3d *bsp_tree;
	byte field_1c[0x14];
	byte *bsp_leaves;
};

__forceinline point3f *point3d_offset_along_vector(point3f const *arg_0, vector3f const *arg_1, real arg_2, point3f *arg_3)
{
	arg_3->x = arg_1->i * arg_2 + arg_0->x;
	arg_3->y = arg_1->j * arg_2 + arg_0->y;
	arg_3->z = arg_1->k * arg_2 + arg_0->z;
	return arg_3;
}

#pragma auto_inline(off)
// Returns the cluster of the BSP leaf 0.1 units above a point, or -1 if outside the structure.
// @retail 0x272af0
short __stdcall structure_find_cluster_above_point(s_match_globals *arg_0, point3f const *arg_1)
{
	short local_1 = NONE;
	point3f local_0;
	long local_2 = bsp3d_find_leaf(((s_structure_cluster_lookup_view *)arg_0)->bsp_tree, 0, point3d_offset_along_vector(arg_1, g_real_math_up3d, 0.1f, &local_0));
	if (local_2 != NONE)
		local_1 = *(short *)(((s_structure_cluster_lookup_view *)arg_0)->bsp_leaves + local_2 * 8);
	return local_1;
}
#pragma auto_inline(on)
