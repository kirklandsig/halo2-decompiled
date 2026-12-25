// @flags /O2 /arch:SSE /Gr

#include "base_definitions.h"
#include "real_math_types.h"
#include "collision_bsp2d.h"

/* A node splits the plane by a line. A child with 0x8000 set is a surface index, or -1 for none. */
struct s_collision_bsp2d_node
{
	point2f normal;
	real distance;
	short children[2];
};

struct s_collision_bsp2d_tree
{
	long count;
	s_collision_bsp2d_node *nodes;
};

// Returns the surface that holds a point projected onto the tree's plane, or -1.
// @retail 0x296520
long collision_bsp2d_find_surface(s_collision_bsp2d_tree *tree, long index, point2f const *point)
{
	while (!(index & 0x8000))
	{
		s_collision_bsp2d_node *node = &tree->nodes[index & 0x7fff];
		real distance = node->normal.y * point->y + node->normal.x * point->x - node->distance;
		index = node->children[distance >= 0.0f ? 1 : 0];
	}
	if (index != NONE)
		return index & 0x7fff;
	return NONE;
}
