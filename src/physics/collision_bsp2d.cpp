// @flags /O2 /arch:SSE /Gr
/* Finds a candidate surface for a point projected onto a collision plane. Each node of the 2D tree splits
   the plane along a line. Each leaf gives a surface index or NONE. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "collision_bsp2d.h"

// Returns a candidate surface index or NONE. The walk starts at node_index and takes the positive child
// on a dividing line. collision_bsp_find_leaf_surface checks the surface outline separately when requested.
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
