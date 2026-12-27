// @flags /O2 /arch:SSE /Gr
/* Finds the surface under a point projected onto a collision plane. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "collision_bsp2d.h"

// Find the candidate surface for a projected point, taking the positive child on the dividing line.
// collision_bsp_find_leaf_surface checks the surface outline separately when requested.
// @retail 0x296520
long collision_bsp2d_find_surface(s_collision_bsp2d_tree *tree, long node_index, point2f const *point)
{
	while (!(node_index & k_bsp2d_leaf_flag))
	{
		s_collision_bsp2d_node *node = &tree->nodes[node_index & k_bsp2d_index_mask];
		real distance = node->normal.y * point->y + node->normal.x * point->x - node->distance;
		node_index = node->children[distance >= 0.0f ? _bsp2d_child_positive : _bsp2d_child_negative];
	}
	if (node_index != NONE)
		return node_index & k_bsp2d_index_mask;
	return NONE;
}
